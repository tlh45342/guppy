import pathlib,tempfile,subprocess,hashlib
root=pathlib.Path(__file__).resolve().parents[2]
original=pathlib.Path("J:/pdp11/unix_v5_rk.dsk")
data=original.read_bytes()
with tempfile.TemporaryDirectory() as t:
 p=pathlib.Path(t); img=p/"copy.dsk"; img.write_bytes(data); script=p/"test.gu"
 def run(cmd):
  script.write_text("use -i "+img.as_posix()+" /dev/a\n"+cmd+"\n")
  r=subprocess.run([str(root/"bin/guppy.exe"),"do",str(script)],capture_output=True)
  assert r.returncode==0,(r.stdout,r.stderr)
  return r.stdout
 for b,status in [(0,"RESERVED"),(231,"ALLOCATED"),(232,"LOST"),(3538,"MULTIPLY ALLOCATED"),(4000,"OUTSIDE FILESYSTEM"),(3589,"FREE")]:
  out=run("blkstat /dev/a "+str(b)); print(out.decode()); assert ("Status: "+status).encode() in out
 out=run("icheck /dev/a 3538"); assert b"inode 623" in out and b"inode 624" in out
 out=run("blkcat -x /dev/a 232"); print(out.decode()); assert b"0001d000" in out
 assert img.read_bytes()==data
assert original.read_bytes()==data
print("PASS: block queries and unchanged images")
