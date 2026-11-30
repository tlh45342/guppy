import pathlib,tempfile,subprocess,struct
root=pathlib.Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as t:
 p=pathlib.Path(t); img=p/"copy.dsk"; script=p/"test.gu"
 def run(cmd,ok=True):
  script.write_text("use -i "+img.as_posix()+" /dev/a\n"+cmd+"\n")
  r=subprocess.run([str(root/"bin/guppy.exe"),"do",str(script)],capture_output=True)
  assert (r.returncode==0)==ok,(r.stdout,r.stderr)
  return r.stdout.decode()+r.stderr.decode()
 for path,ok in [("J:/trailing-edge/uv5swre/unix_v5_rk.dsk",True),("J:/pdp11/unix_v5_rk.dsk",False)]:
  src=pathlib.Path(path); data=src.read_bytes(); img.write_bytes(data)
  out=run("fsck.svfs -n -v /dev/a",ok); print(out)
  assert ("FILESYSTEM CLEAN" if ok else "Lost blocks: 24") in out
  assert img.read_bytes()==data and src.read_bytes()==data
 img.write_bytes(bytes(4872*512))
 run("mkfs.svfs /dev/a")
 clean=img.read_bytes()
 assert "FILESYSTEM CLEAN" in run("fsck.svfs /dev/a")
 for off,value,label in [(1026,9,"Link errors: 1"),(82*512+1,255,"Invalid entries: 1")]:
  bad=bytearray(clean); bad[off]=value; img.write_bytes(bad)
  out=run("fsck.svfs /dev/a",False); assert label in out,out
  assert img.read_bytes()==bad
 img.write_bytes(clean)
 run("fsck.svfs -y /dev/a",False); assert img.read_bytes()==clean
 img.write_bytes(bytes(4872*512)); run("fsck.svfs /dev/a",False)
print("PASS: clean and damaged historical references, fresh mkfs, directory/link damage, repair rejection, invalid geometry")

