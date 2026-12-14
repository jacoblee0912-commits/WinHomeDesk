from pathlib import Path
import os,subprocess
w=Path(__file__).resolve().parent
csc=Path(os.environ['WINDIR'])/'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
sources=['RestartBackoff.cs','ServiceHost.cs','ServiceNative.cs','ServiceSetup.cs','ServiceDraft.cs','TestService040.cs','TestPrefill042.cs']
subprocess.run([str(csc),'/nologo','/platform:x64','/out:'+str(w/'TestPrefill042.exe'),'/main:TestPrefill042',
 '/reference:System.Security.dll','/reference:System.ServiceProcess.dll','/reference:System.Windows.Forms.dll',
 '/reference:System.Drawing.dll','/reference:Microsoft.CSharp.dll',*[str(w/'service'/f) for f in sources],str(w/'AppCredentials.cs')],check=True)
subprocess.run([str(w/'TestPrefill042.exe')],check=True,timeout=65)
