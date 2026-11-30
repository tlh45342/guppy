from pathlib import Path
import tempfile,subprocess
with tempfile.TemporaryDirectory() as t:
 p=Path(t); img=p/'disk.img'; img.write_bytes(bytes(4872*512)); a=p/'data'; a.write_bytes(b'x'*(512*220)); script=p/'run'
 script.write_text(f'use -i {img.as_posix()} /dev/a\nmkfs.svfs /dev/a\nmount -t svfs -o rw /dev/a /\nlcp {a.as_posix()} /file\nmkdir /empty\numount /\n')
 subprocess.run(['bin/guppy.exe','do',str(script)],check=True)
 base=img.read_bytes()
 for op in ['link','unlink','rename','create']:
  img.write_bytes(base)
  def run(n):
   r=subprocess.run(['build/test_svfs_extended_fault.exe',str(img),op,str(n)],capture_output=True,text=True)
   assert r.returncode==0,(op,n,r.stdout,r.stderr)
   return list(map(int,r.stdout.split()))
  total=run(0)[0]; dirty=0
  for n in range(1,total+1):
   img.write_bytes(base); v=run(n); assert v[1]==1
   dirty+=bool(any(v[3:]))
  print(op,total,'fault points;',dirty,'with detected inconsistencies')
