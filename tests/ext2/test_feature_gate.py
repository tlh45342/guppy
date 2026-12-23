import pathlib,tempfile,subprocess,struct,hashlib
exe=pathlib.Path(__file__).resolve().parents[2]/'bin'/'guppy.exe'
with tempfile.TemporaryDirectory(prefix='guppy-ext-gate-') as tmp:
 p=pathlib.Path(tmp)
 def run(commands):
  s=p/'run.script';s.write_text(commands+'\n')
  return subprocess.run([str(exe),str(s)],cwd=p,capture_output=True,text=True)
 r=run('create base.img --size 16MiB\nuse -i base.img /dev/a\nmkfs.ext2 /dev/a\nmount /dev/a /\nmkdir /TEST\numount /\nfsck.ext2 /dev/a')
 print(r.stdout,r.stderr,flush=True);assert r.returncode==0
 base=(p/'base.img').read_bytes()
 for name,offset,value in [('recover',96,4),('journal',92,4),('extents',96,64),('64bit',96,128),('unknown-incompat',96,0x80000000),('bigalloc',100,512),('checksum',100,1024),('unknown-compat',92,0x80000000),('unclean-state',58,0),('bad-revision',76,2),('bad-blocksize',24,32)]:
  b=bytearray(base);struct.pack_into('<H' if offset==58 else '<I',b,1024+offset,value)
  f=p/'bad.img';f.write_bytes(b);before=hashlib.sha256(b).digest()
  for cmd in ('mount /dev/a /\nmkdir /BAD','fsck.ext2 /dev/a'):
   r=run('use -i bad.img /dev/a\n'+cmd)
   assert r.returncode!=0,(name,cmd,r.stdout,r.stderr)
   assert hashlib.sha256(f.read_bytes()).digest()==before,name
  print('PASS rejection and unchanged image:',name,flush=True)
