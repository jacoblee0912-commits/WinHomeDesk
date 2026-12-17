using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Security.AccessControl;
using System.Security.Cryptography;
using System.Security.Principal;
using System.ServiceProcess;
using System.Text;
using System.Threading;
using System.Xml;
using System.Xml.Serialization;

public sealed class ServiceSettings {
    public bool ReplaceSession=false;
    public string Address="0.0.0.0",Salt,Hash,NtHash;
    public int Port=3391,Fps=20,MaxEdge=1920;
    public void Validate(){
        IPAddress ip;if(!IPAddress.TryParse(Address,out ip)||ip.AddressFamily!=System.Net.Sockets.AddressFamily.InterNetwork)throw new InvalidDataException("IPv4 address required");
        if(Port<1024||Port>65535||(Fps!=20&&Fps!=30&&Fps!=45)||(MaxEdge!=0&&MaxEdge!=1280&&MaxEdge!=1440&&MaxEdge!=1920&&MaxEdge!=2560))throw new InvalidDataException("Invalid port, FPS or resolution");
        if(!Hex(Salt,32)||!Hex(Hash,64)||!Hex(NtHash,32))throw new InvalidDataException("Invalid authentication configuration");
    }
    static bool Hex(string s,int n){if(s==null||s.Length!=n)return false;foreach(char c in s)if(!Uri.IsHexDigit(c))return false;return true;}
    internal static ServiceSettings Create(string password,string address,int port,int fps,int edge){
        if(password==null||password.Length<16)throw new ArgumentException("Use an application password of at least 16 characters. / 앱 암호는 16자 이상이어야 합니다.");
        var s=new ServiceSettings {Address=address,Port=port,Fps=fps,MaxEdge=edge};byte[] salt=new byte[16],hash;
        using(var rng=RandomNumberGenerator.Create())rng.GetBytes(salt);
        using(var derive=new Rfc2898DeriveBytes(password,salt,200000))hash=derive.GetBytes(32);
        s.Salt=BitConverter.ToString(salt).Replace("-","");s.Hash=BitConverter.ToString(hash).Replace("-","");Array.Clear(hash,0,hash.Length);
        s.NtHash=AppCredentials.NtlmHash(password);s.Validate();return s;
    }
}

