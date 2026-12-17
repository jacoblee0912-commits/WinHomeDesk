"""Two loopback FreeRDP clients, no input, audio, clipboard or stored credentials."""
import hashlib, os, secrets, shutil, socket, subprocess, tempfile, time
from pathlib import Path
from contextlib import ExitStack
import argparse, ctypes
parser=argparse.ArgumentParser()
parser.add_argument('--engine',required=True,type=Path)
parser.add_argument('--built',action='store_true',help='Overlay local native build')
parser.add_argument('--gfx',action='store_true',help='Request H.264 on the loopback probes')
args=parser.parse_args()
work=Path(__file__).resolve().parent
build=work/'build'
def change_screen(stack):
    # A static H.264 desktop may skip identical refreshes. Change a small
    # patch without activating a window, sending input or moving the cursor.
    ui=ctypes.WinDLL('user32',use_last_error=True)
    ui.CreateWindowExW.restype=ctypes.c_void_p
    hwnd=ui.CreateWindowExW(0x08000088,'STATIC',None,0x98000004,8,8,96,64,None,None,None,None)
    if not hwnd:raise ctypes.WinError(ctypes.get_last_error())
    handle=ctypes.c_void_p(hwnd)
    stack.callback(ui.DestroyWindow,handle)
    ui.UpdateWindow(handle)

