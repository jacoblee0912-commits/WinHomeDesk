"""Package the integrated UI with the previously verified service engine.
No local credentials, certificates or user settings are included.
"""
from pathlib import Path
import argparse,hashlib,json,os,shutil,subprocess,zipfile,re
import pefile
from manual_package import verify_manual, include_manual, MANUAL_FILES
p=argparse.ArgumentParser();p.add_argument('--base',required=True);p.add_argument('--output',required=True);p.add_argument('--native-build');a=p.parse_args()
w=Path(__file__).resolve().parent;repo=w.parent;out=Path(a.output).resolve();out.mkdir(parents=True,exist_ok=True)
with pefile.PE(str(w/'WinHomeDesk.exe')) as binary_pe:
    info=binary_pe.VS_FIXEDFILEINFO[0]
    version=f'{info.FileVersionMS >> 16}.{info.FileVersionMS & 0xffff}.{info.FileVersionLS >> 16}-preview'
manual=verify_manual(repo,version,w/'WinHomeDesk.exe')
stage=out/('WinHomeDesk-'+version);stage.mkdir()
include_manual(repo,stage,manual)
# Keep native engine/runtimes/licenses byte-for-byte from the service preview.
with zipfile.ZipFile(a.base) as z:
    assert z.testzip() is None
    for n in z.namelist():
        rel='/'.join(n.split('/')[1:])
        if not rel or n.endswith('/') or not (rel.startswith(('engine/','licenses/')) or rel=='WinHomeDesk.ico'):continue
        if Path(rel).is_absolute() or '..' in Path(rel).parts:raise ValueError('Unsafe archive path')
        dest=stage/rel;dest.parent.mkdir(parents=True,exist_ok=True);dest.write_bytes(z.read(n))
if a.native_build:
    build=Path(a.native_build).resolve()
    for old in list((stage/'engine').glob('libfreerdp*.dll'))+list((stage/'engine').glob('libwinpr*.dll')):
        matches=list(build.rglob(old.name))
        if len(matches)!=1:raise ValueError('Missing/ambiguous rebuilt DLL '+old.name)
        shutil.copy2(matches[0],old)
    shutil.copy2(build/'server/shadow/cli/freerdp-shadow-cli.exe',stage/'engine/WinHomeDesk-engine.exe')
shutil.copy2(w/'WinHomeDesk.exe',stage/'WinHomeDesk.exe')
for lang in ['ko','en']:
    shutil.copy2(repo/f'docs/INTEGRATED.{lang}.md',stage/f'README.{lang}.md')
    for doc in ['SERVICE','CLIPBOARD','WINDOWS_MULTIMONITOR']:
        shutil.copy2(repo/f'docs/{doc}.{lang}.md',stage/f'{doc}.{lang}.md')
names={x.name.lower() for x in stage.rglob('*.dll')};audit=[]
for binary in stage.rglob('*'):
    if binary.suffix.lower() not in ['.exe','.dll']:continue
    pe=pefile.PE(str(binary));assert pe.FILE_HEADER.Machine==0x8664
    imports=[x.dll.decode() for attr in ['DIRECTORY_ENTRY_IMPORT','DIRECTORY_ENTRY_DELAY_IMPORT'] for x in getattr(pe,attr,[])]
    for name in imports:
        if name.lower() in names or name.lower().startswith(('api-ms-','ext-ms-')):continue
        assert (Path(os.environ['WINDIR'])/'System32'/name).exists(),(binary,name)
    audit.append({'file':str(binary.relative_to(stage)),'imports':imports});pe.close()
(out/'dependency-audit.json').write_text(json.dumps(audit,indent=2),encoding='utf-8')
env=os.environ.copy();env['PATH']=str(Path(os.environ['WINDIR'])/'System32')
for key in ['WINHOME_DESK_SERVICE_DESKTOP','WINHOME_DESK_MONITOR_DEVICE']:env.pop(key,None)
env.update(SURFACE_DESK_ALL_MONITORS='0',SURFACE_DESK_MAX_EDGE='1920')
run=subprocess.run([str(stage/'engine/WinHomeDesk-engine.exe'),'/monitors'],cwd=stage,env=env,capture_output=True,timeout=15)
text=(run.stdout+run.stderr).decode('utf-8',errors='replace')
assert run.returncode in [0,-2001,4294965295] and re.search(r'MONITOR_LIST count=[1-9]',text),text
(out/'engine-smoke.txt').write_text(text,encoding='utf-8')
manifest={str(f.relative_to(stage)).replace('\\','/'):hashlib.sha256(f.read_bytes()).hexdigest() for f in stage.rglob('*') if f.is_file()}
(stage/'SHA256.json').write_text(json.dumps(manifest,indent=2),encoding='utf-8')
target=out/(stage.name+'-Windows-x64.zip')
with zipfile.ZipFile(target,'w',zipfile.ZIP_DEFLATED,compresslevel=9) as z:
    for f in stage.rglob('*'):
        if f.is_file():z.write(f,f.relative_to(out))
with zipfile.ZipFile(target) as z:
    assert z.testzip() is None
    for name in MANUAL_FILES:assert stage.name+'/Manual/'+name in z.namelist()
    assert stage.name+'/Manual.html' in z.namelist()
    for name,sha in manifest.items():assert hashlib.sha256(z.read(stage.name+'/'+name)).hexdigest()==sha
print(target);print('SHA256',hashlib.sha256(target.read_bytes()).hexdigest())
print('PASS reviewed offline manual + AI guide, x64 dependency audit, clean-PATH engine enumeration, manifest and ZIP integrity; no installation performed')