internal static class ServicePaths {
    internal const string Name="WinHomeDeskService";
    internal static readonly string Install=ServiceFolder("WINHOME_DESK_SERVICE_INSTALL",Environment.SpecialFolder.ProgramFiles);
    internal static readonly string Data=ServiceFolder("WINHOME_DESK_SERVICE_DATA",Environment.SpecialFolder.CommonApplicationData);
    static string ServiceFolder(string variable,Environment.SpecialFolder folder){
        // Session workers do not load a user profile. Use the trusted parent
        // service's resolved paths rather than resolving shell folders again.
        string inherited=Environment.GetEnvironmentVariable(variable);
        if(ServiceNative.IsSystem&&!String.IsNullOrEmpty(inherited)&&Path.IsPathRooted(inherited))return Path.GetFullPath(inherited);
        return Path.Combine(Environment.GetFolderPath(folder),Name);
    }
    internal static readonly string Config=Path.Combine(Data,"service.config.dpapi");
    internal static readonly string Exe=Path.Combine(Install,"WinHomeDesk.exe");
    internal static void NoLinks(string path){
        var p=new DirectoryInfo(Path.GetFullPath(path));
        for(;p!=null;p=p.Parent)if(p.Exists&&(p.Attributes&FileAttributes.ReparsePoint)!=0)throw new IOException("Reparse-point installation paths are not supported.");
        if(File.Exists(path)&&(File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0)throw new IOException("Reparse-point file refused.");
    }
    internal static void ProtectDirectory(string path){
        NoLinks(path);
        var acl=new DirectorySecurity();acl.SetAccessRuleProtection(true,false);
        var admin=new SecurityIdentifier(WellKnownSidType.BuiltinAdministratorsSid,null);acl.SetOwner(admin);
        foreach(var sid in new[]{admin,new SecurityIdentifier(WellKnownSidType.LocalSystemSid,null)})acl.AddAccessRule(new FileSystemAccessRule(sid,FileSystemRights.FullControl,InheritanceFlags.ContainerInherit|InheritanceFlags.ObjectInherit,PropagationFlags.None,AccessControlType.Allow));
        if(Directory.Exists(path)){RequireTrustedAcl(Directory.GetAccessControl(path));Directory.SetAccessControl(path,acl);}
        else Directory.CreateDirectory(path,acl);
    }
    internal static void RequireTrustedAcl(FileSystemSecurity acl){
        var owner=(SecurityIdentifier)acl.GetOwner(typeof(SecurityIdentifier));
        if(!owner.IsWellKnown(WellKnownSidType.LocalSystemSid)&&!owner.IsWellKnown(WellKnownSidType.BuiltinAdministratorsSid))throw new IOException("Existing service path is not administrator-owned. Refusing to use it.");
        const FileSystemRights write=FileSystemRights.Write|FileSystemRights.Delete|FileSystemRights.DeleteSubdirectoriesAndFiles|FileSystemRights.ChangePermissions|FileSystemRights.TakeOwnership;
        foreach(FileSystemAccessRule r in acl.GetAccessRules(true,true,typeof(SecurityIdentifier))){
            var sid=(SecurityIdentifier)r.IdentityReference;
            if(r.AccessControlType==AccessControlType.Allow&&(r.FileSystemRights&write)!=0&&!sid.IsWellKnown(WellKnownSidType.LocalSystemSid)&&!sid.IsWellKnown(WellKnownSidType.BuiltinAdministratorsSid))throw new IOException("Existing service path permits non-administrator writes. Refusing to use it.");
        }
    }
    internal static void CheckDestination(string path){
        NoLinks(path);if(File.Exists(path))RequireTrustedAcl(File.GetAccessControl(path));
    }
    internal static void ProtectFile(string path){
        NoLinks(path);var acl=new FileSecurity();acl.SetAccessRuleProtection(true,false);
        var admin=new SecurityIdentifier(WellKnownSidType.BuiltinAdministratorsSid,null);acl.SetOwner(admin);
        foreach(var sid in new[]{admin,new SecurityIdentifier(WellKnownSidType.LocalSystemSid,null)})acl.AddAccessRule(new FileSystemAccessRule(sid,FileSystemRights.FullControl,AccessControlType.Allow));
        File.SetAccessControl(path,acl);
    }
    internal static void Save(ServiceSettings settings){
        settings.Validate();ProtectDirectory(Data);CheckDestination(Config);byte[] plain;
        using(var stream=new MemoryStream()){new XmlSerializer(typeof(ServiceSettings)).Serialize(stream,settings);plain=stream.ToArray();}
        try{byte[] encrypted=ProtectedData.Protect(plain,null,DataProtectionScope.LocalMachine);string temp=Config+".new";CheckDestination(temp);File.WriteAllBytes(temp,encrypted);ProtectFile(temp);if(File.Exists(Config))File.Replace(temp,Config,null);else File.Move(temp,Config);ProtectFile(Config);}
        finally{Array.Clear(plain,0,plain.Length);}
    }
    internal static ServiceSettings Load(){
        NoLinks(Config);byte[] plain=ProtectedData.Unprotect(File.ReadAllBytes(Config),null,DataProtectionScope.LocalMachine);
        try{using(var stream=new MemoryStream(plain))using(var xml=XmlReader.Create(stream,new XmlReaderSettings {DtdProcessing=DtdProcessing.Prohibit,XmlResolver=null})){var s=(ServiceSettings)new XmlSerializer(typeof(ServiceSettings)).Deserialize(xml);s.Validate();return s;}}
        finally{Array.Clear(plain,0,plain.Length);}
    }
    internal static Dictionary<string,string> EnvironmentForChild(){
        string system=Environment.GetFolderPath(Environment.SpecialFolder.System),windows=Directory.GetParent(system).FullName;
        return new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase){{"WINHOME_DESK_SERVICE_INSTALL",Install},{"WINHOME_DESK_SERVICE_DATA",Data},{"SystemRoot",windows},{"WINDIR",windows},{"PATH",Path.Combine(Install,"engine")+";"+system},{"TEMP",Data},{"TMP",Data},{"ProgramData",Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData)},{"OPENSSL_MODULES",Path.Combine(Install,"engine","ossl-modules")}};
    }
    internal static Dictionary<string,string> EngineEnvironment(ServiceSettings s,string desktop){
        if(!ServiceNative.AllowedDesktop(desktop))throw new ArgumentException("Unsupported desktop");s.Validate();var env=EnvironmentForChild();
        env["WINHOME_DESK_SERVICE_DESKTOP"]="follow-input";env["SURFACE_DESK_SALT"]=s.Salt;env["SURFACE_DESK_HASH"]=s.Hash;env["WINHOME_DESK_NT_HASH"]=s.NtHash;
        env["WINHOME_DESK_REPLACE_SESSION"]=s.ReplaceSession?"1":"0";
        env["SURFACE_DESK_DATA"]=Data;env["SURFACE_DESK_CAPTURE"]="auto";env["SURFACE_DESK_MAX_EDGE"]=s.MaxEdge.ToString();env["SURFACE_DESK_FPS"]=s.Fps.ToString();env["SURFACE_DESK_GPU"]="1";
        // Never expose clipboard data or audio from the SYSTEM service desktop.
        env["WINHOME_DESK_CLIPBOARD"]="0";env["SURFACE_DESK_AUDIO"]="0";env["SURFACE_DESK_ALL_MONITORS"]="0";env["WINHOME_DESK_RALT_HANGUL"]="1";return env;
    }
    internal static string EngineArgs(ServiceSettings s){s.Validate();return "/bind-address:"+s.Address+" /port:"+s.Port+" /sec:tls +auth +may-view +may-interact /max-connections:1 /log-level:INFO -rfx -nsc +bitmap-compat -gfx-progressive +gfx +gfx-planar +gfx-avc420 -gfx-avc444";}
    internal static void TrimEngineLog(){
        string file=Path.Combine(Data,"engine.log"),old=file+".old";
        try{if(!File.Exists(file)||new FileInfo(file).Length<=32*1024*1024)return;CheckDestination(file);CheckDestination(old);File.Copy(file,old,true);ProtectFile(old);using(var stream=new FileStream(file,FileMode.Open,FileAccess.Write,FileShare.ReadWrite))stream.SetLength(0);}
        catch(Exception e){Log("diagnostic log rotation failed: "+e.Message);}
    }
    internal static void RotateEngineLog(){
        string file=Path.Combine(Data,"engine.log"),old=file+".old";CheckDestination(file);CheckDestination(old);
        if(File.Exists(file)&&new FileInfo(file).Length>16*1024*1024){if(File.Exists(old))File.Delete(old);File.Move(file,old);}
    }
    static readonly object logLock=new object();
    internal static void Log(string message){lock(logLock){try{string file=Path.Combine(Data,"service.log");NoLinks(file);if(File.Exists(file)&&new FileInfo(file).Length>1024*1024){string previous=file+".old";NoLinks(previous);if(File.Exists(previous))File.Delete(previous);File.Move(file,previous);}File.AppendAllText(file,DateTime.UtcNow.ToString("o")+" "+message+Environment.NewLine,Encoding.UTF8);}catch{}}}
}

