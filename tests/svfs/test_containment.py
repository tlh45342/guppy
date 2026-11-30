from pathlib import Path
import tempfile,subprocess
with tempfile.TemporaryDirectory() as t:
 p=Path(t); img=p/'disk.img'; img.write_bytes(bytes(4872*512)); a=p/'data'; a.write_bytes(b'x'*4096); script=p/'run'
 script.write_text(f'use -i {img.as_posix()} /dev/a\nmkfs.svfs /dev/a\nmount -t svfs -o rw /dev/a /\nlcp {a.as_posix()} /file\nmkdir /empty\numount /\n')
 subprocess.run(['bin/guppy.exe','do',str(script)],check=True)
 subprocess.run(['build/test_svfs_containment.exe',str(img)],check=True)
