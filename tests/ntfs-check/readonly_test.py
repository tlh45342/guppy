import pathlib, subprocess, hashlib
root=pathlib.Path(__file__).resolve().parent
exe=root.parent.parent/'bin'/'guppy.exe'
image=root/'independent.img'
def digest(): return hashlib.sha256(image.read_bytes()).hexdigest()
before=digest()
for cmd in ['mkdir /mnt/a/newdir','rm /mnt/a/hello.txt','rmdir /mnt/a/$Extend','chmod 777 /mnt/a/hello.txt','chown 1:1 /mnt/a/hello.txt','mv /mnt/a/hello.txt /mnt/a/renamed.txt','echo test > /mnt/a/new.txt','echo test >> /mnt/a/hello.txt','cp /mnt/a/hello.txt /mnt/a/new.txt']:
    script=root/'readonly-case.script'
    script.write_text('use -i independent.img /dev/a\nmount -t ntfs -o ro /dev/a /mnt/a\n'+cmd+'\n')
    p=subprocess.run([str(exe),'do',script.name],cwd=root,capture_output=True,text=True)
    print(cmd, p.returncode, p.stdout.strip(), p.stderr.strip(),flush=True)
    assert digest()==before, 'image changed'
    assert p.returncode!=0 and 'stopping script at line: '+cmd in p.stdout+p.stderr, 'mutation not rejected at command'
print('READONLY PASS',before)
