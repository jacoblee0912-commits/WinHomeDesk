using System;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Windows.Forms;

class TestIntegration041 {
    static void Check(bool condition,string message){if(!condition)throw new Exception(message);Console.WriteLine("PASS "+message);}
    static object Field(object instance,string name){return instance.GetType().GetField(name,BindingFlags.Instance|BindingFlags.NonPublic).GetValue(instance);}
    static void Render(Form form,string path){
        form.StartPosition=FormStartPosition.Manual;form.Location=new Point(-20000,-20000);form.ShowInTaskbar=false;
        form.Show();Application.DoEvents();
        using(var b=new Bitmap(form.Width,form.Height)){form.DrawToBitmap(b,new Rectangle(Point.Empty,form.Size));b.Save(path);}
        form.Hide();
    }
    static object PreviewRegistration(Assembly assembly){
        var a=AppDomain.CurrentDomain.DefineDynamicAssembly(new AssemblyName("PreviewRegistration"),System.Reflection.Emit.AssemblyBuilderAccess.Run);
        var t=a.DefineDynamicModule("Preview").DefineType("ReadOnlyRegistration",TypeAttributes.Public);
        var contract=assembly.GetType("IStartupRegistration",true);t.AddInterfaceImplementation(contract);
        var read=t.DefineMethod("Read",MethodAttributes.Public|MethodAttributes.Virtual,typeof(string),Type.EmptyTypes);
        var il=read.GetILGenerator();il.Emit(System.Reflection.Emit.OpCodes.Ldnull);il.Emit(System.Reflection.Emit.OpCodes.Ret);t.DefineMethodOverride(read,contract.GetMethod("Read"));
        var write=t.DefineMethod("Write",MethodAttributes.Public|MethodAttributes.Virtual,typeof(void),new[]{typeof(string)});
        il=write.GetILGenerator();il.Emit(System.Reflection.Emit.OpCodes.Newobj,typeof(InvalidOperationException).GetConstructor(Type.EmptyTypes));il.Emit(System.Reflection.Emit.OpCodes.Throw);t.DefineMethodOverride(write,contract.GetMethod("Write"));
        return Activator.CreateInstance(t.CreateType());
    }
    [STAThread] static void Main(string[] args){
        Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
        var assembly=Assembly.LoadFrom(Path.GetFullPath(args[0]));
        var type=assembly.GetType("SurfaceDesk",true);
        using(var form=(Form)Activator.CreateInstance(type,new object[]{false,true})){
            var tree=new System.Text.StringBuilder();
            tree.AppendLine(form.ClientSize.ToString());
            foreach(Control c in form.Controls)tree.AppendLine(c.GetType().Name+"|"+c.Name+"|"+c.Bounds+"|"+c.Anchor);
            File.WriteAllText(args[1]+"-layout.txt",tree.ToString());
            Check(((NumericUpDown)Field(form,"port")).Value==3390,"regular server keeps port 3390");
            Check(((ComboBox)Field(form,"frameRate")).Items.Count==3,"existing FPS options retained");
            Check(form.Controls["LaunchRdcMan"]!=null,"existing RDCMan launcher retained");
            if(args.Length>2){
                var entry=assembly.GetType("ServiceEntry",true);
                var handler=entry.GetMethod("Handle",BindingFlags.Static|BindingFlags.NonPublic);
                Check(!(bool)handler.Invoke(null,new object[]{new string[0]}),"normal launch does not start service setup");
                Check(!(bool)handler.Invoke(null,new object[]{new[]{"--startup"}}),"existing login startup bypasses service setup");
                Check(!(bool)handler.Invoke(null,new object[]{new[]{"--service-host","unexpected"}}),"service host mode requires exact arguments");
                var registration=PreviewRegistration(assembly);
                using(var options=(Form)type.GetMethod("CreateOptionsDialog",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(form,new[]{registration})){
                    Check(options.Controls["RemoveService"] is Button,"service removal action available without changing regular settings");
                    Check(options.Controls["ServiceOptions"] is Button,"service available only as an additional settings action");
                    Check(options.Controls["LoginStartup"] is CheckBox && options.Controls["ClipboardEnabled"] is CheckBox,"existing startup and clipboard settings retained");
                    var replace=(CheckBox)options.Controls["ReplaceSession"];
                    Check(!replace.Checked&&replace.Text.Contains("기존 연결"),"regular server replacement defaults off");
                    Render(options,args[1]+"-options.png");
                    Check(replace.Right<options.ClientSize.Width&&replace.Bottom<options.Controls["ServiceOptions"].Top,"Korean replacement checkbox fits");
                }
                using(var service=(Form)Activator.CreateInstance(assembly.GetType("ServiceSetup",true),true))Render(service,args[1]+"-service.png");
                Render(form,args[1]+"-main.png");
                type.GetMethod("ApplyLanguage").Invoke(form,new object[]{"en"});
                Check(form.Text.Contains("0.4.14-preview")&&form.Text.Contains("RDP server"),"English main title translated");
                using(var options=(Form)type.GetMethod("CreateOptionsDialog",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(form,new[]{registration})){
                    Check(options.Controls["ServiceOptions"].Text.StartsWith("Sign-in"),"additional settings action translated");
                    Render(options,args[1]+"-options-en.png");
                    var replace=(CheckBox)options.Controls["ReplaceSession"];
                    Check(replace.Text.StartsWith("Replace")&&replace.Right<options.ClientSize.Width&&replace.Bottom<options.Controls["ServiceOptions"].Top,"English replacement checkbox fits");
                }
                Render(form,args[1]+"-main-en.png");
                ((ComboBox)Field(form,"addresses")).SelectedItem="127.0.0.1";
                ((NumericUpDown)Field(form,"port")).Value=13391;
                ((TextBox)Field(form,"password")).Text="preview-only-password-042!";
                ((ComboBox)Field(form,"frameRate")).SelectedIndex=2;
                ((ComboBox)Field(form,"quality")).SelectedIndex=1;
                var draft=type.GetMethod("CurrentServiceDraft",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(form,null);
                var dt=draft.GetType();
                Check((string)dt.GetField("Address").GetValue(draft)=="127.0.0.1"&&(int)dt.GetField("Port").GetValue(draft)==13391&&
                    (string)dt.GetField("Password").GetValue(draft)=="preview-only-password-042!"&&
                    (int)dt.GetField("Fps").GetValue(draft)==45&&(int)dt.GetField("MaxEdge").GetValue(draft)==1440,"unsaved main-window fields copied exactly");
                using(var service=(Form)Activator.CreateInstance(assembly.GetType("ServiceSetup",true),BindingFlags.Instance|BindingFlags.NonPublic,null,new[]{draft},null))Render(service,args[1]+"-prefilled-service.png");
            }
            type.GetMethod("ExitApplication").Invoke(form,null);
        }
        Console.WriteLine("No service installation, UAC prompt, server start, registry write or visible app window.");
    }
}
