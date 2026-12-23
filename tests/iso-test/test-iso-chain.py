import pathlib, tempfile, subprocess, struct, hashlib
tmp=tempfile.TemporaryDirectory(prefix='guppy-iso-chain-')
p=pathlib.Path(tmp.name)
src=p/'src';src.mkdir()
(src/'A.BIN').write_bytes(b'A'*2048+b'B'*2048)
(src/'Z.BIN').write_bytes(b'Z'*2048)
import sys, shutil, os
exe=pathlib.Path(shutil.which(sys.argv[1]) or sys.argv[1]).resolve() if len(sys.argv)>1 else pathlib.Path(__file__).resolve().parents[2]/'bin'/('guppy.exe' if os.name=='nt' else 'guppy')
exe=str(exe)
subprocess.run([exe,'mkiso','-o','local:'+str(p/'base.iso'),'local:'+str(src)],check=True)
b=bytearray((p/'base.iso').read_bytes())
root=struct.unpack_from('<I',b,16*2048+158)[0]*2048
pos=root
while b[pos]:
 n=b[pos]
 if b[pos+33:pos+33+b[pos+32]]==b'A.BIN;1':break
 pos+=n
else:raise AssertionError('missing A')
r=bytearray(b[pos:pos+n]);l=struct.unpack_from('<I',r,2)[0]
def both(r,o,v):struct.pack_into('<I',r,o,v);struct.pack_into('>I',r,o+4,v)
both(r,10,2048);r[25]|=128
last=bytearray(r);last[25]&=127;both(last,2,l+2)
# Use Z's data as the second, noncontiguous extent.
assert b[(l+2)*2048:(l+3)*2048]==b'Z'*2048
tail=bytes(b[pos+n:root+2048]).rstrip(b'\0')
# Preserve full remaining directory records, including trailing padding byte.
end=pos+n
while b[end]:end+=b[end]
tail=bytes(b[pos+n:end])
records=r+last+tail
b[pos:root+2048]=records+bytes(root+2048-pos-len(records))
(p/'chain.iso').write_bytes(b)
def run(image,commands):
 script=p/'run.script';script.write_text('use -i '+image+' /dev/a\nmount /dev/a /\n'+commands+'\numount /\n')
 return subprocess.run([exe,str(script)],cwd=p,capture_output=True,text=True)
res=run('chain.iso','ls -la /\nstat /A.BIN\nlget /A.BIN out.bin\n')
print(res.stdout,res.stderr,flush=True)
assert res.returncode==0 and (p/'out.bin').read_bytes()==b'A'*2048+b'Z'*2048
assert 'Size: 4096' in res.stdout
print('PASS noncontiguous extent payload',flush=True)
b[pos+n+33]=ord('Q');(p/'bad.iso').write_bytes(b)
res=run('bad.iso','stat /A.BIN\nlget /A.BIN bad.bin\n')
print(res.stdout,res.stderr,flush=True)
assert res.returncode!=0 and not (p/'bad.bin').exists()
res=run('bad.iso','lget /A.BIN bad.bin\n')
assert res.returncode!=0 and not (p/'bad.bin').exists()
print('PASS mismatched extent identifier rejected',p,flush=True)
