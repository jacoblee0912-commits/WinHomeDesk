using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Security.Principal;
using System.Text;

internal static class ServiceNative {
    [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)] internal struct Startup {
        public int cb; public string reserved,desktop,title;
        public int x,y,width,height,xchars,ychars,fill,flags; public short show,reservedSize;
        public IntPtr reservedPtr,input,output,error;
    }
    [StructLayout(LayoutKind.Sequential)] internal struct ProcessInfo {public IntPtr process,thread;public uint pid,tid;}
    [StructLayout(LayoutKind.Sequential)] struct SecurityAttributes {public int length;public IntPtr descriptor;[MarshalAs(UnmanagedType.Bool)]public bool inherit;}
    [StructLayout(LayoutKind.Sequential)] struct Luid {public uint low;public int high;}
    [StructLayout(LayoutKind.Sequential)] struct Privileges {public uint count;public Luid luid;public uint attributes;}
    [StructLayout(LayoutKind.Sequential)] struct Limits {public long processTime,jobTime;public uint flags;public UIntPtr min,max;public uint processes;public UIntPtr affinity;public uint priority,scheduling;}
    [StructLayout(LayoutKind.Sequential)] struct Counters {public ulong a,b,c,d,e,f;}
    [StructLayout(LayoutKind.Sequential)] struct ExtendedLimits {public Limits basic;public Counters io;public UIntPtr processMemory,jobMemory,peakProcess,peakJob;}
    [DllImport("kernel32.dll")] internal static extern uint WTSGetActiveConsoleSessionId();
    [DllImport("kernel32.dll")] internal static extern bool CloseHandle(IntPtr handle);
    [DllImport("kernel32.dll")] static extern IntPtr GetCurrentProcess();
    [DllImport("advapi32.dll",SetLastError=true)] static extern bool OpenProcessToken(IntPtr p,uint access,out IntPtr token);
    [DllImport("advapi32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern bool LookupPrivilegeValue(string system,string name,out Luid id);
    [DllImport("advapi32.dll",SetLastError=true)] static extern bool AdjustTokenPrivileges(IntPtr token,bool disable,ref Privileges privileges,int size,IntPtr old,IntPtr returned);
    [DllImport("advapi32.dll",SetLastError=true)] static extern bool DuplicateTokenEx(IntPtr token,uint access,IntPtr attributes,int level,int type,out IntPtr result);
    [DllImport("advapi32.dll",SetLastError=true)] static extern bool SetTokenInformation(IntPtr token,int type,ref uint data,int size);
    [DllImport("advapi32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern bool CreateProcessAsUser(IntPtr token,string exe,StringBuilder args,IntPtr pa,IntPtr ta,bool inherit,uint flags,IntPtr env,string cwd,ref Startup startup,out ProcessInfo info);
    [DllImport("kernel32.dll",SetLastError=true)] static extern uint ResumeThread(IntPtr thread);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool TerminateProcess(IntPtr process,uint code);
    [DllImport("kernel32.dll")] static extern bool GetExitCodeProcess(IntPtr process,out uint code);
    [DllImport("kernel32.dll")] static extern uint WaitForSingleObject(IntPtr handle,uint timeout);
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern IntPtr CreateJobObject(IntPtr attributes,string name);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool SetInformationJobObject(IntPtr job,int type,ref ExtendedLimits limits,int size);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool AssignProcessToJobObject(IntPtr job,IntPtr process);
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern IntPtr CreateFile(string name,uint access,uint share,ref SecurityAttributes attributes,uint disposition,uint flags,IntPtr template);
    [DllImport("user32.dll",SetLastError=true)] static extern IntPtr OpenInputDesktop(uint flags,bool inherit,uint access);
    [DllImport("user32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern bool GetUserObjectInformation(IntPtr handle,int index,StringBuilder text,int bytes,out int needed);
    [DllImport("user32.dll")] static extern bool CloseDesktop(IntPtr desktop);

    internal static bool IsSystem {get {using(var id=WindowsIdentity.GetCurrent())return id.User.IsWellKnown(WellKnownSidType.LocalSystemSid);}}
    internal static string InputDesktop() {
        IntPtr d=OpenInputDesktop(0,false,1);if(d==IntPtr.Zero)return null;
        try {int needed;var name=new StringBuilder(128);return GetUserObjectInformation(d,2,name,256,out needed)?name.ToString():null;}
        finally {CloseDesktop(d);}
    }
    internal static bool AllowedDesktop(string name) {return String.Equals(name,"Default",StringComparison.OrdinalIgnoreCase)||String.Equals(name,"Winlogon",StringComparison.OrdinalIgnoreCase);}
    internal static string Quote(string value) {
        if(value.IndexOfAny(new[]{'"','\r','\n','\0'})>=0)throw new ArgumentException("Invalid process argument");
        return "\""+value+"\"";
    }
    static void Check(bool ok) {if(!ok)throw new Win32Exception(Marshal.GetLastWin32Error());}
    static void Enable(IntPtr token,string name) {
        var p=new Privileges {count=1,attributes=2};Check(LookupPrivilegeValue(null,name,out p.luid));
        Check(AdjustTokenPrivileges(token,false,ref p,0,IntPtr.Zero,IntPtr.Zero));
        int error=Marshal.GetLastWin32Error();if(error!=0)throw new Win32Exception(error);
    }
    internal sealed class Child:IDisposable {
        IntPtr process,job;
        internal Child(IntPtr p,IntPtr j){process=p;job=j;}
        internal bool Exited {get {uint code;return process==IntPtr.Zero||!GetExitCodeProcess(process,out code)||code!=259;}}
        internal string ExitCode {get {uint code;return process!=IntPtr.Zero&&GetExitCodeProcess(process,out code)?"0x"+code.ToString("X8"):"unknown";}}
        public void Dispose(){if(job!=IntPtr.Zero){CloseHandle(job);job=IntPtr.Zero;}if(process!=IntPtr.Zero){WaitForSingleObject(process,5000);CloseHandle(process);process=IntPtr.Zero;}}
    }
    internal static Child Launch(string exe,string args,uint session,string desktop,IDictionary<string,string> environment,string cwd,string log) {
        if(!IsSystem||session==0||session==UInt32.MaxValue||!AllowedDesktop(desktop))throw new InvalidOperationException("An active console session and LocalSystem service are required.");
        IntPtr token=IntPtr.Zero,primary=IntPtr.Zero,env=IntPtr.Zero,job=IntPtr.Zero,output=IntPtr.Zero,input=IntPtr.Zero;int environmentBytes=0;ProcessInfo pi=new ProcessInfo();
        try {
            Check(OpenProcessToken(GetCurrentProcess(),0x2B,out token));
            Enable(token,"SeTcbPrivilege");Enable(token,"SeAssignPrimaryTokenPrivilege");Enable(token,"SeIncreaseQuotaPrivilege");
            Check(DuplicateTokenEx(token,0x02000000,IntPtr.Zero,2,1,out primary));Check(SetTokenInformation(primary,12,ref session,4));
            var sorted=new SortedDictionary<string,string>(environment,StringComparer.OrdinalIgnoreCase);var block=new StringBuilder();
            foreach(var pair in sorted){if(pair.Key.IndexOf('=')>=0||pair.Key.IndexOf('\0')>=0||pair.Value.IndexOf('\0')>=0)throw new ArgumentException("Invalid environment");block.Append(pair.Key).Append('=').Append(pair.Value).Append('\0');}block.Append('\0');
            environmentBytes=(block.Length+1)*2;env=Marshal.StringToHGlobalUni(block.ToString());
            job=CreateJobObject(IntPtr.Zero,null);Check(job!=IntPtr.Zero);var limits=new ExtendedLimits();limits.basic.flags=0x2000;Check(SetInformationJobObject(job,9,ref limits,Marshal.SizeOf(limits)));
            var sa=new SecurityAttributes {length=Marshal.SizeOf(typeof(SecurityAttributes)),inherit=true};
            // Windows forbids handle inheritance across Terminal Services sessions.
            // Only the console agent -> engine launch redirects inherited handles.
            bool inherit=(uint)Process.GetCurrentProcess().SessionId==session;
            if(inherit){
                output=CreateFile(log,0x4,3,ref sa,4,0x80,IntPtr.Zero);Check(output!=new IntPtr(-1));
                input=CreateFile("NUL",0x80000000,3,ref sa,3,0,IntPtr.Zero);Check(input!=new IntPtr(-1));
            }
            var si=BackgroundStartup(desktop,inherit,input,output);
            Check(CreateProcessAsUser(primary,exe,new StringBuilder(Quote(exe)+" "+args),IntPtr.Zero,IntPtr.Zero,inherit,0x08000404,env,cwd,ref si,out pi));
            Check(AssignProcessToJobObject(job,pi.process));Check(ResumeThread(pi.thread)!=UInt32.MaxValue);
            var child=new Child(pi.process,job);pi.process=IntPtr.Zero;job=IntPtr.Zero;return child;
        } finally {
            if(pi.thread!=IntPtr.Zero)CloseHandle(pi.thread);
            if(pi.process!=IntPtr.Zero){TerminateProcess(pi.process,1);CloseHandle(pi.process);}
            if(job!=IntPtr.Zero)CloseHandle(job);if(output!=IntPtr.Zero&&output!=new IntPtr(-1))CloseHandle(output);if(input!=IntPtr.Zero&&input!=new IntPtr(-1))CloseHandle(input);
            if(env!=IntPtr.Zero){Marshal.Copy(new byte[environmentBytes],0,env,environmentBytes);Marshal.FreeHGlobal(env);}if(primary!=IntPtr.Zero)CloseHandle(primary);if(token!=IntPtr.Zero)CloseHandle(token);
        }
    }
    internal static Startup BackgroundStartup(string desktop,bool inherit,IntPtr input,IntPtr output){
        // STARTF_FORCEOFFFEEDBACK suppresses the busy cursor for invisible
        // service workers. USESTDHANDLES is valid only within the same session.
        return new Startup {cb=Marshal.SizeOf(typeof(Startup)),desktop="winsta0\\"+desktop,
            flags=0x80|1|(inherit?0x100:0),show=0,input=input,output=output,error=output};
    }
}
