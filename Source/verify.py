# SPDX-License-Identifier: GPL-3.0-or-later
"""Structural verification, not a replacement for an Aroma hardware test."""
from pathlib import Path
import struct,zlib,sys
from inspectr import get
def verify(path):
    b,sh,ns,s,sy=get(path)
    assert b[:20]==b'\x7fELF\x01\x02\x01\xca\xfePL'+bytes(5)+b'\xfe\x01\0\x14'
    assert ns.count('.wups.meta')==1 and ns.count('.wups.hooks')==1 and ns.count('.wups.load')==1
    assert sh[-2][1]==0x80000003 and sh[-1][1]==0x80000004
    assert len(s[-2])==len(s)*4
    checked=0
    for i,section in enumerate(s):
        if i==len(s)-2: continue
        assert zlib.crc32(section)==struct.unpack_from('>I',s[-2],4*i)[0]
        if sh[i][1]==4:
            dest=sh[sh[i][7]]
            for pos,entry,addend in struct.iter_unpack('>IIi',section):
                assert entry>>8<len(sy)
                assert entry&255 in (0,1,4,5,6,10,11,252,253)
                assert dest[3]<=pos<dest[3]+len(s[sh[i][7]])
                # Check embedded PPC instructions against their symbol plus
                # addend. REL24 excludes the branch opcode, AA and LK bits.
                typ=entry&255
                if typ not in (1,4,6,10): continue
                value=(sy[entry>>8][1]+addend)&0xffffffff
                p=pos-dest[3]
                length=2 if typ in (4,6) else 4
                word=int.from_bytes(s[sh[i][7]][p:p+length],"big")
                if typ==4: value&=65535
                elif typ==6: value=((value+32768)>>16)&65535
                elif typ==10:
                    value=(value-pos)&0x03fffffc
                    word&=0x03fffffc
                assert word==value,(ns[i],hex(pos),typ)
                checked+=1
    meta=s[ns.index('.wups.meta')].split(b'\0')
    for name in (b'name=PadRec',b'wups=0.9.1',b'version=0.11.0'): assert name in meta
    def data(name): return s[ns.index(name)]
    def contains(section,a):
        base=sh[ns.index(section)][3]
        return base<=a<base+len(data(section))
    def string(a):
        assert contains('.rodata',a)
        return data('.rodata')[a-0x10000000:].split(b'\0')[0].decode('ascii')
    patches=[]
    for kind,p,v,name,lib,fn,addr,ptr,target in struct.iter_unpack('>9I',data('.wups.load')):
        assert (kind,p,v,target)==(1,0,0,16) and contains('.text',addr) and contains('.data',ptr)
        patches.append((string(name),lib))
        assert string(fn)
    assert sorted(patches)==[('AI2InitDMA',50),('AI2InitDMA',52),('GX2CopyColorBufferToScanBuffer',7),('VPADRead',63)]
    hooks=list(struct.iter_unpack('>II',data('.wups.hooks')))
    assert sorted(k for k,v in hooks)==list(range(15,22))+[24]
    assert all(contains('.text',v) for k,v in hooks)
    assert len(data('.rela.wups.load'))==len(patches)*4*12
    assert len(data('.rela.wups.hooks'))==len(hooks)*12
    assert all(not name or i!=0 for name,addr,size,typ,i in sy)
    assert all('nsysnet' not in t for t in ns)
    assert checked>500
    print('WUPS file and section CRCs OK.',len(b),'bytes,',len(patches),'patches,',len(hooks),'hooks,',checked,'relocation targets checked.')
if __name__=='__main__': verify(sys.argv[1] if len(sys.argv)>1 else 'PadRec.wps')

