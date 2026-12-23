# SPDX-License-Identifier: GPL-3.0-or-later
"""Link PadRec's new lifecycle routines against its 0.11.0 release."""
from pathlib import Path
import sys
from ppc_delta import Delta
from verify import verify
from hashlib import sha256
ROOT=Path(__file__).resolve().parent
# Names, original instruction offsets and expected original PPC words.
redirects=[
    ('pause_intent', 0x00e8,0x912ac160,False),
    ('reacquire',    0x07fc,0x3d201002,False),
    ('enter_title',  0x0a9c,0x7c2004ac,False),
    ('skip_title',   0x09fc,0x3d201002,False),
    ('stop_all',     0x022c,0x4bfffedd,True),
    ('stop_all',     0x0b90,0x4bfff578,False),
    ('toggle_api',   0x0d10,0x7d404828,False),
    ('toggle_vpad',  0x10b0,0x7d005028,False),
    ('worker_ready', 0x1274,0x4bffedf9,True),
]
def build(original,out):
    d=Delta(original)
    loc=d.append((ROOT/'resume.s').read_text(encoding='utf-8'))
    for name,off,word,link in redirects:
        d.branch(off,loc[name],word,link)
    # running() returns 1 only for the active state, not 0/2.
    d.word(0x00c0,0x552307fe,0x3069ffff)  # clrlwi r3,r9,31
    d.word(0x00c4,0x60000000,0x7c634910)  # nop
    d.replace('.wups.meta', b'version=0.11.0',b'version=0.12.0')
    d.replace('.wups.meta', b'Dec 23 2026 15:45:00',b'Dec 23 2026 18:00:00')
    for row in (b'0.11 active | record=Aroma audio=Aroma',
                b'0.11 active | record=Aroma audio=VPAD',
                b'0.11 active | record=VPAD audio=Aroma',
                b'0.11 active | record=VPAD audio=VPAD',
                b'PadRec 0.11 ready: R + ZL + Plus'):
        d.replace('.rodata',row,row.replace(b'0.11',b'0.12'))
    d.save(out)
    verify(out)
    print('SHA256',sha256(Path(out).read_bytes()).hexdigest())
    return loc
if __name__=='__main__':
    if len(sys.argv) not in (2,3):
        raise SystemExit('python build_delta.py original-0.11.0.wps [output.wps]')
    build(sys.argv[1],sys.argv[2] if len(sys.argv)==3 else ROOT/'PadRec.wps')
