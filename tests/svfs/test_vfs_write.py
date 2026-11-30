from pathlib import Path
import tempfile, subprocess
with tempfile.TemporaryDirectory() as t:
 p=Path(t); img=p/'disk.img'; img.write_bytes(bytes(4872*512))
 a=p/'a.bin'; a.write_bytes(bytes(range(256))*40)
 b=p/'b.bin'; b.write_bytes(b'short')
 out=p/'out.bin'; out2=p/'out2.bin'
 script=p/'run.script'
 script.write_text(f'use -i {img.as_posix()} /dev/a\nmkfs.svfs /dev/a\nmount -t svfs -o rw /dev/a /\nmkdir /usr\nmkdir /usr/bin\nlcp {a.as_posix()} /usr/bin/test\nlget /usr/bin/test {out.as_posix()}\nlcp {b.as_posix()} /usr/bin/test\numount /\nfsck.svfs -n -v /dev/a\nmount -t svfs -o ro /dev/a /\nlget /usr/bin/test {out2.as_posix()}\numount /\n')
 r=subprocess.run(['bin/guppy.exe','do',str(script)],capture_output=True,text=True)
 print(r.stdout,r.stderr); assert r.returncode==0
 assert out.read_bytes()==a.read_bytes()
 assert out2.read_bytes()==b.read_bytes()
 print('PASS: writable VFS nested mkdir, indirect copy, overwrite/truncate, remount and fsck')
 before=img.read_bytes()
 for cmd in ["mount -t svfs /dev/a /\nmkdir /denied","mount -t svfs -o ro /dev/a /\nlcp "+a.as_posix()+" /usr/bin/test","mount -t svfs -o rw /dev/a /\nmkdir /missing/child","mount -t svfs -o rw /dev/a /\nmount -t svfs -o ro /dev/a /other"]:
     script.write_text(f'use -i {img.as_posix()} /dev/a\n'+cmd+'\n')
     r=subprocess.run(['bin/guppy.exe','do',str(script)],capture_output=True)
     assert r.returncode!=0,(cmd,r.stdout,r.stderr)
     assert img.read_bytes()==before
 print("PASS: default read-only, overwrite protection, missing parent, exclusive mount")
