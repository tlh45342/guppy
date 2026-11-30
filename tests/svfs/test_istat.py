import pathlib, tempfile, subprocess, hashlib, sys
root=pathlib.Path(__file__).resolve().parents[2]
image=pathlib.Path(sys.argv[1] if len(sys.argv)>1 else "J:/pdp11/unix_v5_rk.dsk")
before=hashlib.sha256(image.read_bytes()).hexdigest()
with tempfile.TemporaryDirectory() as t:
 p=pathlib.Path(t); copy=p/"reference.dsk"; copy.write_bytes(image.read_bytes()); script=p/"test.gu"
 def run(ino,ok=True):
  script.write_text("use -i "+copy.as_posix()+" /dev/a\nistat /dev/a "+str(ino)+"\n")
  r=subprocess.run([str(root/"bin/guppy.exe"),"do",str(script)],capture_output=True,text=True)
  assert (r.returncode==0)==ok,(r.stdout,r.stderr)
  return r.stdout
 for ino,fields in [(623,["Type: directory","Size: 176","addr[0]: 3538"]),(624,["Type: regular file","Size: 144","addr[0]: 3538"]),(610,["Allocation: allocated","Inode: 610"]),(4,["Addressing: single indirect","addr[0]: 100"])]:
  out=run(ino); assert all(f in out for f in fields),out; print(out)
 raw=copy.read_bytes()
 free=next(i for i in range(2,1281) if raw[1024+(i-1)*32:1026+(i-1)*32]==b"\0\0")
 assert "Allocation: unallocated" in run(free)
 for ino in (0,1281,-1,"abc",65536,"999999999999"): run(ino,False)
 assert hashlib.sha256(copy.read_bytes()).hexdigest()==before
assert hashlib.sha256(image.read_bytes()).hexdigest()==before
print("PASS: inode metadata, orphan, indirect, unallocated, invalid numbers, unchanged image")
