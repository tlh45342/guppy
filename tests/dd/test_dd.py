import pathlib
import subprocess
import tempfile

exe = pathlib.Path(__file__).resolve().parents[2] / "bin" / "guppy.exe"
with tempfile.TemporaryDirectory() as tmp:
    p = pathlib.Path(tmp)
    def run(lines, ok=True):
        (p/"test.script").write_text("\n".join(lines)+"\n")
        r = subprocess.run([str(exe),"test.script"],cwd=p,capture_output=True,text=True)
        assert (r.returncode == 0) == ok, (lines,r.stdout,r.stderr)
    original = bytes([0xA5])*2494464
    boot = bytes(range(123))
    (p/"rk.img").write_bytes(original)
    (p/"boot.bin").write_bytes(boot)
    attach = "use -i rk.img /dev/a"
    run([attach,"dd if=local:boot.bin of=/dev/a bs=512 count=1 conv=sync,notrunc"])
    expected = boot.ljust(512,b"\0")+original[512:]
    assert (p/"rk.img").read_bytes() == expected
    print("PASS RK05 bootstrap and untouched remainder")
    run([attach,"dd if=/dev/a of=local:read.bin bs=512 count=1"])
    assert (p/"read.bin").read_bytes() == expected[:512]
    print("PASS raw readback")
    run([attach,"dd if=local:boot.bin of=/dev/a bs=512 seek=4872 conv=sync"],False)
    assert (p/"rk.img").read_bytes() == expected
    print("PASS bounds rejection")
    run([attach,"dd if=/dev/a of=local:rk.img bs=512 count=1"],False)
    assert (p/"rk.img").read_bytes() == expected
    print("PASS backing alias rejection")
    run(["dd if=local:boot.bin of=local:boot.bin"],False)
    assert (p/"boot.bin").read_bytes() == boot
    print("PASS local alias rejection")
    run([attach,"dd if=/dev/zero of=/dev/a bs=512 count=1 seek=1"])
    assert (p/"rk.img").read_bytes() == expected[:512]+bytes(512)+expected[1024:]
    print("PASS zero and seek")
    run(["dd if=/dev/zero of=local:zero.bin"],False)
    assert not (p/"zero.bin").exists()
    print("PASS unbounded zero rejection")
    run(["dd if=local:boot.bin of=local:copy.bin bs=17 skip=1 count=2"])
    assert (p/"copy.bin").read_bytes() == boot[17:51]
    print("PASS local skip/count")
    (p/"fs.img").write_bytes(bytes(8*1024*1024))
    run(["use -i fs.img /dev/a","mkfs.ext2 /dev/a"])
    before = (p/"fs.img").read_bytes()
    run(["use -i fs.img /dev/a","mount -t ext2 /dev/a /","dd if=local:boot.bin of=/dev/a bs=512 conv=sync"],False)
    assert (p/"fs.img").read_bytes() == before
    print("PASS mounted device rejection")
    run(["dd if=local:boot.bin of=local:copy.bin bs=17 count=1 seek=1 conv=notrunc"])
    assert (p/"copy.bin").read_bytes() == boot[17:34]+boot[:17]
    print("PASS notrunc")
