# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the modified PowerPC paths in the linked PadRec 0.12.0 delta.
Supports only the instructions on these paths. Other instructions fail.
Original SD/UI/GX2/clock routines are stubs. This does not emulate Aroma.
"""
from pathlib import Path
import sys,struct
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from inspectr import get
from verify import verify

MASK=0xffffffff
END=0xffffffff
BUS=248625000
def signed(i,n):
    return (i & ((1<<n)-1)) - ((i>>(n-1)&1)<<n)

def test(path,textbase,database):
    _,h,n,sec,sy=get(path)
    ti=n.index('.text')
    origin=h[ti][3]
    code=bytearray(sec[ti])
    def addr(v,k):
        return v-origin+textbase if k==ti else v-0x10000000+database
    symbols={name:addr(v,k) for name,v,_,_,k in sy if name}
    # Rebase split immediates. REL24 from text to text is invariant.
    for pos,info,addend in struct.iter_unpack('>IIi',sec[n.index('.rela.text')]):
        typ=info&255
        _,value,_,_,section=sy[info>>8]
        if typ in (4,6) and n[section] in ('.data','.bss','.rodata','.text'):
            target=addr(value+addend,section)
            imm=target if typ==4 else (target+0x8000)>>16
            struct.pack_into('>H',code,pos-origin,imm&65535)
    mem={symbols[s]:0 for s in ('created','mod','wanted','foreground','exit_flag','seen_drc','routes')}
    mem[0x7000]=BUS
    def put(**kw):
        for k,v in kw.items(): mem[symbols[k]]=v
    def check(**kw):
        for k,v in kw.items(): assert mem[symbols[k]]==v,(k,v,mem[symbols[k]])
    logs=[]
    visited=set()
    def execute(pc,stop=END,*,delay=None,collision=None):
        r=[0xcccccccc]*32
        r[1]=0x31001000
        r[31]=0x1234ffdc
        if pc==0xa88: r[10]=(symbols['report']+0x8000)&0xffff0000
        mem[r[1]+12]=r[31]
        lr=END
        eq=ca=False
        reserved=None
        retries=1
        sleeps=0
        for _ in range(75000):
            if pc==stop:
                assert r[1]==0x31001000 and r[31]==0x1234ffdc
                if stop in (0x1278,0x230): assert lr==stop
                return r[3],sleeps
            assert pc&3==0 and pc<len(code),hex(pc)
            visited.add(pc)
            if pc in (0x2c44,0x2c74,0x6078,0x3c4,0x47c0,0x6bcc):
                if pc==0x2c44: r[3]=0x7000
                elif pc==0x2c74:
                    assert r[3]==0 and r[4]==BUS>>7
                    sleeps+=1
                    if sleeps==delay: put(seen_drc=1)
                    if collision=='cancel': put(wanted=0)
                elif pc in (0x6078,0x3c4):
                    off=r[3]-textbase
                    assert 0<=off<len(code)
                    logs.append((pc,code[off:].split(b'\0',1)[0].decode('ascii')))
                for j in range(4,13): r[j]=0xdeadbeef
                pc=lr
                continue
            w=struct.unpack_from('>I',code,pc)[0]
            op,a,b,c,x=w>>26,w>>21&31,w>>16&31,w>>11&31,w>>1&1023
            d=signed(w,16)
            base=r[b] if b else 0
            ea=(base+d)&MASK
            nxt=pc+4
            if w in (0x60000000,0x7c0004ac,0x7c2004ac,0x4c00012c): pass
            elif w==0x7c0802a6: r[0]=lr
            elif w==0x7c0803a6: lr=r[0]
            elif w==0x4e800020: nxt=lr
            elif w==0x4ca20020:
                if not eq: nxt=lr
            elif op in (14,15): r[a]=(base+(d<<(16 if op==15 else 0)))&MASK
            elif op==32: r[a]=mem[ea]
            elif op in (36,37):
                mem[ea]=r[a]
                if op==37: r[b]=ea
            elif op==11: eq=(r[b]==(d&MASK))
            elif op==31 and x==0: eq=(r[b]==r[c])
            elif op==16:
                assert a in (4,5,12,13) and b==2 and not w&3
                if eq==(a>=12): nxt=pc+d
            elif op==18:
                assert not w&2
                if w&1: lr=nxt
                nxt=pc+signed(w&~3,26)
            elif op==21:
                lo,hi=w>>6&31,w>>1&31
                assert lo<=hi and not w&1
                mask=(MASK>>lo)&(MASK<<(31-hi))
                r[b]=((r[a]<<c)|(r[a]>>(32-c)))&mask
            elif op==31 and x==26: r[b]=32-r[a].bit_length()
            elif op==12:
                s=r[b]+(d&MASK)
                r[a]=s&MASK
                ca=s>>32
            elif op==31 and x==136: r[a]=(r[c]-r[b]-1+ca)&MASK
            elif op==31 and x==20:
                reserved=(base+r[c])&MASK
                assert reserved==symbols['wanted']
                r[a]=mem[reserved]
            elif op==31 and x==150:
                assert reserved==((base+r[c])&MASK) and w&1
                eq=retries==0
                if eq:
                    mem[reserved]=r[a]
                    if collision=='late_stop': put(wanted=0)
                else:
                    retries-=1
                    if collision=='loss': put(foreground=0)
                    if collision=='stop': put(wanted=0)
                reserved=None
            else: raise AssertionError((hex(pc),hex(w)))
            pc=nxt
        raise AssertionError('runaway loop')

    for state in (0,1,2):
        for fg in (0,1):
            for exiting in (0,1):
                put(wanted=state,exit_flag=exiting,foreground=fg)
                assert execute(0x6c)[0]==int(state==1 and fg and not exiting)
        for pc,end in ((0xd04,END),(0x10a4,0xeb4)):
            put(wanted=state)
            execute(pc,end)
            check(wanted=int(state==0))
        put(wanted=state,foreground=1,capture_audio=1,held=0,seen_drc=1,exit_flag=0)
        execute(0xcc)
        execute(0xcc)
        check(wanted=2 if state else 0,foreground=0,capture_audio=0,held=1)
        execute(0x7e0)
        check(seen_drc=0,foreground=1)
        put(seen_drc=1)
        execute(0x7e0)
        check(seen_drc=1)
        execute(0x108)
        execute(0x7e0)
        check(foreground=0,exit_flag=1,wanted=2 if state else 0)
        for route in (0,1,2):
            put(wanted=state,sound=0,lite=1,held=0,seen_drc=1,seen_pad=1,report=5,routes=route)
            execute(0xa88,0xaf4)
            keep=int(state==2 and route!=2)
            check(wanted=2*keep,held=keep,foreground=1,exit_flag=0,sound=1-keep,
                  lite=keep,seen_drc=0,seen_pad=0,report=0)
    put(wanted=2,title_kind=1)
    execute(0x9fc,0xa0c)
    check(wanted=0,title_kind=0)
    for pc,end in ((0x22c,0x230),(0xb90,END)):
        put(wanted=1,exit_flag=0,foreground=1)
        execute(pc,end)
        check(wanted=0,exit_flag=1,foreground=0)
    def gate(want=2,fg=1,ex=0,seen=0,**options):
        put(wanted=want,foreground=fg,exit_flag=ex,seen_drc=seen)
        logs.clear()
        return execute(0x1274,0x1278,**options)
    for state in (0,1):
        assert gate(state)==(state,0)
    assert gate(fg=0)==(0,0) and not logs
    assert gate(ex=1)==(0,0) and not logs
    for delay in (0,1,220,960):
        assert gate(seen=int(delay==0),delay=delay)==(1,delay)
        check(wanted=1)
        assert logs==[(0x6078,'RESUME | GamePad detected')]
    assert gate()==(0,960)
    assert logs==[(i,'PadRec: resume timed out') for i in (0x3c4,0x6078)]
    check(wanted=0)
    assert gate(collision='cancel')==(0,1) and not logs
    check(wanted=0)
    for race,want in (('stop',0),('late_stop',0),('loss',2)):
        assert gate(seen=1,collision=race)==(0,0) and not logs
        check(wanted=want)
    # Every new executable instruction in the fragment, plus all redirect sites.
    body=set(range(0x8fac,code.index(b'RESUME | GamePad detected'),4))
    edits={0xc0,0xc4,0xe8,0x7fc,0xa9c,0x9fc,0x22c,0xb90,0xd10,0x10b0,0x1274}
    assert body|edits<=visited,[hex(p) for p in sorted((body|edits)-visited)]
    print('PowerPC delta: %d new instructions, %d edits, text=%#x data=%#x OK' %
          (len(body),len(edits),textbase,database))

if __name__=='__main__':
    if not __debug__: raise RuntimeError('Run without -O')
    f=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parents[1]/'PadRec.wps'
    verify(f)
    for pair in [(0x2000000,0x10000000),(0x03207000,0x11818340),
                 (0x0b05c000,0x12004400),(0x0e30f200,0x1301f000)]:
        test(f,*pair)