internal sealed class WinHomeDeskService:ServiceBase {
    readonly ManualResetEvent stop=new ManualResetEvent(false);Thread monitor;
    internal WinHomeDeskService(){ServiceName=ServicePaths.Name;CanStop=true;AutoLog=false;}
    protected override void OnStart(string[] args){
        if(!ServiceNative.IsSystem)throw new InvalidOperationException("LocalSystem required");ServicePaths.Load();
        stop.Reset();monitor=new Thread(Supervise){IsBackground=true};monitor.Start();ServicePaths.Log("service started");
    }
    protected override void OnStop(){stop.Set();if(monitor!=null&&!monitor.Join(10000))ServicePaths.Log("session monitor stop timeout");ServicePaths.Log("service stopped");}
    void Supervise(){
        ServiceNative.Child agent=null;uint running=UInt32.MaxValue;var retry=new RestartBackoff();
        try{while(!stop.WaitOne(500)){
            uint session=ServiceNative.WTSGetActiveConsoleSessionId();var now=DateTime.UtcNow;
            if(session!=running){if(agent!=null){agent.Dispose();agent=null;}running=session;retry.Reset();}
            if(agent!=null&&agent.Exited){
                string code=agent.ExitCode;agent.Dispose();agent=null;int delay=retry.Failed(now);
                ServicePaths.Log("console agent exited code="+code+" retry_seconds="+delay);
            }
            if(agent==null&&session!=0&&session!=UInt32.MaxValue&&now>=retry.NextAttempt){
                try{agent=ServiceNative.Launch(ServicePaths.Exe,"--session-agent",session,"Default",ServicePaths.EnvironmentForChild(),ServicePaths.Install,Path.Combine(ServicePaths.Data,"agent.log"));retry.Started=now;ServicePaths.Log("console agent started session="+session);}
                catch(Exception e){int delay=retry.Failed(now);ServicePaths.Log("agent launch failed retry_seconds="+delay+": "+e.Message);}
            }
        }}finally{if(agent!=null)agent.Dispose();}
    }
    internal static void Agent(){
        if(!ServiceNative.IsSystem)throw new InvalidOperationException("LocalSystem service only");uint session=(uint)Process.GetCurrentProcess().SessionId;
        ServicePaths.Log("console agent entered session="+session+" config_dir="+ServicePaths.Data);
        var settings=ServicePaths.Load();ServiceNative.Child engine=null;var retry=new RestartBackoff();
        try{while(ServiceNative.WTSGetActiveConsoleSessionId()==session){
            const string desktop="Default";var now=DateTime.UtcNow;
            ServicePaths.TrimEngineLog();
            if(engine!=null&&engine.Exited){string code=engine.ExitCode;engine.Dispose();engine=null;int delay=retry.Failed(now);ServicePaths.Log("engine exited code="+code+" retry_seconds="+delay);}
            if(engine==null&&now>=retry.NextAttempt){
                try{ServicePaths.RotateEngineLog();engine=ServiceNative.Launch(Path.Combine(ServicePaths.Install,"engine","WinHomeDesk-engine.exe"),ServicePaths.EngineArgs(settings),session,desktop,ServicePaths.EngineEnvironment(settings,desktop),ServicePaths.Install,Path.Combine(ServicePaths.Data,"engine.log"));retry.Started=now;ServicePaths.Log("engine started mode=follow-input port="+settings.Port);}
                catch(Exception e){int delay=retry.Failed(now);ServicePaths.Log("engine launch failed retry_seconds="+delay+": "+e.Message);}
            }
            Thread.Sleep(250);
        }}finally{if(engine!=null)engine.Dispose();}
    }
}
