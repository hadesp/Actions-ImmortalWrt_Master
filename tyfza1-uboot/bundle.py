#!/usr/bin/env python3
"""Assemble one BL33 and two metadata records after upstream verification."""
import hashlib, struct, json, shutil
from pathlib import Path
here=Path(__file__).resolve().parent
out=Path('../verified')
out.mkdir(exist_ok=True)
H=lambda b:hashlib.sha256(b).digest()
s=Path('output/tianyi-tyfza1-v1.0.4/bl33.bin').read_bytes()
assert 0 < len(s) <= 466854
raw=b'TYFBL331'+struct.pack('<II',len(s),2)+s
for version in ['1.0.4','1.0.5']:
    name='tianyi-tyfza1-v'+version
    directory=Path('output')/name
    path=directory/(name+'.boot.bin')
    data=path.read_bytes()
    cfg=json.loads((Path('tools/release/boards')/(name+'.json')).read_text())
    stock=(Path('tools/release/stocks')/name/'stock-mtd0.bin').read_bytes()
    assert len(data)==len(stock)==2097152 and H(stock).hex()==cfg['stock_sha256']
    assert data[:262144]==stock[:262144] and data[1835008:]==stock[1835008:]
    slot=data[262144:1048576]
    assert slot==data[1048576:1835008]
    bl2=(directory/'bl2.bin').read_bytes()
    bl31=(directory/'bl31.bin').read_bytes()
    end=struct.unpack_from('<Q',slot,392)[0]
    start=416+len(bl2)+len(bl31)+len(s)
    assert 0 < end-start <= 32768
    assert slot[416:start]==bl2+bl31+s and slot[end:]==b'\xff'*(786432-end)
    assert stock[262144+416:262144+416+len(bl2)+len(bl31)]==bl2+bl31
    raw+=H(bl2)+H(bl31)+H(slot)+struct.pack('<I',end-start)+slot[:416]+slot[start:end]
    shutil.copyfile(path,out/path.name)
    shutil.copyfile(directory/(name+'.manifest.json'),out/(name+'.manifest.json'))
assert len(raw)+256<=524288
(out/'TYFZA1.unsigned').write_bytes(raw)
(out/'README.md').write_bytes((here/'README.md').read_bytes())
key=(here/'update-public.hex').read_text().strip()
from cryptography.hazmat.primitives import serialization as ser
import base64
key=base64.b64encode(ser.load_der_public_key(bytes.fromhex(key)).public_bytes(ser.Encoding.DER,ser.PublicFormat.SubjectPublicKeyInfo)).decode()
html=(here/'offline.html').read_text().replace('@@PUBLIC@@',key)
(out/'TYFZA1-offline.html').write_text(html)
