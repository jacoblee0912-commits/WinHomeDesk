using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Security.Principal;
using System.ServiceProcess;
using System.Windows.Forms;

internal static class ServiceInstall {
    const string FirewallName="WinHomeDesk Service (private LAN)";
    static void Firewall(int port){
        dynamic policy=Activator.CreateInstance(Type.GetTypeFromProgID("HNetCfg.FwPolicy2",true));
        try{policy.Rules.Remove(FirewallName);if(port==0)return;
            dynamic rule=Activator.CreateInstance(Type.GetTypeFromProgID("HNetCfg.FWRule",true));
            try{rule.Name=FirewallName;rule.Description="WinHomeDesk administrator-installed service";rule.ApplicationName=Path.Combine(ServicePaths.Install,"engine","WinHomeDesk-engine.exe");rule.Protocol=6;rule.LocalPorts=port.ToString();rule.RemoteAddresses="LocalSubnet";rule.Direction=1;rule.Action=1;rule.Profiles=3;rule.Enabled=true;policy.Rules.Add(rule);}
            finally{System.Runtime.InteropServices.Marshal.FinalReleaseComObject(rule);}
        }finally{System.Runtime.InteropServices.Marshal.FinalReleaseComObject(policy);}
    }
    internal static bool Exists(){using(var c=new ServiceController(ServicePaths.Name)){try{var s=c.Status;return true;}catch(InvalidOperationException){return false;}}}
    internal static void Stop(){if(!Exists())return;using(var c=new ServiceController(ServicePaths.Name)){if(c.Status!=ServiceControllerStatus.Stopped){c.Stop();c.WaitForStatus(ServiceControllerStatus.Stopped,TimeSpan.FromSeconds(15));}}}
    static void Sc(string arguments){
        using(var p=Process.Start(new ProcessStartInfo(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System),"sc.exe"),arguments){UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true})){
            string output=p.StandardOutput.ReadToEnd();string error=p.StandardError.ReadToEnd();p.WaitForExit();if(p.ExitCode!=0)throw new InvalidOperationException(output+error);
        }
    }
    static void CopyTree(string source,string target){
        ServicePaths.NoLinks(source);ServicePaths.ProtectDirectory(target);
        foreach(string file in Directory.GetFiles(source)){ServicePaths.NoLinks(file);string dest=Path.Combine(target,Path.GetFileName(file));ServicePaths.CheckDestination(dest);File.Copy(file,dest,true);ServicePaths.ProtectFile(dest);}
        foreach(string dir in Directory.GetDirectories(source))CopyTree(dir,Path.Combine(target,Path.GetFileName(dir)));
    }
    internal static void RequireAvailableEndpoint(ServiceSettings settings){
        using(var socket=new System.Net.Sockets.Socket(System.Net.Sockets.AddressFamily.InterNetwork,System.Net.Sockets.SocketType.Stream,System.Net.Sockets.ProtocolType.Tcp)){
            socket.ExclusiveAddressUse=true;
            try{socket.Bind(new System.Net.IPEndPoint(System.Net.IPAddress.Parse(settings.Address),settings.Port));}
            catch(System.Net.Sockets.SocketException){throw new InvalidOperationException("선택한 주소·포트를 사용할 수 없습니다. 기존 WinHomeDesk 서버를 중지하거나 다른 포트를 선택하세요.\nAddress/port unavailable. Stop the regular WinHomeDesk server or select another port.");}
        }
    }
    internal static void Install(ServiceSettings settings,string source){
        settings.Validate();ServicePaths.NoLinks(source);
        if(!File.Exists(Path.Combine(source,"engine","WinHomeDesk-engine.exe")))throw new FileNotFoundException("Extract the complete service ZIP first. / 서비스 ZIP 전체를 먼저 풀어주세요.");
        Stop();RequireAvailableEndpoint(settings);ServicePaths.ProtectDirectory(ServicePaths.Install);ServicePaths.ProtectDirectory(ServicePaths.Data);
        if(!String.Equals(Path.GetFullPath(source).TrimEnd('\\'),ServicePaths.Install,StringComparison.OrdinalIgnoreCase)){
            // SCM can report Stopped before the process image is released.
            foreach(var process in Process.GetProcessesByName("WinHomeDesk"))using(process){
                if(process.Id==Process.GetCurrentProcess().Id)continue;
                try{if(String.Equals(process.MainModule.FileName,ServicePaths.Exe,StringComparison.OrdinalIgnoreCase)&&!process.WaitForExit(10000))throw new IOException("설치된 WinHomeDesk 창을 닫고 다시 시도하세요. / Close the installed WinHomeDesk window and retry.");}
                catch(InvalidOperationException){} // Process exited during inspection.
            }
            string exe=Path.Combine(source,"WinHomeDesk.exe");ServicePaths.NoLinks(exe);ServicePaths.CheckDestination(ServicePaths.Exe);File.Copy(exe,ServicePaths.Exe,true);ServicePaths.ProtectFile(ServicePaths.Exe);
            CopyTree(Path.Combine(source,"engine"),Path.Combine(ServicePaths.Install,"engine"));
        }
        ServicePaths.Save(settings);
        // sc receives only fixed paths/options. Passwords and hashes never enter argv.
        string bin="\\\""+ServicePaths.Exe+"\\\" --service-host";
        Sc((Exists()?"config ":"create ")+ServicePaths.Name+" binPath= \""+bin+"\" start= auto obj= LocalSystem DisplayName= \"WinHomeDesk Service\"");
        Sc("description "+ServicePaths.Name+" \"WinHomeDesk console desktop sharing (administrator-installed)\"");
        Firewall(settings.Port);
        using(var c=new ServiceController(ServicePaths.Name)){c.Start();c.WaitForStatus(ServiceControllerStatus.Running,TimeSpan.FromSeconds(15));}
    }
    internal static void ConfirmRemove(IWin32Window owner){
        if(MessageBox.Show(owner,"WinHomeDesk 서비스를 중지하고 등록·방화벽 규칙을 삭제할까요?\n서비스 원격 연결은 종료됩니다. 일반 서버와 저장된 설정은 유지됩니다.\n\nStop and remove the service and its firewall rule?\nService connections will end; regular mode and saved settings are retained.","WinHomeDesk",MessageBoxButtons.YesNo,MessageBoxIcon.Question)!=DialogResult.Yes)return;
        Remove();MessageBox.Show(owner,"서비스를 삭제했습니다. 부팅 시 서비스가 시작되지 않습니다.\nService removed. It will no longer start at boot.","WinHomeDesk");
    }
    internal static void Remove(){Stop();if(Exists())Sc("delete "+ServicePaths.Name);Firewall(0);}
}

