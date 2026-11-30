import pathlib, tempfile, subprocess, struct
root=pathlib.Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as t:
    p=pathlib.Path(t)
    img=p/"new.dsk"
    script=p/"test.gu"
    def run(cmd,ok=True):
        script.write_text("use -i "+img.as_posix()+" /dev/a\n"+cmd+"\n")
        r=subprocess.run([str(root/"bin/guppy.exe"),"do",str(script)],capture_output=True)
        assert (r.returncode==0)==ok,(cmd,r.stdout,r.stderr)
        return r.stdout
    for n in (4000,4872):
        original=bytes([165])*(4872*512)
        img.write_bytes(original)
        run("mkfs.svfs /dev/a"+(" --blocks 4000" if n==4000 else ""))
        raw=img.read_bytes()
        assert raw[:512]==original[:512] and raw[n*512:]==original[n*512:]
        assert struct.unpack_from("<HH",raw,512)==(80,n)
        stack=list(struct.unpack_from("<100H",raw,518))[:struct.unpack_from("<H",raw,516)[0]]
        seen=set()
        while stack:
            b=stack.pop()
            if not b:
                assert not stack
                break
            assert 83<=b<n and b not in seen
            seen.add(b)
            if not stack:
                count=struct.unpack_from("<H",raw,b*512)[0]
                assert count<=100
                stack=list(struct.unpack_from("<100H",raw,b*512+2))[:count]
        assert seen==set(range(83,n))
        assert raw[1056:82*512]==bytes(82*512-1056)
        out=run("mount -t svfs -o ro /dev/a /\nls -la /\nstat /\numount /")
        assert b"drwxr-xr-x" in out
        before=img.read_bytes()
        run("mkfs.svfs /dev/a --blocks 4873",False)
        run("mount -t svfs -o ro /dev/a /\nmkfs.svfs /dev/a",False)
        assert img.read_bytes()==before
        print("mkfs.svfs PASS:",n,"blocks,",len(seen),"free, root mounted, boundaries preserved")
