from pathlib import Path
import argparse,os,subprocess
p=argparse.ArgumentParser();p.add_argument('--compiler',required=True);a=p.parse_args();w=Path(__file__).resolve().parent
subprocess.run([a.compiler,str(w/'test_service040.c'),'-o',str(w/'test_service040.exe'),'-ladvapi32','-luser32'],check=True)
subprocess.run([str(w/'test_service040.exe')],check=True,timeout=10)
csc=Path(os.environ['WINDIR'])/'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
subprocess.run([str(csc),'/nologo','/target:exe','/platform:x64','/out:'+str(w/'TestService040.exe'),'/main:TestService040',
 '/reference:System.Security.dll','/reference:System.ServiceProcess.dll','/reference:System.Windows.Forms.dll','/reference:System.Drawing.dll','/reference:Microsoft.CSharp.dll',str(w/'service/ServiceHost.cs'),str(w/'service/RestartBackoff.cs'),str(w/'service/ServiceDraft.cs'),str(w/'service/ServiceNative.cs'),str(w/'service/ServiceSetup.cs'),str(w/'service/TestService040.cs'),str(w/'AppCredentials.cs')],check=True)
out=w/'service040-tests-ui';out.mkdir(exist_ok=True)
subprocess.run([str(w/'TestService040.exe'),str(out/'setup.png')],check=True,timeout=15)
