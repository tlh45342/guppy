import pathlib,tempfile,subprocess,struct
root=pathlib.Path(__file__).resolve().parents[2]
original=pathlib.Path("J:/pdp11/unix_v5_rk.dsk")
data=original.read_bytes()
with tempfile.TemporaryDirectory() as t:
 p=pathlib.Path(t); img=p/"copy.dsk"; script=p/"test.gu"
 def run(cmd,expected_rc):
  script.write_text("use -i "+img.as_posix()+" /dev/a\n"+cmd+"\n")
  r=subprocess.run([str(root/"bin/guppy.exe"),"do",str(script)],capture_output=True)
  assert (r.returncode==0)==(expected_rc==0),(r.stdout,r.stderr)
  return r.stdout.decode(),r.stderr.decode()
 img.write_bytes(data)
 for i,path in [(1,"1 /"),(623,"623 /home"),(624,"624 /etc/utmp"),(610,"No reachable pathname found for inode 610")]:
  out,err=run("ncheck /dev/a "+str(i),1); print(out,err); assert path in out and "incomplete traversal" in err
 out,err=run("ncheck /dev/a",1); assert "2 /bin" in out and "624 /etc/utmp" in out
 assert img.read_bytes()==data
 # Construct clean root with two names for inode 2, then add a directory cycle.
 clean=bytearray(4872*512)
 struct.pack_into("<HH",clean,512,80,4872)
 def inode(i,mode,size,b):
  off=1024+(i-1)*32
  struct.pack_into("<H",clean,off,mode); clean[off+2]=2
  struct.pack_into("<H",clean,off+6,size); struct.pack_into("<H",clean,off+8,b)
 def entry(b,j,i,name):
  struct.pack_into("<H14s",clean,b*512+j*16,i,name.encode())
 inode(1,0o140755,64,82); inode(2,0o100644,1,83)
 for j,(i,name) in enumerate([(1,"."),(1,".."),(2,"first"),(2,"second")]): entry(82,j,i,name)
 img.write_bytes(clean)
 out,err=run("ncheck /dev/a 2",0); assert "2 /first" in out and "2 /second" in out
 assert img.read_bytes()==clean
 inode(1,0o140755,80,82); entry(82,4,1,"cycle")
 img.write_bytes(clean)
 out,err=run("ncheck /dev/a",1); assert "1 /cycle" in out and "incomplete traversal" in err
 assert img.read_bytes()==clean
 for i in (0,1281,3,-1,"abc"): run("ncheck /dev/a "+str(i),1)
assert original.read_bytes()==data
print("PASS: paths, hard links, cycle guard, damaged directory, invalid inode, unchanged images")
