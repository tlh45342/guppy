import pathlib,tempfile,subprocess,struct
root=pathlib.Path(__file__).resolve().parents[2]
original=pathlib.Path("J:/pdp11/unix_v5_rk.dsk")
data=original.read_bytes()
def expected(i):
 r=data[1024+(i-1)*32:1024+i*32]
 mode=struct.unpack_from("<H",r)[0]
 size=r[5]*65536+struct.unpack_from("<H",r,6)[0]
 a=struct.unpack_from("<8H",r,8)
 out=b""
 for j in range((size+511)//512):
  b=a[j] if not mode&0o10000 else struct.unpack_from("<H",data,a[j//256]*512+2*(j%256))[0] if a[j//256] else 0
  out+=data[b*512:(b+1)*512] if b else bytes(512)
 return out[:size]
with tempfile.TemporaryDirectory() as t:
 p=pathlib.Path(t); img=p/"copy.dsk"; img.write_bytes(data); script=p/"test.gu"
 def run(cmd,ok=True):
  script.write_text("use -i "+img.as_posix()+" /dev/a\n"+cmd+"\n")
  r=subprocess.run([str(root/"bin/guppy.exe"),"do",str(script)],capture_output=True)
  assert (r.returncode==0)==ok,(r.stdout,r.stderr)
  return r.stdout
 for i in (1,4,72,610,612,613,614,615,620,621,622):
  out=run("icat /dev/a "+str(i)); assert out==expected(i),(i,len(out),len(expected(i)))
  if i>=610: print(i,len(out),repr(out[:160]))
 for i in (0,616,1281,-1,"abc"): run("icat /dev/a "+str(i),False)
 out=run("icat -x /dev/a 610"); assert b"00000070" in out; print(out.decode())
 assert img.read_bytes()==data
assert original.read_bytes()==data
print("PASS: exact binary extraction, direct/indirect, directory, orphan, invalid inode, unchanged images")
