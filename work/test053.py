"""Clipboard regression suite: no real clipboard writes or network connections."""
from pathlib import Path
import argparse, os, subprocess
p=argparse.ArgumentParser();p.add_argument('--compiler',required=True);p.add_argument('--runtime',required=True);a=p.parse_args()
w=Path(__file__).resolve().parent;b=w/'build';src=w/'FreeRDP';reports=[]
for stem in ['test_clipboard053','test_clipboard052','test_clipboard051','test_clipboard050','test_clipboard049','test_clipboard048','test_clipboard_image_ui048','test_clipboard047','test_clipboard035','test_clipboard036','test_clipboard037','test_clipboard_wire037']:
    cmd=[a.compiler,str(w/(stem+'.cpp')),'-o',str(w/(stem+'.exe')),'-std=c++17','-DUNICODE','-D_UNICODE','-DNONAMELESSUNION','-DWIN32_LEAN_AND_MEAN','-D_WIN32_WINNT=0x0601']
    cmd+=['-I'+str(x) for x in [src/'include',b/'include',src/'winpr/include',b/'winpr/include']]
    cmd+=['-L'+str(x) for x in [b/'server/common',b/'libfreerdp',b/'winpr/libwinpr']]
    cmd+=['-lfreerdp-server3','-lfreerdp3','-lwinpr3','-lole32','-lshell32','-luuid','-luser32','-lwindowscodecs','-static-libstdc++','-static-libgcc']
    subprocess.run(cmd,check=True)
    env=os.environ.copy();env['PATH']=str(Path(a.runtime).resolve())+os.pathsep+env['PATH']
    r=subprocess.run([str(w/(stem+'.exe'))],env=env,capture_output=True,timeout=30)
    text=(r.stdout+r.stderr).decode('utf-8',errors='replace');reports.append(stem+'\n'+text)
    print(stem+': '+str(r.returncode));print('\n'.join(x for x in text.splitlines() if x.startswith(('PASS','SKIP')) or 'Assertion' in x))
    if r.returncode:
        (w/'clipboard053-tests.txt').write_text('\n'.join(reports),encoding='utf-8')
        raise SystemExit(r.returncode)
(w/'clipboard053-tests.txt').write_text('\n'.join(reports),encoding='utf-8')
