import pathlib, tempfile, subprocess, struct
root=pathlib.Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as t:
    p=pathlib.Path(t)
    img=p/"rk05.dsk"
    script=p/"workflow.gu"
    def run(cmd,ok=True):
        script.write_text(cmd+"\n")
        r=subprocess.run([str(root/"bin/guppy.exe"),"do",str(script)],capture_output=True)
        assert (r.returncode==0)==ok,(cmd,r.stdout,r.stderr)
        return r.stdout
    attach="use -i "+img.as_posix()+" /dev/a\n"
    run("create -f raw "+img.as_posix()+" 2494464")
    assert img.stat().st_size==2494464
    run(attach+"mkfs.svfs /dev/a --blocks 4000")
    before=img.read_bytes()
    boot=p/"boot.bin"; payload=bytes(range(123)); boot.write_bytes(payload)
    run(attach+"dd if=local:"+boot.as_posix()+" of=/dev/a bs=512 count=1 conv=sync,notrunc")
    after=img.read_bytes()
    assert after[:512]==payload+bytes(389) and after[512:]==before[512:]
    out=p/"readback.bin"
    run(attach+"dd if=/dev/a of=local:"+out.as_posix()+" bs=512 count=1")
    assert out.read_bytes()==after[:512]
    print("PASS: create, format, bootstrap write and readback in separate sessions")
    mount=attach+"mount -t svfs -o ro /dev/a /\n"
    print(run(mount+"ls -la /\nstat /\numount /").decode(errors="replace"))
    assert img.read_bytes()==after
    for n in ("0","83","4873","65536","-1","abc"):
        run(attach+"mkfs.svfs /dev/a --blocks "+n,False)
        assert img.read_bytes()==after
    print("PASS: six invalid geometries rejected without changes")
    for offset in (512,1024,82*512):
        bad=bytearray(after); bad[offset:offset+32]=bytes(32); img.write_bytes(bad)
        run(mount,False)
    print("PASS: corrupt superblock, root inode and root directory rejected")
