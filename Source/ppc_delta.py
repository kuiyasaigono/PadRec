# SPDX-License-Identifier: GPL-3.0-or-later
"""Rebuild a PadRec WUPS extension from our exact 0.11.0 distribution.

This is a small, pinned alternative to a full devkitPPC/WUT build.  The
original binary is an input, never a destination.  Use libLLVM-19 with the
PowerPC backend.  Only .text and its RELA table can grow. The linked RPL
retains its existing imports, symbol table, data and BSS addresses.
"""
import ctypes as C
from hashlib import sha256
from pathlib import Path
import struct
import zlib

from inspectr import get

BASE_SHA256 = '7214c982c642b1dfdbbb7346d8ecdadd2b71ae3278766f75e9c9be3fe6dcf12b'
R = struct.Struct('>IIi')
U = struct.Struct('>I')
H = struct.Struct('>H')
SH = struct.Struct('>10I')
if not __debug__:
    raise RuntimeError("Run Python without -O to enable build checks")


def assemble(asm):
    """Assemble a PowerPC .text fragment to an in-memory ELF32 object."""
    llvm = C.CDLL('libLLVM-19.so')
    v, p, i, z = C.c_void_p, C.c_char_p, C.c_int, C.c_size_t

    def api(name, result, *args):
        fn = getattr(llvm, 'LLVM' + name)
        fn.argtypes = args
        fn.restype = result
        return fn

    for comp in ('TargetInfo', 'Target', 'TargetMC', 'AsmParser', 'AsmPrinter'):
        api('InitializePowerPC' + comp, None)()
    triple = b'powerpc-unknown-eabi'
    esc = asm.replace('\\',r'\5C').replace('"',r'\22').replace('\n',r'\0A')
    src = b'target triple = "' + triple + b'"\nmodule asm "' + esc.encode() + b'"\n'
    ctx = api('ContextCreate',v)()
    module, target, error, obj, tm = v(), v(), p(), v(), None

    def check(status):
        if status:
            raise ValueError(error.value.decode() if error.value else 'LLVM error')

    try:
        buf = api('CreateMemoryBufferWithMemoryRangeCopy',v,p,z,p)(src,len(src),b'PadRec')
        check(api('ParseIRInContext',i,v,v,v,v)(ctx,buf,C.byref(module),C.byref(error)))
        check(api('GetTargetFromTriple',i,p,v,v)(triple,C.byref(target),C.byref(error)))
        tm = api('CreateTargetMachine',v,v,p,p,p,i,i,i)(target,triple,b'750',b'',2,1,0)
        assert tm
        check(api('TargetMachineEmitToMemoryBuffer',i,v,v,i,v,v)(
            tm,module,1,C.byref(error),C.byref(obj)))
        return C.string_at(api('GetBufferStart',v,v)(obj),api('GetBufferSize',z,v)(obj))
    finally:
        if error: api('DisposeMessage',None,p)(error)
        if obj: api('DisposeMemoryBuffer',None,v)(obj)
        if tm: api('DisposeTargetMachine',None,v)(tm)
        if module: api('DisposeModule',None,v)(module)
        api('ContextDispose',None,v)(ctx)


def fragment(data):
    """Extract only the instructions, symbols and RELA records used here."""
    assert data[:7] == b'\x7fELF\x01\x02\x01' and data[16:20] == b'\x00\x01\x00\x14'
    offset = U.unpack_from(data,32)[0]
    width, count, strings = struct.unpack_from('>3H',data,46)
    assert width == SH.size
    headers = [SH.unpack_from(data,offset+width*j) for j in range(count)]
    def section(k):
        h = headers[k]
        return data[h[4]:h[4]+h[5]]
    def name(k, off):
        return section(k)[off:].split(b'\0')[0].decode()
    names = [name(strings,h[0]) for h in headers]
    t, s = names.index('.text'), names.index('.symtab')
    assert all(not (h[2]&2) or j == t or h[5]==0 for j,h in enumerate(headers))
    assert headers[t][8] <= 4 and len(section(t))%4==0 and len(section(t))
    symbols = [(name(headers[s][6],no),addr,flags,idx)
               for no,addr,_,flags,_,idx in struct.iter_unpack('>IIIBBH',section(s))]
    rels = []
    if '.rela.text' in names:
        idx = names.index('.rela.text')
        assert headers[idx][1] == 4 and headers[idx][6:8] == (s,t)
        rels = list(R.iter_unpack(section(idx)))
    return section(t), symbols, rels, t


