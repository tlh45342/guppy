import hashlib
import pathlib
import shutil
import subprocess
import sys
import tempfile

root = pathlib.Path(__file__).resolve().parents[2]
src = pathlib.Path(sys.argv[1] if len(sys.argv)>1 else r"J:\pdp11\unix_v5_rk.dsk")
gold = src.read_bytes()
assert hashlib.sha256(gold).hexdigest()=="e7e5e5834590ca55907098bcfb63e0877e06e1a9f3a3b7303ff7a9b701e8e646"
def file_bytes(ino):
    x=gold[1024+(ino-1)*32:1024+ino*32]
    size=(x[5]<<16)|int.from_bytes(x[6:8],"little")
    ptr=[int.from_bytes(x[j:j+2],"little") for j in range(8,24,2)]
    if int.from_bytes(x[:2],"little")&0o10000:
        ptr=[int.from_bytes(gold[b*512+j:b*512+j+2],"little") if b else 0 for b in ptr for j in range(0,512,2)]
    return b"".join(gold[b*512:(b+1)*512] if b else bytes(512) for b in ptr)[:size]
with tempfile.TemporaryDirectory() as tmp:
    p=pathlib.Path(tmp)
    img=p/"v5.dsk"
    shutil.copyfile(src,img)
    def run(commands, ok=True):
        script=p/"test.gu"
        script.write_text("use -i "+img.as_posix()+" /dev/a\n"+commands+"\n")
        r=subprocess.run([str(root/"bin/guppy.exe"),"do",str(script)],capture_output=True)
        assert (r.returncode==0)==ok,(commands,r.stdout,r.stderr)
        return r.stdout
    mount="mount -t svfs -o ro /dev/a /\n"
    out=run(mount+"ls -la /\nstat /etc/passwd\ncd /etc\npwd")
    assert b"11" in out and b"Inode: 72" in out and b"home32" not in out
    assert file_bytes(72) in run(mount+"cat /etc/passwd")
    for name,ino in [("passwd",72),("unix",625)]:
        dest=p/name
        run(mount+"lget "+("/etc/passwd" if ino==72 else "/unix")+" "+dest.as_posix())
        assert dest.read_bytes()==file_bytes(ino)
    run(mount+"umount /\nmount -t svfs -o ro /dev/a /\nstat /etc/passwd\numount /")
    for cmd in ["mkdir /newdir","rm /etc/passwd","chmod 777 /etc/passwd","dd if=/dev/zero of=/dev/a bs=512 count=1"]:
        run(mount+cmd,False)
    run("mount -t svfs -o rw /dev/a /",False)
    assert img.read_bytes()==gold
    print("SVFS integration PASS: listing, stat, cat, extraction, remount, write rejection, checksum")
