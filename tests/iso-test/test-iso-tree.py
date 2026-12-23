import pathlib, tempfile, subprocess, struct
import sys, shutil, os
exe=pathlib.Path(shutil.which(sys.argv[1]) or sys.argv[1]).resolve() if len(sys.argv)>1 else pathlib.Path(__file__).resolve().parents[2]/'bin'/('guppy.exe' if os.name=='nt' else 'guppy')
with tempfile.TemporaryDirectory(prefix='guppy-iso-') as tmp:
 p=pathlib.Path(tmp); src=p/'source';src.mkdir();(src/'sub').mkdir();(src/'sub'/'empty').mkdir()
 expected={}
 for i in range(80):
  n=f'F{i:03}.TXT';data=bytes([i])* (i*100);(src/n).write_bytes(data);expected[n]=data
 (src/'sub'/'DATA.BIN').write_bytes(b'abc'*1000);expected['SUB/DATA.BIN']=b'abc'*1000
 iso=p/'tree.iso';subprocess.run([str(exe),'mkiso','-o','local:'+str(iso),'local:'+str(src)],check=True)
 b=iso.read_bytes();found={}
 def walk(l,z,prefix):
  pos=l*2048;end=pos+z
  while pos<end:
   k=b[pos]
   if not k:pos=(pos//2048+1)*2048;continue
   a,n=struct.unpack_from('<I',b,pos+2)[0],struct.unpack_from('<I',b,pos+10)[0]
   name=b[pos+33:pos+33+b[pos+32]]
   if name not in (b'\0',b'\1'):
    name=name.decode().split(';')[0]
    if b[pos+25]&2:walk(a,n,prefix+name+'/')
    else:found[prefix+name]=b[a*2048:a*2048+n]
   pos+=k
 walk(struct.unpack_from('<I',b,32768+158)[0],struct.unpack_from('<I',b,32768+166)[0],'')
 assert found==expected
 script=p/'read.script'; second=p/'second.iso'
 script.write_text(f'use -i tree.iso /dev/a\nmount /dev/a /\nmkiso -o local:second.iso /\numount /\n')
 subprocess.run([str(exe),str(script)],cwd=p,check=True)
 assert second.read_bytes()==b
 print('PASS 81 files, nested directories, multi-sector root, VFS round trip')
