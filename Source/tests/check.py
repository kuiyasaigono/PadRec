# SPDX-License-Identifier: GPL-3.0-or-later
"""Run from the source tree with python tests/check.py. Requires Pillow and Windows x64 Clang or Linux cc.
Add --ffprobe to verify stream metadata independently.
Windows also checks playback stream metadata via the native AVI APIs.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess,struct,io,os,re,ctypes as c,json
from PIL import Image
src=Path(__file__).resolve().parent.parent
import sys
sys.path.insert(0,str(src))
from recover import recover
SIZE=(854,480)
LITE=(512,288)
MAXJPEG=320*1024
SENTINEL=struct.pack('<hh',0x1234,-234)
PERIOD=b''.join(struct.pack('<hh',0x1234,i)+bytes(143*4) for i in range(7))
def le(buf,n): return int.from_bytes(buf[n:n+4],'little')
def avifile(path,frames,sound,dims=SIZE):
    if '--ffprobe' in sys.argv:
        data=json.loads(subprocess.check_output([
            'ffprobe','-v','error','-show_entries',
            'stream=codec_name,nb_frames,width,height,avg_frame_rate,sample_rate,channels',
            '-of','json',str(path)],timeout=30))['streams']
        assert len(data)==1+sound and data[0]['codec_name']=='mjpeg', (path,data)
        assert (data[0]['width'],data[0]['height'])==dims, (path,data)
        assert int(data[0]['nb_frames'])==frames and data[0]['avg_frame_rate']=='10/1', (path,data)
        if sound:
            a=data[1]
            assert (a['codec_name'],a['sample_rate'],a['channels'])==('pcm_s16le','48000',2), (path,a)
            assert int(a['nb_frames'])==frames*4800, (path,a)
    if os.name!='nt': return
    lib=c.WinDLL('avifil32.dll')
    lib.AVIFileInit()
    f=c.c_void_p()
    result=lib.AVIFileOpenW(c.byref(f),c.c_wchar_p(str(path)),0,None)
    assert result==0,hex(result)
    try:
        for tag,expected in [(b'vids',frames),(b'auds',frames*4800 if sound else 0)]:
            s=c.c_void_p()
            r=lib.AVIFileGetStream(f,c.byref(s),int.from_bytes(tag,'little'),0)
            if not expected:
                assert r!=0
                continue
            assert r==0,(hex(r),tag)
            try:
                assert lib.AVIStreamLength(s)==expected,(tag,lib.AVIStreamLength(s),expected)
                raw=c.create_string_buffer(MAXJPEG)
                for pos in [0,expected-1]:
                    n=c.c_int(); m=c.c_int()
                    r=lib.AVIStreamRead(s,pos,1,raw,len(raw),c.byref(n),c.byref(m))
                    assert r==0 and m.value==1,(r,tag,m.value)
                    if tag==b'vids':
                        im=Image.open(io.BytesIO(raw.raw[:n.value]))
                        im.load()
                        assert im.size==dims
            finally: lib.AVIStreamRelease(s)
    finally:
        lib.AVIFileRelease(f)
        lib.AVIFileExit()
def check(path,sound,missing=False,expected=None,first=None,skipped=0,dims=SIZE,tones=None):
    """Stream each AVI in bounded memory and verify every chunk against idx1.
    first is the global frame offset in the continuous sentinel sequence.
    """
    size=path.stat().st_size
    with path.open('rb') as f:
        b=f.read(324)
        assert b[:4]==b'RIFF' and le(b,4)==size-8 and b[8:12]==b'AVI '
        assert le(b,32)==100000 and le(b,56)==sound+1
        assert (le(b,64),le(b,68))==(le(b,176),le(b,180))==dims
        frames=le(b,48)
        assert (frames==expected if expected is not None else 10<=frames<=26),(path,frames,expected)
        assert le(b,140)==frames and b[212:216]==(b'LIST' if sound else b'JUNK')
        if sound: assert le(b,264)==frames*4800 and le(b,300)==48000
        end=320+le(b,316)
        assert end+8+frames*(32 if sound else 16)==size
        f.seek(end)
        idx=f.read()
        assert idx[:4]==b'idx1' and le(idx,4)==len(idx)-8
        entries=struct.iter_unpack('<4sIII',idx[8:])
        f.seek(324)
        packets=peak=0
        for n in range(frames):
            for tag in ([b'00dc',b'01wb'] if sound else [b'00dc']):
                offset=f.tell()-320
                name,length=struct.unpack('<4sI',f.read(8))
                assert name==tag and next(entries)==(tag,16,offset,length)
                assert 0<length<=MAXJPEG
                data=f.read(length)
                if length%2: assert f.read(1)==bytes(1)
                if tag==b'00dc':
                    peak=max(peak,length)
                    assert data.startswith(b'\xff\xd8') and data.endswith(b'\xff\xd9')
                    im=Image.open(io.BytesIO(data))
                    im.load()
                    assert im.size==dims
                    assert im.layer[0][1:3]==(2,1)
                    if tones:
                        mode=tones[n//5] if len(tones)>1 else tones[0]
                        for x,y,k,raw in [(20,30,0,222),(dims[0]-12,30,0,18),(20,30,1,32),(20,dims[1]-15,1,180)]:
                            v=raw/255
                            srgb=255*(1.055*v**(1/2.4)-0.055)
                            expected_value=[raw,srgb,(srgb+raw)/2][mode]
                            got=im.getpixel((x,y))[k]
                            assert abs(got-expected_value)<=5,(path,n,x,y,k,got,expected_value)
                    else:
                        assert im.getpixel((20,30))[0]>190 and im.getpixel((dims[0]-12,30))[0]<45
                    assert im.getpixel((200,dims[1]-15))[1]>140
                elif missing:
                    assert data==bytes(19200)
                elif first is not None:
                    pos=((first+n)*19200+skipped*576)%len(PERIOD)
                    assert data==(PERIOD*6)[pos:pos+19200],(path,n,'PCM discontinuity')
                else:
                    assert length==19200 and (n or data.startswith(SENTINEL))
                    packets+=data.count(SENTINEL)
        assert f.tell()==end and le(b,144)==peak
        if sound and not missing and first is None: assert packets>frames*30
    print(path.name,frames,'frames',frames*4800 if sound else 0,'PCM frames',size,'bytes',flush=True)
    avifile(path,frames,sound,dims)
def rollovers(root,exe):
    """Run each injected fault in a separate directory with a frozen clock."""
    prefix='PadRec-20261223-151500-'
    for case,counts in [
        ('stop',[15]),('delay',[15,15,3]),('silent',[15,15,3]),('collision',[15,15,3]),
        ('lite',[15,15,3]),('lite_silent',[15,15,3]),
        ('stall',[15,12]),('split_low',[15]),('invalid',[]),('fallback',[15,15,3]),
        ('low',[]),('margin',[]),('unknown',[]),('running_low',[10]),('running_unknown',[10]),
        ('open_fail',[15]),('short_write',[15]),('flush_fail',[15]),('rename_fail',[15])
    ]:
        dest=root/case
        dest.mkdir()
        reserved=[]
        if case=='collision':
            reserved=[dest/(prefix+s) for s in ('01.avi','02.tmp','03.log')]
            for p in reserved: p.write_bytes(b'previous recording')
        subprocess.run([str(exe),case],cwd=dest,timeout=20,check=True)
        assert all(p.read_bytes()==b'previous recording' for p in reserved)
        clips=sorted(p for p in dest.glob('*.avi') if p not in reserved)
        leftovers=[p for p in dest.glob('*.tmp') if p not in reserved]
        assert len(clips)==len(counts),(case,clips)
        for i,(clip,count) in enumerate(zip(clips,counts)):
            # At 2106 ms the stall ends with 701 DMA packets submitted since
            # capture began. The first 15 frames consumed exactly 500 of those.
            skipped=201 if case=='stall' and i==1 else 0
            check(clip,'silent' not in case,expected=count,first=sum(counts[:i]),skipped=skipped,dims=LITE if 'lite' in case else SIZE)
        lines=(dest/'STATUS.TXT').read_text()
        if len(counts)==3:
            assert lines.count('SPLIT |')==2 and lines.count('SAVED |')==1,lines
        if case in ('low','running_low','split_low','margin'): assert 'low SD space' in lines,lines
        if 'unknown' in case or case=='invalid': assert 'SD space unknown' in lines,lines
        if case=='delay': assert 'held frames' in lines and 'resumed after stall' not in lines,lines
        if case=='stall': assert 'resumed after stall' in lines,lines
        if case in ('short_write','flush_fail','rename_fail'):
            partial,=leftovers
            original=partial.read_bytes()
            repaired,n=recover(partial)
            assert partial.read_bytes()==original and n==(1 if case=='short_write' else 15)
            check(repaired,True,expected=n,first=15)
        else:
            assert not leftovers,(case,leftovers)
        if 'lite' in case:
            assert 'OUTPUT | Lite 512x288' in lines
            raw=clips[1].read_bytes()
            test=dest/'rescue.tmp'
            test.write_bytes(raw[:320+le(raw,316)])
            rescued,n=recover(test)
            assert n==15 and rescued.read_bytes()==raw
            continue
        if case=='stop': baseline=clips[0].read_bytes()
        if counts and counts[0]==15 and case!='silent':
            assert clips[0].read_bytes()==baseline,(case,'first part changed')
    print('Split during stop/SD faults, reserved names, PCM continuity, silent mode and recovery OK')

def run():
    if not __debug__: raise RuntimeError('Run with assertions enabled')
    with TemporaryDirectory() as d:
        root=Path(d)
        for p in [*src.glob('*.c'),*src.glob('*.h'),src/'tests/sim.c',src/'tests/threads.c',*(src/'tests').glob('*.h')]:
            text=p.read_text()
            text=re.sub(r'^#include <(?:coreinit|gx2|vpad)/.*','',text,flags=re.M)
            text=re.sub(r'^_Static_assert\(sizeof\(Patch\).*','',text,flags=re.M)
            text=re.sub(r'^#define SECTION\(s\) .*','#define SECTION(s)',text,flags=re.M)
            (root/p.name).write_text(text)
        cc=[os.environ.get('CLANG','clang' if os.name=='nt' else 'cc')]
        if os.name=='nt': cc+=['--target=x86_64-w64-windows-gnu']
        exe=root/('sim.exe' if os.name=='nt' else 'sim')
        def compile_sim(*defines):
            flags=['-D'+d for d in defines]
            if 'THREADED' in defines and sys.platform.startswith('linux'): flags+=['-pthread']
            subprocess.run(cc+['-std=gnu11','-O2','-fno-strict-aliasing',*flags,'sim.c','avi.c','jpeg.c','audio.c','-o',str(exe)],cwd=root,check=True)
        compile_sim()
        subprocess.run([str(exe)],cwd=root,check=True)
        files=sorted(root.glob('*.avi'))
        assert len(files)==5,files
        for i,p in enumerate(files): check(p,i!=1,i==3)
        failed,=root.glob('*.tmp')
        recovered,n=recover(failed)
        assert n>=1
        avifile(recovered,n,True)
        for p in files[:2]:
            b=p.read_bytes()
            tmp=p.with_suffix('.tmp')
            tmp.write_bytes(b[:320+le(b,316)])
            recovered,n=recover(tmp)
            assert recovered.read_bytes()==b
        print('Recovery OK (short write + both index-free variants)')
        print([p.read_text().strip() for p in sorted(root.glob('*.log'))])
        print('Host integration OK')
        def variant(flag):
            dest=root/flag
            dest.mkdir()
            if flag=='HOUR': compile_sim('LONGRUN','HOUR')
            else: compile_sim(flag)
            subprocess.run([str(exe)],cwd=dest,check=True,timeout=900 if flag=='HOUR' else 300 if flag=='LONGRUN' else 150)
            if flag!='CHAINCHECK': assert not list(dest.glob('*.tmp'))
            return sorted(dest.glob('*.avi'))
        unknown=[p for p in root.glob('*.log') if 'DRC pixel format' in p.read_text()]
        assert len(unknown)==1 and 'DRC fmt=0x3e7 854x480' in unknown[0].read_text()
        views=variant('VIEWCHECK')
        assert len(views)==13
        for j,p in enumerate(views): check(p,j%2==0,False)
        summary=(views[0].parent/'STATUS.TXT').read_text()
        for where in ('Wii U Menu','Mii Maker','Game'):
            assert 'START | '+where in summary
        for fmt in (8,10,11,12,25,26,27,31,0x11a,0x419,0x41a,0x816,0x820):
            assert f'DRC fmt={fmt:#x} ' in summary
        print('13 native formats through DRC capture, AVI playback and descriptor logs OK')
        tests=variant('TONETEST')
        assert len(tests)==5
        for i,levels in enumerate(([1,2,0,1],[1,2,0,1],[0],[0],[0,1,2,0])):
            check(tests[i],True,expected=20,dims=LITE if i==1 else SIZE,tones=levels)
        assert tests[2].read_bytes()==tests[3].read_bytes()
        print('Live gamma changes: all 100 decoded frames, 5 clips, no extra splits, HQ/Lite OK')
        boot,=variant('BOOTCHECK')
        check(boot,True,False)
        lines=(boot.parent/'STATUS.TXT').read_text(encoding='ascii').splitlines()
        for expected in ('record=Aroma audio=Aroma','notification accepted','notification failed',
                         'VPAD=not seen DRC=yes','START | notification accepted','SAVED | audio',
                         'move PadLink out','audio OFF','Lite 512x288','OUTPUT | HQ 854x480','Gamma sRGB'):
            assert any(expected in l for l in lines),(expected,lines)
        assert all(len(l)<=254 for l in lines)
        print('Startup, notification failure, conflict, combo input, log and native-route AVI verified')
        clips=variant('CHAINCHECK')
        assert len(clips)==5,clips
        for i,p in enumerate(clips):
            check(p,i<2,expected=10 if i==0 else 12,dims=SIZE if i<2 else LITE,tones=[1 if i==3 else 0])
        dest=root/'CHAINCHECK'
        log=(dest/'STATUS.TXT').read_text()
        assert log.count('SAVED |')==5 and log.count('resume timed out')==1,log
        for reason in ('low SD space','SD space unknown','move PadLink out','duplicate PadRec files',
                       'out of memory','DRC pixel format','finalize failed'):
            assert reason in log,(reason,log)
        partial,=dest.glob('*.tmp')
        raw=partial.read_bytes()
        recovered,n=recover(partial)
        assert n==12 and partial.read_bytes()==raw
        check(recovered,True,expected=12,tones=[0])
        print('Five transition clips, gamma defaults, sound and quality settings, failed close and recovery OK')
        compile_sim('ROLLOVER','PADREC_TEST_FRAMES=15')
        rollovers(root,exe)
        if os.name=='nt' or sys.platform.startswith('linux'):
            clips=variant('THREADED')
            assert len(clips)==6, clips
            events=(clips[0].parent/'STATUS.TXT').read_text()
            assert events.count('START | Wii U Menu')==4
            assert events.count('START | Game')==2
            assert events.count('SAVED |')==6
            for i,p in enumerate(clips):
                b=p.read_bytes()
                assert le(b,56)==(2 if i in (0,4,5) else 1)
                assert le(b,48)>1 and le(b,4)==len(b)-8
                avifile(p,le(b,48),i in (0,4,5))
            print('Six clips after threaded switches verified')
        if '--long' in sys.argv:
            clips=variant('LONGRUN')
            assert len(clips)==3,clips
            for i,count in enumerate((6000,6000,15)):
                check(clips[i],True,expected=count,first=i*6000,tones=[1])
            lines=(clips[0].parent/'STATUS.TXT').read_text()
            assert lines.count('START | Game')==1 and lines.count('SPLIT |')==2 and lines.count('SAVED |')==1
            print('1201.5 s continuous simulation, 12015 MJPEG decodes, 57672000 stereo samples, 24030 offsets OK')
        if '--hour' in sys.argv:
            clips=variant('HOUR')
            assert len(clips)==7,clips
            for i,count in enumerate([6000]*6+[20]):
                check(clips[i],True,expected=count,first=i*6000,tones=[1])
            lines=(clips[0].parent/'STATUS.TXT').read_text()
            assert 'low SD space' in lines and lines.count('START | Game')==1
            assert lines.count('SPLIT |')==6 and lines.count('SAVED |')==1
            print('3602 s to low SD stop, 36020 MJPEG decodes, 172896000 stereo samples, 72040 offsets OK')
    if '--ffprobe' in sys.argv: print('FFprobe stream metadata OK')
if __name__=='__main__': run()

