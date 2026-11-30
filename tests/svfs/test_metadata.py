from pathlib import Path
import tempfile, subprocess, struct, time
with tempfile.TemporaryDirectory() as t:
    p=Path(t); img=p/'disk.img'; img.write_bytes(bytes(4872*512))
    src=p/'data'; src.write_bytes(b'x'*5000)
    script=p/'run.script'
    def run(cmd, ok=True):
        script.write_text(f'use -i {img.as_posix()} /dev/a\n'+cmd+'\n')
        r=subprocess.run(['bin/guppy.exe','do',str(script)],capture_output=True,text=True)
        assert (r.returncode==0)==ok,(cmd,r.stdout,r.stderr)
        return r.stdout
    def inode(i):
        return img.read_bytes()[1024+(i-1)*32:1024+i*32]
    def stamp(n,o):
        hi,lo=struct.unpack_from('<HH',n,o); return hi*65536+lo
    rw='mount -t svfs -o rw /dev/a /\n'
    run('mkfs.svfs /dev/a\n'+rw+'mkdir /dir\nlcp '+src.as_posix()+' /dir/file\numount /')
    root=inode(1)
    block=struct.unpack_from("<H",root,8)[0]
    di=struct.unpack_from("<H",img.read_bytes(),block*512+32)[0]
    block=struct.unpack_from("<H",inode(di),8)[0]
    fi=struct.unpack_from("<H",img.read_bytes(),block*512+32)[0]
    old=inode(fi); assert struct.unpack_from('<H',old)[0]&0o10000
    run(rw+'chmod 4750 /dir/file\nchown 255:42 /dir/file\nchmod 700 /dir\nchown 12:34 /dir\numount /')
    n=inode(fi); d=inode(di)
    assert struct.unpack_from('<H',n)[0]==0o114750
    assert n[3:5]==bytes([255,42]) and d[3:5]==bytes([12,34])
    assert struct.unpack_from('<H',d)[0]==0o140700
    assert n[5:]==old[5:] and n[2]==old[2]
    before=img.read_bytes()
    for cmd in ['chown 256:1 /dir/file','chown 1:256 /dir/file','chown 4294967296:1 /dir/file','chown -1:1 /dir/file','chmod 10000 /dir/file']:
        run(rw+cmd,False); assert img.read_bytes()==before
    for cmd in ['chmod 600 /dir/file','chown 1:2 /dir/file']:
        run('mount -t svfs -o ro /dev/a /\n'+cmd,False); assert img.read_bytes()==before
    time.sleep(2)
    run(rw+'lcp '+src.as_posix()+' /dir/file\numount /')
    assert stamp(inode(fi),28)>stamp(n,28)
    assert stamp(inode(fi),24)==stamp(n,24)
    assert 'FILESYSTEM CLEAN' in run('fsck.svfs -n /dev/a')
    print('PASS: metadata persistence, indirect flag, UID/GID bounds, read-only protection, mtime, fsck')
