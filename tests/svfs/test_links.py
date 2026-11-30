from pathlib import Path
import tempfile,subprocess
with tempfile.TemporaryDirectory() as t:
 p=Path(t); img=p/'disk.img'; img.write_bytes(bytes(4872*512)); a=p/'data'; a.write_bytes(b'hello'*2000); script=p/'run'; out=p/'out'
 def run(cmd,ok=True):
  script.write_text(f'use -i {img.as_posix()} /dev/a\n'+cmd+'\n')
  r=subprocess.run(['bin/guppy.exe','do',str(script)],capture_output=True,text=True)
  assert (r.returncode==0)==ok,(cmd,r.stdout,r.stderr)
  return r.stdout
 rw='mount -t svfs -o rw /dev/a /\n'
 run('mkfs.svfs /dev/a\n'+rw+'mkdir /a\nmkdir /b\nlcp '+a.as_posix()+' /a/file\nln /a/file /b/link\nrm /a/file\nmv /b/link /a/moved\nlget /a/moved '+out.as_posix()+'\numount /')
 assert out.read_bytes()==a.read_bytes()
 assert 'FILESYSTEM CLEAN' in run('fsck.svfs -n /dev/a')
 before=img.read_bytes()
 for cmd in ['rmdir /a','ln /a /bad','mv /a/moved /b','rm /a','rmdir /','mv /a/moved /a/.']:
  run(rw+cmd,False); assert img.read_bytes()==before
 run(rw+'rm /a/moved\nrmdir /a\nrmdir /b\numount /')
 result=run('fsck.svfs -n /dev/a'); print(result)
 assert 'Free blocks: 4789' in result and 'Free inodes: 1279' in result and 'FILESYSTEM CLEAN' in result
 print('PASS: link, rename, removal and exact baseline')