internal sealed class ServiceSetup:Form {
    readonly TextBox address=new TextBox {Text="0.0.0.0"},password=new TextBox {UseSystemPasswordChar=true};
    readonly NumericUpDown port=new NumericUpDown {Minimum=1024,Maximum=65535,Value=3391};
    readonly ComboBox fps=new ComboBox {DropDownStyle=ComboBoxStyle.DropDownList},edge=new ComboBox {DropDownStyle=ComboBoxStyle.DropDownList};
    readonly CheckBox consent=new CheckBox {Text="로그인 전·잠금·UAC 화면 원격 조작 허용 / Allow remote control of sign-in and secure screens",AutoSize=true};
    readonly Label status=new Label {AutoSize=false};
    internal ServiceSetup():this(null){}
    internal ServiceSetup(ServiceDraft draft){
        Text="WinHomeDesk — 추가 서비스 설정 / Additional service settings";Font=new Font("맑은 고딕",10);ClientSize=new Size(820,570);StartPosition=FormStartPosition.CenterScreen;FormBorderStyle=FormBorderStyle.FixedDialog;MaximizeBox=false;
        var intro=new Label {Text="관리자 서비스 모드 / Administrator service mode\n현재 창의 값을 가져옵니다 · 사용자 surface · 앱 암호 16자 이상\nImport current settings · user surface · app password, at least 16 characters",Location=new Point(20,18),Size=new Size(720,66)};Controls.Add(intro);
        AddField("수신 IPv4 / Bind IPv4",address,95);AddField("접속 포트 / Port",port,133);AddField("앱 전용 암호 / App password",password,171);
        fps.Items.AddRange(new object[]{20,30,45});fps.SelectedIndex=0;edge.Items.AddRange(new object[]{0,1280,1440,1920,2560});edge.SelectedItem=1920;
        AddField("목표 FPS / Target FPS",fps,209);AddField("긴 변 px (0=원본/original)",edge,247);
        consent.AutoSize=false;consent.SetBounds(20,285,780,50);Controls.Add(consent);
        var replace=new CheckBox {Name="ReplaceSession",Text="새 접속 인증 성공 시 기존 서비스 연결 끊기 / Replace active session after authentication",AutoSize=true,Location=new Point(20,339)};
        bool readFailed=false;
        try{if(File.Exists(ServicePaths.Config))replace.Checked=ServicePaths.Load().ReplaceSession;}
        catch(Exception){readFailed=true;} // Keep removal available even with a damaged service file.
        Controls.Add(replace);
        Controls.Add(new Label {Text="화면 전환 시 연결을 유지하고 화면·입력을 전환합니다. (실기 검증 필요)\nKeep connection on desktop transitions. Preview: primary monitor; clipboard/audio disabled.",Location=new Point(20,377),Size=new Size(780,50)});
        var install=new Button {Text="설치·설정 저장 / Install & save",Location=new Point(20,438),Size=new Size(260,34)};
        install.Click+=delegate{if(!consent.Checked){MessageBox.Show(this,"공유 허용을 선택하세요. / Select the consent checkbox.");return;}Run(delegate {var s=ServiceSettings.Create(password.Text,address.Text,(int)port.Value,(int)fps.SelectedItem,(int)edge.SelectedItem);s.ReplaceSession=replace.Checked;ServiceInstall.Install(s,AppDomain.CurrentDomain.BaseDirectory);password.Clear();MessageBox.Show(this,"서비스가 시작되었습니다. 다른 PC에서 서버의 실제 IP와 포트 "+s.Port+"로 연결하세요.\nService started. Connect to this PC's real IP, port "+s.Port+".\n같은 포트의 일반 서버는 중지한 상태로 두세요. / Keep the regular server stopped when using the same port.");});};Controls.Add(install);
        var remove=new Button {Text="서비스 삭제 / Remove service",Location=new Point(300,438),Size=new Size(240,34)};
        remove.Click+=delegate{Run(delegate{ServiceInstall.ConfirmRemove(this);});};Controls.Add(remove);
        status.SetBounds(20,489,780,60);Controls.Add(status);RefreshStatus();
        if(draft!=null){
            draft.Validate();address.Text=draft.Address;port.Value=draft.Port;password.Text=draft.Password;
            fps.SelectedItem=draft.Fps;edge.SelectedItem=draft.MaxEdge;
            status.Text+="\n현재 WinHomeDesk 창의 값을 불러왔습니다. / Loaded from the current WinHomeDesk window.";
        }
        if(readFailed)status.Text+="\n기존 연결 교체 설정을 읽지 못했습니다. / Could not load the replacement setting.";
        try{Icon=Icon.ExtractAssociatedIcon(Application.ExecutablePath);}catch{}
    }
    void AddField(string text,Control control,int y){Controls.Add(new Label {Text=text,Location=new Point(20,y+3),Size=new Size(250,25)});control.SetBounds(280,y,420,27);Controls.Add(control);}
    void RefreshStatus(){status.Text=ServiceInstall.Exists()?"서비스 등록됨 / Service registered":"서비스 미설치 / Service not installed";}
    void Run(Action action){Enabled=false;try{action();}catch(Exception e){MessageBox.Show(this,e.Message,"WinHomeDesk Service");}finally{Enabled=true;RefreshStatus();}}
}

