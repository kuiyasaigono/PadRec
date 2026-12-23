# SPDX-License-Identifier: GPL-3.0-or-later
"""Recover whole PadRec 0.5 through 0.12 frames from a copied .tmp without modifying it."""
from pathlib import Path
import struct,sys

def recover(src):
    src=Path(src)
    if src.suffix.lower()!='.tmp':
        raise ValueError('Input must be a PadRec .tmp copy')
    dest=src.with_suffix('.recovered.avi')
    with src.open('rb') as f:
        h=bytearray(f.read(324))
        def u(i): return struct.unpack_from('<I',h,i)[0]
        if len(h)!=324 or h[:4]!=b'RIFF' or h[8:12]!=b'AVI ' or h[320:]!=b'movi' or h[112:116]!=b'MJPG' or (u(64),u(68),u(32)) not in ((432,240,100000),(512,288,100000),(854,480,100000)) or u(56) not in (1,2):
            raise ValueError('Invalid PadRec 0.5/0.6/0.7/0.8/0.9/0.10/0.11/0.12 file header')
        limit=(192 if u(64)==432 else 320)*1024
        sound=u(56)==2
        n=peak=total=0
        index=bytearray()
        while n<6000:
            chunk=f.read(8)
            if len(chunk)!=8 or chunk[:4]!=b'00dc': break
            length=int.from_bytes(chunk[4:],'little')
            if not (2<length<=limit): break
            jpeg=f.read(length)
            if len(jpeg)!=length or jpeg[:2]!=b'\xff\xd8' or jpeg[-2:]!=b'\xff\xd9': break
            if length%2 and f.read(1)!=b'\0': break
            v=8+length+(length&1)
            if sound and (f.read(8)!=struct.pack('<4sI',b'01wb',19200) or len(f.read(19200))!=19200): break
            index.extend(struct.pack('<4sIII',b'00dc',16,4+total,length))
            if sound: index.extend(struct.pack('<4sIII',b'01wb',16,4+total+v,19200))
            total+=v+(19208 if sound else 0)
            peak=max(peak,length); n+=1
        if not n: raise ValueError('No complete frames')
        fields={4:324+total+len(index),36:(peak+10+(19208 if sound else 0))*10,48:n,
                60:max(peak,19200 if sound else 0),140:n,144:peak,316:4+total}
        if sound: fields[264]=n*4800
        for off,num in fields.items(): struct.pack_into('<I',h,off,num)
        f.seek(324)
        with dest.open('xb') as out:
            out.write(h)
            remaining=total
            while remaining:
                buf=f.read(min(1024*1024,remaining))
                if not buf: raise IOError('Input changed')
                out.write(buf)
                remaining-=len(buf)
            out.write(struct.pack('<4sI',b'idx1',len(index)))
            out.write(index)
    return dest,n

if __name__=='__main__':
    if len(sys.argv)!=2: sys.exit('python recover.py PadRec-example.tmp')
    p,n=recover(sys.argv[1])
    print(p,'-',n,'complete frames')

