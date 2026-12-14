from pathlib import Path
import os,subprocess
w=Path(__file__).resolve().parent
csc=Path(os.environ['WINDIR'])/'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
subprocess.run([str(csc),'/nologo','/platform:x64','/out:'+str(w/'TestLaunch043.exe'),
    str(w/'service/ServiceNative.cs'),str(w/'service/RestartBackoff.cs'),str(w/'service/TestLaunch043.cs')],check=True)
subprocess.run([str(w/'TestLaunch043.exe')],check=True,timeout=15)
