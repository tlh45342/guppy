import pathlib,subprocess,tempfile,hashlib
exe=pathlib.Path(__file__).resolve().parents[2]/'bin'/'guppy.exe'
with tempfile.TemporaryDirectory() as tmp:
 p=pathlib.Path(tmp);f=p/'test.img';f.write_bytes(b'\x5a'*(16*1024*1024));h=hashlib.sha256(f.read_bytes()).digest()
 def run(args,stdin=None):
  return subprocess.run([str(exe),*args],cwd=p,input=stdin,capture_output=True,text=True,timeout=60)
 for n in (2,3,4):
  cmd=f'mkfs.ext{n}'
  r=run([cmd,'--help']);assert r.returncode==0 and cmd in r.stdout,r
  for args in ([],['--bogus'],['/dev/a','--label'],['/dev/a','--label','A','--label','B'],['/dev/a','--label','x'*17],['/dev/a','--bogus']):
   assert run([cmd,*args]).returncode!=0,(cmd,args)
  if n!=2:
   s=p/'test.script';s.write_text(f'use -i test.img /dev/a\n{cmd} /dev/a --label TEST\n')
   r=run([str(s)]);assert r.returncode!=0 and 'not yet implemented' in r.stderr,r
   r=run([],f'{cmd} --help\nexit\n');assert cmd in r.stdout and 'not yet enabled' in r.stdout,r
  assert hashlib.sha256(f.read_bytes()).digest()==h
  print('PASS',cmd,flush=True)
