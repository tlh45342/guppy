import pathlib,tempfile,subprocess,os,struct
import sys, shutil, os
exe=pathlib.Path(shutil.which(sys.argv[1]) or sys.argv[1]).resolve() if len(sys.argv)>1 else pathlib.Path(__file__).resolve().parents[2]/'bin'/('guppy.exe' if os.name=='nt' else 'guppy')
with tempfile.TemporaryDirectory(prefix='guppy-iso-') as tmp:
 p=pathlib.Path(tmp);a=p/'hello.txt';a.write_bytes(b'hello');os.utime(a,(1704164646,1704164646))
 for opt,expected in [([],bytes([126,1,1,0,0,0,0])),(['--timestamps'],bytes([124,1,2,3,4,6,0]))]:
  out=p/('actual.iso' if opt else 'fixed.iso')
  subprocess.run([str(exe),'mkiso','-o','local:'+str(out),*opt,'local:'+str(a)],check=True)
  b=out.read_bytes();l=struct.unpack_from('<I',b,32768+158)[0];pos=l*2048+68
  assert b[pos+18:pos+25]==expected,(b[pos+18:pos+25],expected)
  assert b[pos+33:pos+33+b[pos+32]]==b'HELLO.TXT;1'
 print('PASS deterministic and source UTC timestamps; lowercase explicit filename')
