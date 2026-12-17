using System;
using System.IO;
using System.Security.AccessControl;
using System.Security.Cryptography;
using System.Security.Principal;
using System.Runtime.InteropServices;
using System.Drawing;
using System.Windows.Forms;
internal static class TestService040 {
 static void Check(bool value,string text){if(!value)throw new Exception(text);Console.WriteLine("PASS "+text);}
 static void Reject(Action f,string text){bool rejected=false;try{f();}catch{rejected=true;}Check(rejected,text);}
 [STAThread] static int Main(string[] args){
  var s=ServiceSettings.Create("test-only-password-040!","127.0.0.1",3391,30,1920);s.Validate();
  Check(s.Salt.Length==32&&s.Hash.Length==64&&s.NtHash.Length==32,"application credential derivation");
  Check(ServiceSettings.Create("test-only-password-040!","127.0.0.1",3391,30,1920).Salt!=s.Salt,"fresh salts across installations");
  Reject(()=>ServiceSettings.Create("short","127.0.0.1",3391,20,1920),"short service passwords rejected");
  s.Address="127.0.0.1 /port:1234";Reject(()=>s.Validate(),"argument injection address rejected");s.Address="127.0.0.1";
  s.Port=0;Reject(()=>s.Validate(),"invalid port rejected");s.Port=3391;
  var env=ServicePaths.EngineEnvironment(s,"Winlogon");
  Check(env["WINHOME_DESK_REPLACE_SESSION"]=="0","service default keeps active connection");
  s.ReplaceSession=true;
  Check(ServicePaths.EngineEnvironment(s,"Default")["WINHOME_DESK_REPLACE_SESSION"]=="1"&&ServicePaths.EngineArgs(s).Contains("/max-connections:1"),"optional service requests authenticated single-session replacement");
  Check(env["WINHOME_DESK_SERVICE_INSTALL"]==ServicePaths.Install&&env["WINHOME_DESK_SERVICE_DATA"]==ServicePaths.Data,"resolved paths passed to profile-less SYSTEM workers");
  Check(env["WINHOME_DESK_SERVICE_DESKTOP"]=="follow-input"&&env["WINHOME_DESK_CLIPBOARD"]=="0"&&env["SURFACE_DESK_AUDIO"]=="0","secure engine environment and desktop data isolation");
  Check(!ServicePaths.EngineArgs(s).Contains(s.Hash)&&!ServicePaths.EngineArgs(s).Contains(s.NtHash),"credentials excluded from process command line");
  Reject(()=>ServicePaths.EngineEnvironment(s,"Other"),"unsupported desktop rejected");
  Reject(()=>ServiceNative.Launch("unused","",0,"Default",env,"unused","unused"),"session zero never launches a console worker");
  var acl=new DirectorySecurity();var admin=new SecurityIdentifier(WellKnownSidType.BuiltinAdministratorsSid,null);acl.SetOwner(admin);acl.AddAccessRule(new FileSystemAccessRule(admin,FileSystemRights.FullControl,AccessControlType.Allow));ServicePaths.RequireTrustedAcl(acl);Console.WriteLine("PASS administrator-owned private ACL accepted");
  acl.AddAccessRule(new FileSystemAccessRule(new SecurityIdentifier(WellKnownSidType.WorldSid,null),FileSystemRights.Write,AccessControlType.Allow));Reject(()=>ServicePaths.RequireTrustedAcl(acl),"world-writable existing service path rejected");
  acl=new DirectorySecurity();acl.SetOwner(new SecurityIdentifier(WellKnownSidType.BuiltinUsersSid,null));Reject(()=>ServicePaths.RequireTrustedAcl(acl),"user-owned precreated service path rejected");
  Check(Marshal.SizeOf(typeof(ServiceNative.Startup))==104,"x64 startup structure matches Windows ABI");
  if(args.Length==1){Application.EnableVisualStyles();using(var form=new ServiceSetup()){form.StartPosition=FormStartPosition.Manual;form.Location=new Point(-20000,-20000);form.ShowInTaskbar=false;form.CreateControl();using(var bitmap=new Bitmap(form.Width,form.Height)){form.DrawToBitmap(bitmap,new Rectangle(0,0,bitmap.Width,bitmap.Height));bitmap.Save(args[0]);}}Console.WriteLine("PASS setup dialog rendered without elevation or installation");}
  Console.WriteLine("NOT TESTED: SCM install, SYSTEM launch, pre-login, lock/unlock and UAC transitions. No service or firewall changes made.");return 0;
 }
}

public static class L {public static string T(string text){return text;}}
