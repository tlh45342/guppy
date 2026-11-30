import pathlib,tempfile,subprocess
root=pathlib.Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as t:
 p=pathlib.Path(t); img=p/"write.dsk"; script=p/"test.gu"
 img.write_bytes(bytes(4872*512))
 script.write_text("use -i "+img.as_posix()+" /dev/a\nmkfs.svfs /dev/a\n")
 subprocess.run([str(root/"bin/guppy.exe"),"do",str(script)],check=True)
 subprocess.run([str(root/"build/test_svfs_write.exe"),str(img)],check=True)
