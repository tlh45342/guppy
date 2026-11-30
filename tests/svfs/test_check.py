import pathlib,tempfile,subprocess,struct
root=pathlib.Path.cwd()
with tempfile.TemporaryDirectory() as t:
 p=pathlib.Path(t); img=p/"test.dsk"; script=p/"test.gu"
 script.write_text("create -f raw "+img.as_posix()+" 2494464\nuse -i "+img.as_posix()+" /dev/a\nmkfs.svfs /dev/a\n")
 subprocess.run([str(root/"bin/guppy.exe"),"do",str(script)],check=True)
 original=img.read_bytes()
 def check(data,expected,field):
  img.write_bytes(data)
  r=subprocess.run([str(root/"build/test_svfs_check.exe"),str(img)],capture_output=True,text=True)
  assert r.returncode==expected and field in r.stdout,r.stdout
  assert img.read_bytes()==data
  print(r.stdout.strip())
 check(original,0,"lost=0")
 for offset,value,field in [(1034,82,"duplicate=1"),(1032,83,"free_owned=1"),(1032,0,"lost=1"),(1032,65535,"bad_blocks=1")]:
  data=bytearray(original); struct.pack_into("<H",data,offset,value); check(data,1,field)
 data=bytearray(original); struct.pack_into("<H",data,518,82); check(data,1,"free_owned=1")
