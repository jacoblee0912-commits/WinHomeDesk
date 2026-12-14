using System;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Reflection;
using System.Windows.Forms;

internal static class TestPrefill042 {
    const string Secret="test-only-app-password-042!";
    static void Check(bool ok,string text){if(!ok)throw new Exception(text);Console.WriteLine("PASS "+text);}
    static object Field(object o,string name){return o.GetType().GetField(name,BindingFlags.Instance|BindingFlags.NonPublic).GetValue(o);}
    [STAThread] static int Main(string[] args){
        if(args.Length==4&&args[0]=="--receive"){
            bool rejected=false;
            try{var d=ServiceDraftTransfer.Receive(args[1],Int32.Parse(args[2]));Check(d.Address=="127.0.0.1"&&d.Port==13391&&d.Password==Secret&&d.Fps==45&&d.MaxEdge==1440,"cross-process draft fields preserved");}
            catch{rejected=true;}
            return rejected==(args[3]=="reject")?0:1;
        }
        var draft=ServiceDraft.FromMain("127.0.0.1",13391,Secret,2,1);
        foreach(int q in new[]{0,1,2}){
            var d=ServiceDraft.FromMain("127.0.0.1",13391,Secret,2,q);
            Check(d.MaxEdge==new[]{1920,1440,0}[q],"quality mapping "+q);
            ServiceSettings.Create(d.Password,d.Address,d.Port,d.Fps,d.MaxEdge).Validate();
        }
        using(var form=new ServiceSetup(draft)){
            Check(((TextBox)Field(form,"address")).Text==draft.Address&&((NumericUpDown)Field(form,"port")).Value==draft.Port,"address and exact port prefilled");
            Check(((TextBox)Field(form,"password")).Text==Secret&&((TextBox)Field(form,"password")).UseSystemPasswordChar,"password prefilled and masked");
            Check((int)((ComboBox)Field(form,"fps")).SelectedItem==45&&(int)((ComboBox)Field(form,"edge")).SelectedItem==1440,"FPS and quality prefilled");
            Check(!((CheckBox)Field(form,"consent")).Checked,"secure desktop consent remains explicit");
        }
        foreach(bool reject in new[]{false,true})using(var transfer=new ServiceDraftTransfer()){
            Check(!transfer.Arguments.Contains(Secret)&&ServiceDraftTransfer.ValidArguments(transfer.Arguments.Split(' ')),"elevation arguments contain no password and validate");
            string command="--receive "+transfer.Id+" "+Process.GetCurrentProcess().Id+(reject?" reject":" accept");
            using(var child=Process.Start(new ProcessStartInfo(Assembly.GetExecutingAssembly().Location,command){UseShellExecute=false,CreateNoWindow=true})){
                bool denied=false;try{transfer.Send(draft,reject?child.Id+1:child.Id);}catch(IOException){denied=true;}
                if(reject)transfer.Dispose();
                Check(child.WaitForExit(20000)&&child.ExitCode==0,"receiver completed with expected outcome");
                Check(denied==reject,"receiver PID identity enforced");
            }
        }
        var listener=new TcpListener(IPAddress.Loopback,0);listener.Start();
        var settings=ServiceSettings.Create(Secret,"127.0.0.1",((IPEndPoint)listener.LocalEndpoint).Port,30,0);
        bool busy=false;try{ServiceInstall.RequireAvailableEndpoint(settings);}catch(InvalidOperationException){busy=true;}finally{listener.Stop();}
        Check(busy,"occupied port rejected before install mutations");ServiceInstall.RequireAvailableEndpoint(settings);
        Check(!ServiceDraftTransfer.ValidArguments(new[]{"--service-settings","--prefill","bad","42"}),"invalid draft identifier rejected");
        Console.WriteLine("No installation, elevation, settings writes or real password access. Actual UAC handoff not tested.");return 0;
    }
}
