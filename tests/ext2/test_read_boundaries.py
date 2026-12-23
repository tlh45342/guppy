from pathlib import Path
import hashlib,random,subprocess,tempfile
ROOT=Path(__file__).resolve().parents[2]
EXE=ROOT/'bin'/'guppy.exe'
sizes=[49151,49152,49153,4243455,4243456,4243457,16*1024**2,128*1024**2]
def sha(p):
    with p.open('rb') as f: return hashlib.file_digest(f,'sha256').hexdigest()
with tempfile.TemporaryDirectory(prefix='read-boundary-',dir=ROOT/'tests'/'ext2') as t:
    wd=Path(t)
    def run(cmds):
        (wd/'test.script').write_text('\n'.join(cmds)+'\n')
        r=subprocess.run([str(EXE),'test.script'],cwd=wd,capture_output=True,text=True)
        assert r.returncode==0,(r.stdout,r.stderr)
        return r.stdout
    run(['create test.img --size 256MiB','use -i test.img /dev/a','gpt init /dev/a','gpt add /dev/a --type linuxfs --name rootfs --start 1MiB --size 100%','partscan /dev/a','mkfs.ext2 /dev/a1'])
    rng=random.Random(20261221)
    for size in sizes:
        with (wd/'input.bin').open('wb') as f:
            for pos in range(0,size,65536): f.write(rng.randbytes(min(65536,size-pos)))
        expected=sha(wd/'input.bin')
        out=run(['use -i test.img /dev/a','partscan /dev/a','mount /dev/a1 /','lcp input.bin /payload','sha256 /payload','lget /payload output.bin','umount /'])
        assert expected in out,out
        assert (wd/'output.bin').stat().st_size==size
        assert sha(wd/'output.bin')==expected
        run(['use -i test.img /dev/a','partscan /dev/a','mount /dev/a1 /','rm /payload','umount /'])
        check=run(['use -i test.img /dev/a','partscan /dev/a','fsck.ext2 /dev/a1'])
        assert 'errors=0' in check,check
        print(f'PASS {size} bytes {expected}',flush=True)