def run(enabled,nla=False):
    with tempfile.TemporaryDirectory(dir=work) as tmp, ExitStack() as stack:
        d=Path(tmp)
        with socket.socket() as check:
            check.setsockopt(socket.SOL_SOCKET,socket.SO_EXCLUSIVEADDRUSE,1)
            check.bind(('127.0.0.1',13390))
        engine=d/'engine'
        shutil.copytree(args.engine,engine)
        exe=engine/'WinHomeDesk-engine.exe'
        if args.built:
            for dll in engine.glob('libfreerdp-shadow*.dll'):
                shutil.copy2(build/'server/shadow'/dll.name,dll)
            shutil.copy2(build/'server/shadow/cli/freerdp-shadow-cli.exe',exe)
        env={k:v for k,v in os.environ.items() if not k.startswith(('SURFACE_','WINHOME_'))}
        env['PATH']=os.pathsep.join([str(engine),str(build/'client/common'),env['PATH']])
        env['OPENSSL_MODULES']=str(engine/'ossl-modules')
        pw=secrets.token_hex(18)
        salt=secrets.token_bytes(16)
        serverenv=dict(env,SURFACE_DESK_DATA=str(d/'cert'),SURFACE_DESK_HASH=hashlib.pbkdf2_hmac('sha1',pw.encode(),salt,200000,32).hex(),SURFACE_DESK_SALT=salt.hex(),SURFACE_DESK_FPS='20',SURFACE_DESK_MAX_EDGE='1280',SURFACE_DESK_CAPTURE='gdi',SURFACE_DESK_AUDIO='0',WINHOME_DESK_CLIPBOARD='0',WINHOME_DESK_REPLACE_SESSION=str(int(enabled)))
        if nla:
            api=ctypes.WinDLL('bcrypt')
            alg=ctypes.c_void_p()
            digest=ctypes.create_string_buffer(16)
            assert api.BCryptOpenAlgorithmProvider(ctypes.byref(alg),'MD4',None,0)==0
            raw=pw.encode('utf-16le')
            assert api.BCryptHash(alg,None,0,raw,len(raw),digest,16)==0
            api.BCryptCloseAlgorithmProvider(alg,0)
            serverenv['WINHOME_DESK_NT_HASH']=digest.raw.hex()
            env['SURFACE_PROBE_NLA']='1'
            print('NLA enabled')
        env['SURFACE_PROBE_PROGRESS']='1'
        if args.gfx:env['SURFACE_PROBE_GFX']='420'
        def start(cmd,e,label):
            f=stack.enter_context((d/label).open('wb'))
            p=subprocess.Popen(cmd,cwd=d,env=e,stdout=f,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
            def close():
                if p.poll() is None:p.terminate()
                p.wait(timeout=6)
            stack.callback(close)
            return p
        def log(label):return (d/label).read_bytes().decode('utf8',errors='replace')
        def wait(key,n=1):
            end=time.monotonic()+9
            while time.monotonic()<end and server.poll() is None:
                if log('server').count(key)>=n:return
                time.sleep(.05)
            raise AssertionError(key+' '+log('server')[-1000:])
        def client(label,valid=True,ms=24000):
            return start([build/'surface-probe.exe'],dict(env,SURFACE_PROBE_PASSWORD=pw if valid else secrets.token_hex(17),SURFACE_PROBE_DURATION_MS=str(ms),SURFACE_PROBE_REFRESH_MS='250'),label)
        server=start([exe,'/bind-address:127.0.0.1','/port:13390','/sec:tls','+auth','+may-view','-may-interact','/max-connections:1','/log-level:INFO','-rfx','-nsc','+bitmap-compat','-gfx-progressive','+gfx','+gfx-planar','+gfx-avc420','-gfx-avc444'],serverenv,'server')
        wait('LISTENING port=13390')
        wait('SESSION replace='+('on' if enabled else 'off'))
        try:
            first=client('A',ms=24000 if enabled else 4000)
            wait('SESSION security_protocol=')
            time.sleep(.8)
            assert first.poll() is None
            if not enabled:
                second=client('B',ms=1000)
                assert second.wait(6)!=0 and first.poll() is None and log('server').count('authentication: accepted')==1
                assert first.wait(6)==0
                print('PASS off: second refused, original received frames and remained active')
                return
            with socket.create_connection(('127.0.0.1',13390),timeout=2):
                time.sleep(.25)
                progress='PROBE decoded=' if args.gfx else 'PROBE frame='
                count=log('A').count(progress)
                other=client('extra',ms=700)
                assert other.wait(5)!=0
                with ExitStack() as draw:
                    if args.gfx:change_screen(draw)
                    until=time.monotonic()+3
                    while time.monotonic()<until and log('A').count(progress)<=count:time.sleep(.1)
                assert first.poll() is None and log('A').count(progress)>count, (count,log('A').count(progress))
                print('PASS incomplete handshake and third connection do not stall the active session')
            wait('SESSION closed')
            bad=client('bad',False,1000)
            if not nla:wait('authentication: rejected')
            assert bad.wait(6)!=0 and first.poll() is None and 'replacement requested' not in log('server')
            wait('SESSION closed',2)
            print('PASS wrong password keeps the current session')
            second=client('B')
            wait('replacement complete')
            assert first.wait(6)==0 and second.poll() is None
            wait('SESSION security_protocol=',2)
            time.sleep(.7)
            third=client('C',ms=1700)
            wait('replacement complete',2)
            assert second.wait(6)==0 and third.wait(6)==0
            wait('SESSION closed',5)
            assert 'PROBE disconnect_info=5' in log('A') and 'PROBE disconnect_info=5' in log('B')
            if args.gfx:
                assert 'CODEC name=avc420' in log('server')
                assert all('gfx_decoded=0 ' not in log(label) for label in ('A','B','C'))
            print('PASS A -> B -> C, prior clients exited early and all three received frames')
            fourth=client('D',ms=1000)
            assert fourth.wait(6)==0 and server.poll() is None
            assert log('server').count('replacement complete')==2
            if nla:assert 'security_protocol=2 ' in log('server')
            print('PASS listener accepts a fresh session after normal disconnect')
        except Exception:
            for f in ('server','A','B','bad','C','D'):
                if (d/f).exists():print(f,'\n'.join(x for x in log(f).splitlines() if 'PROBE frame=' not in x)[-950:])
            raise
if __name__=='__main__':
    run(False)
    run(True)
    run(True,True)