internal static class ServiceEntry {
    internal static bool Handle(string[] args){
        bool prefill=ServiceDraftTransfer.ValidArguments(args);
        if(!prefill && (args.Length!=1 || (args[0]!="--session-agent" && args[0]!="--service-host" && args[0]!="--service-settings" && args[0]!="--service-remove")))return false;
        try {
            if(args.Length==1&&args[0]=="--session-agent") {WinHomeDeskService.Agent();return true;}
            if(args[0]=="--service-host"){if(!ServiceNative.IsSystem)throw new InvalidOperationException("LocalSystem service only");ServiceBase.Run(new WinHomeDeskService());return true;}
            bool admin;using(var id=WindowsIdentity.GetCurrent())admin=new WindowsPrincipal(id).IsInRole(WindowsBuiltInRole.Administrator);
            if(!admin){Process.Start(new ProcessStartInfo(Assembly.GetExecutingAssembly().Location,String.Join(" ",args)){UseShellExecute=true,Verb="runas"});return true;}
            Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
            if(args[0]=="--service-remove"){ServiceInstall.ConfirmRemove(null);return true;}
            var draft=prefill?ServiceDraftTransfer.Receive(args[2],Int32.Parse(args[3])):null;
            using(var form=new ServiceSetup(draft)){if(draft!=null)draft.Password=null;Application.Run(form);}return true;
        }catch(Exception e){if((args[0]=="--service-settings" || args[0]=="--service-remove") && Environment.UserInteractive)MessageBox.Show(e.Message,"WinHomeDesk Service");else ServicePaths.Log("fatal mode="+args[0]+": "+e.Message);Environment.ExitCode=1;return true;}
    }
}
