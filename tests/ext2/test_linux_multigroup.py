import pathlib,subprocess,tempfile,hashlib,os
exe=pathlib.Path(__file__).resolve().parents[2]/'bin'/('guppy.exe' if os.name=='nt' else 'guppy')
with tempfile.TemporaryDirectory(prefix='guppy-ext-') as tmp:
 p=pathlib.Path(tmp);f=p/'linux.img';payload=p/'payload.bin';payload.write_bytes(bytes(range(256))*16384)
 def linux(*args):
  r=subprocess.run((['wsl','-d','Ubuntu','--'] if os.name=='nt' else [])+list(args),capture_output=True,text=True)
  assert r.returncode==0,r.stdout+r.stderr
 def guppy(*lines):
  s=p/'run.script';s.write_text('\n'.join(('use -i linux.img /dev/a','mount /dev/a /',*lines,'umount /'))+'\n')
  r=subprocess.run([str(exe),str(s)],cwd=p,capture_output=True,text=True)
  assert r.returncode==0,r.stdout+r.stderr
 w='/mnt/'+f.drive[0].lower()+'/'+f.as_posix()[3:] if os.name=='nt' else str(f)
 for bs in (1024,2048,4096):
  with f.open('wb') as h:h.truncate(32*1024*1024)
  linux('mke2fs','-q','-F','-t','ext2','-b',str(bs),'-g','1024','-I','128',w)
  linux('e2fsck','-fn',w)
  before=hashlib.sha256(f.read_bytes()).digest()
  guppy('ls -la /')
  assert hashlib.sha256(f.read_bytes()).digest()==before
  guppy('mkdir /GUPPY','lcp payload.bin /GUPPY/payload')
  linux('e2fsck','-fn',w)
  guppy('lget /GUPPY/payload output.bin')
  assert (p/'output.bin').read_bytes()==payload.read_bytes()
  (p/'output.bin').unlink()
  guppy('rm /GUPPY/payload')
  linux('e2fsck','-fn',w)
  print('PASS multigroup allocation/extraction/deletion',bs,flush=True)
