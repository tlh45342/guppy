import pathlib,subprocess,tempfile,struct,os
exe=pathlib.Path(__file__).resolve().parents[2]/'bin'/('guppy.exe' if os.name=='nt' else 'guppy')
with tempfile.TemporaryDirectory(prefix='guppy-account-') as tmp:
 p=pathlib.Path(tmp);f=p/'test.img';s=p/'run.script'
 def run(*lines):
  s.write_text('\n'.join(('use -i test.img /dev/a',*lines))+'\n')
  r=subprocess.run([str(exe),str(s)],cwd=p,capture_output=True,text=True);assert r.returncode==0,r.stdout+r.stderr
 def check():
  with f.open('rb') as h:
   def read(off,n):h.seek(off);return h.read(n)
   sb=read(1024,1024);ic,bc,_,fb,fi,first,log=struct.unpack_from('<7I',sb);bs=1024<<log
   bpg,_,ipg=struct.unpack_from('<3I',sb,32);groups=(bc-first+bpg-1)//bpg
   sums=[0,0]
   for g in range(groups):
    bb,ib,it,gb,gi=struct.unpack_from('<IIIHH',read((first+1)*bs+32*g,32))
    for j,(addr,count,expected) in enumerate(((bb,min(bpg,bc-first-g*bpg),gb),(ib,min(ipg,ic-g*ipg),gi))):
     bits=read(addr*bs,bs);free=sum(not(bits[k//8]&(1<<(k%8))) for k in range(count))
     assert free==expected,(g,j,free,expected)
     assert all(bits[k//8]&(1<<(k%8)) for k in range(count,bs*8)),(g,j,'padding')
     sums[j]+=free
   assert sums==[fb,fi],(sums,fb,fi)
  w='/mnt/'+f.drive[0].lower()+'/'+f.as_posix()[3:] if os.name=='nt' else str(f)
  r=subprocess.run((['wsl','-d','Ubuntu','--'] if os.name=='nt' else [])+['e2fsck','-fn',w],capture_output=True,text=True)
  assert r.returncode==0,r.stdout+r.stderr
 for size in (16,144):
  with f.open('wb') as h:h.truncate(size*1024*1024)
  run('mkfs.ext2 /dev/a');check()
  run('mount /dev/a /','mkdir /TEST','umount /');check()
  print('PASS formatter accounting',size,'MiB',flush=True)
