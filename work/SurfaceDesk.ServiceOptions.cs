using System;
using System.Diagnostics;
using System.Windows.Forms;

public sealed partial class SurfaceDesk {
    void RemoveOptionalService(Form owner){
        try {
            if(StartupTask.IsElevated)ServiceInstall.ConfirmRemove(owner);
            else Process.Start(new ProcessStartInfo(Application.ExecutablePath,"--service-remove"){UseShellExecute=true,Verb="runas"});
        }catch(System.ComponentModel.Win32Exception ex){if(ex.NativeErrorCode!=1223)MessageBox.Show(owner,ex.Message,"WinHomeDesk");}
        catch(Exception ex){MessageBox.Show(owner,ex.Message,"WinHomeDesk");}
    }
    ServiceDraft CurrentServiceDraft(){return ServiceDraft.FromMain(Convert.ToString(addresses.SelectedItem),(int)port.Value,password.Text,frameRate.SelectedIndex,quality.SelectedIndex);}
    async void ShowServiceOptions(Form owner) {
        try {
            var draft=CurrentServiceDraft();
            if(StartupTask.IsElevated) {
                using(var dialog=new ServiceSetup(draft))dialog.ShowDialog(owner);
            } else {
                // The normal UI and its saved settings are left in place. Only
                // this explicit additional-settings action requests elevation.
                using(var transfer=new ServiceDraftTransfer())
                using(var child=Process.Start(new ProcessStartInfo(Application.ExecutablePath,transfer.Arguments) {UseShellExecute=true,Verb="runas"})) {
                    if(child==null)throw new InvalidOperationException("Service settings process did not start");
                    await System.Threading.Tasks.Task.Run(()=>transfer.Send(draft,child.Id));
                }
            }
            draft.Password=null;
        } catch(System.ComponentModel.Win32Exception ex) {
            if(ex.NativeErrorCode==1223)return; // UAC cancelled; no settings changed.
            MessageBox.Show(owner,ex.Message,"WinHomeDesk");
        } catch(Exception ex) {MessageBox.Show(owner,ex.Message,"WinHomeDesk");}
    }
}