class Delta:
    def __init__(self, path):
        self.path = Path(path)
        assert sha256(self.path.read_bytes()).hexdigest() == BASE_SHA256, 'Need original PadRec 0.11.0 WPS'
        self.base, self.sh, self.names, raw, self.syms = get(self.path)
        self.sec = list(map(bytearray,raw))
        self.t = self.names.index('.text')
        self.r = self.names.index('.rela.text')
        self.text = self.sec[self.t]
        self.origin = self.sh[self.t][3]
        self.old_size = len(self.text)
        self.old_rel_size = len(raw[self.r])
        self.rels = {a:(j,x) for a,j,x in R.iter_unpack(raw[self.r])}
        assert len(self.rels) * R.size == self.old_rel_size
        self.by_section = {idx:k for k,(_,v,_,f,idx) in enumerate(self.syms)
                           if f == 3 and 0 < idx < len(self.sh) and v == self.sh[idx][3]}
        self.labels = {}
        for k,(name,addr,_,f,idx) in enumerate(self.syms):
            if not name or idx not in self.by_section or f&15 == 4:
                continue
            # Preserve the actual import symbol for runtime resolution.
            if self.sh[idx][1] == 0x80000002:
                self.labels[name] = (k,0)
            else:
                assert name not in self.labels, name
                self.labels[name] = (self.by_section[idx], addr-self.sh[idx][3])
        for name in ('text','rodata','bss','data'):
            self.labels['__pr_'+name] = (self.by_section[self.names.index('.'+name)],0)
        # elf2rpl sets the temporary area to the sum of uncompressed RELA
        # sizes and fixed table overhead. This image's overhead is 0x300.
        self.temp = U.unpack_from(raw[-1],28)[0]
        assert self.temp == 0x300+sum(len(raw[j]) for j,h in enumerate(self.sh) if h[1]==4)
        assert self.sh[-2][1]==0x80000003 and self.sh[-1][1]==0x80000004

    def _resolve(self, pos, kind, sym, addend):
        addr = self.origin + pos
        target = self.syms[sym][1] + addend
        assert 0 <= target < 2**32 and addr not in self.rels
        assert 0 <= pos < len(self.text)
        if kind in (10,11):  # REL24 / REL14
            assert self.syms[sym][-1] == self.t and 0 <= addend < len(self.text)
            mask = 0x03fffffc if kind==10 else 0xfffc
            delta = target-addr
            assert -(mask+4)//2 <= delta < (mask+4)//2 and not delta&3
            word = U.unpack_from(self.text,pos)[0]
            assert (word>>26)==(18 if kind==10 else 16) and not word&2
            U.pack_into(self.text,pos,(word & ~mask)|(delta & mask))
        elif kind in (4,5,6):  # ADDR16_LO / HI / HA
            val = target if kind==4 else (target + (0x8000 if kind==6 else 0))>>16
            H.pack_into(self.text,pos,val & 0xffff)
        elif kind==1:  # ADDR32
            U.pack_into(self.text,pos,target)
        else:
            raise ValueError(f'unsupported PPC relocation {kind}')
        self.rels[addr] = (sym<<8 | kind,addend)

    def _stub(self, sym):
        # Calls to imported functions need a nearby import trampoline.
        for pos,(info,add) in sorted(self.rels.items()):
            if info != (sym<<8|6) or add or self.rels.get(pos+4)!=(sym<<8|4,0):
                continue
            off = pos-self.origin-2
            a,b,c,d = struct.unpack_from('>4I',self.text,off)
            if (a>>16,b>>16,c,d)==(0x3d80,0x398c,0x7d8903a6,0x4e800420):
                return self.by_section[self.t],off
        raise ValueError('no existing import stub for '+self.syms[sym][0])

    def append(self, asm):
        """Append exactly one fragment. Return global labels as .text offsets."""
        assert len(self.text)==self.old_size
        code, syms, rels, t = fragment(assemble(asm))
        self.text.extend(code)
        for pos,info,add in rels:
            name, val, _, idx = syms[info>>8]
            kind = info & 255
            if idx == t:
                dest, off = self.by_section[self.t], self.old_size+val
            else:
                assert idx == 0 and name in self.labels, ('unknown PadRec symbol',name)
                dest, off = self.labels[name]
                if kind in (10,11) and self.sh[self.syms[dest][-1]][1]==0x80000002:
                    assert off==0 and add==0
                    dest,off = self._stub(dest)
            self._resolve(self.old_size+pos,kind,dest,off+add)
        return {name:self.old_size+val for name,val,flags,idx in syms if idx==t and flags>>4}

    def word(self, off, new_word, expected_word):
        """Replace one original instruction, dropping any obsolete relocation."""
        assert off%4==0 and 0 <= off < self.old_size
        old = U.unpack_from(self.text,off)[0]
        assert old==expected_word, (hex(off),hex(old),hex(expected_word))
        for d in range(4):
            self.rels.pop(self.origin+off+d,None)
        U.pack_into(self.text,off,new_word)

    def branch(self, off, target_off, expected_word, link=False):
        self.word(off,0x48000000|int(bool(link)),expected_word)
        self._resolve(off,10,self.by_section[self.t],target_off)

    def replace(self, section, old_bytes, new_bytes):
        buf = self.sec[self.names.index(section)]
        assert old_bytes and len(old_bytes)==len(new_bytes) and buf.count(old_bytes)==1
        start = buf.index(old_bytes)
        buf[start:start+len(old_bytes)] = new_bytes

    def save(self, path):
        """Retain the original order and compression flags, refresh sizes and CRCs."""
        path = Path(path)
        assert path.resolve() != self.path.resolve()
        self.sec[self.r] = b''.join(R.pack(a,*r) for a,r in sorted(self.rels.items()))
        info = self.sec[-1]
        alignment = U.unpack_from(info,8)[0]
        assert alignment==32
        U.pack_into(info,4,(len(self.text)+alignment-1)&-alignment)
        U.pack_into(info,28,self.temp+len(self.sec[self.r])-self.old_rel_size)
        self.sec[-2] = b''.join(U.pack(0 if j==len(self.sec)-2 else zlib.crc32(buf))
                                for j,buf in enumerate(self.sec))
        shoff = U.unpack_from(self.base,32)[0]
        order = sorted((j for j,h in enumerate(self.sh) if h[4]),key=lambda j:self.sh[j][4])
        out = bytearray(self.base[:self.sh[order[0]][4]])
        assert len(out)>=shoff+len(self.sh)*SH.size
        for j in order:
            h = list(self.sh[j])
            buf = self.sec[j]
            if h[2]&0x08000000:
                buf = U.pack(len(buf))+zlib.compress(buf,6)
            h[4:6] = len(out),len(buf)
            SH.pack_into(out,shoff+j*SH.size,*h)
            out.extend(buf)
        path.write_bytes(out)
        _, _, names, data, syms = get(path)
        assert names==self.names and data==self.sec and syms==self.syms
