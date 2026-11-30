import pathlib, subprocess, hashlib, struct
root=pathlib.Path(__file__).resolve().parent
exe=root.parent.parent/'bin'/'guppy.exe'
original=(root/'independent.img').read_bytes()
sector=struct.unpack_from('<H',original,11)[0]; cluster=sector*original[13]
mft=struct.unpack_from('<Q',original,48)[0]*cluster
cases={'signature':(3,b'BADFS   '),'sector':(11,b'\x01\x00'),'mft_magic':(mft,b'BAD!'),'mft_fixup':(mft+sector-2,b'\x00\x00'),'mft_attr_offset':(mft+20,b'\xff\xff'),'mft_lcn':(48,b'\xff'*8)}
for name,(off,value) in cases.items():
    data=bytearray(original);data[off:off+len(value)]=value
    image=root/'corrupt-reader.img';image.write_bytes(data)
    script=root/'corrupt-reader.script';script.write_text('use -i corrupt-reader.img /dev/a\nmount -t ntfs -o ro /dev/a /mnt/a\n')
    p=subprocess.run([str(exe),'do',script.name],cwd=root,capture_output=True,text=True,timeout=30)
    assert p.returncode!=0 and 'stopping script at line: mount' in p.stdout+p.stderr,(name,p.stdout,p.stderr)
    assert image.read_bytes()==data,name
    print(name,'PASS',flush=True)
print('CORRUPTION PASS')
