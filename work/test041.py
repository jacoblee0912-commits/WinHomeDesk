from pathlib import Path
import argparse, os, subprocess
p=argparse.ArgumentParser();p.add_argument('--baseline',required=True);a=p.parse_args()
w=Path(__file__).resolve().parent
out=w/'integration041-tests-ui';out.mkdir(exist_ok=True)
csc=Path(os.environ['WINDIR'])/'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
subprocess.run([str(csc),'/nologo','/platform:x64','/out:'+str(w/'TestIntegration041.exe'),'/reference:System.Windows.Forms.dll','/reference:System.Drawing.dll',str(w/'TestIntegration041.cs')],check=True)
for name,binary in [('baseline',a.baseline),('integrated',str(w/'WinHomeDesk.exe'))]:
    cmd=[str(w/'TestIntegration041.exe'),binary,str(out/name)]
    if name=='integrated':cmd.append('--check-integration')
    subprocess.run(cmd,check=True,timeout=30)
assert (out/'baseline-layout.txt').read_text()==(out/'integrated-layout.txt').read_text(),'Main control layout differs from previous version'
print('PASS original main control types, count, positions, sizes and anchors unchanged')
