import pathlib,tempfile,subprocess
import sys, shutil, os
exe=pathlib.Path(shutil.which(sys.argv[1]) or sys.argv[1]).resolve() if len(sys.argv)>1 else pathlib.Path(__file__).resolve().parents[2]/'bin'/('guppy.exe' if os.name=='nt' else 'guppy')
with tempfile.TemporaryDirectory(prefix='guppy-iso-') as tmp:
 p=pathlib.Path(tmp);src=p/'src';src.mkdir();a=src/'A.TXT';a.write_bytes(b'hello')
 def run(out,*args):return subprocess.run([str(exe),'mkiso','-o','local:'+str(out),*['local:'+str(x) for x in args]]).returncode
 out=p/'out.iso';out.write_bytes(b'keep')
 assert run(out,a)!=0 and out.read_bytes()==b'keep'
 out.unlink()
 assert run(out,a,a)!=0 and not out.exists()
 assert run(out,p/'missing')!=0 and not out.exists()
 bad=src/'longfilename.txt';bad.write_bytes(b'x')
 assert run(out,src)!=0 and not out.exists()
 bad.unlink()
 if os.name=='nt':assert run('NUL.iso',a)!=0
 assert run(out,src)==0
 print('PASS existing output, duplicate, missing, invalid name, DOS device, valid retry')
