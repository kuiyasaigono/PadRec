/* SPDX-License-Identifier: GPL-3.0-or-later
 * Synchronous host harness. It exercises the actual state machine,
 * real AVI/JPEG/PCM code and SD naming against a simulated WUT.
 * The harness checks framing with isolated integer sentinels only. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>
#include "pixels.h"
#if defined(THREADED) && defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define SIZE CAPTURE_SIZE
#endif
typedef long long OSTime;
typedef struct { int tm_year,tm_mon,tm_mday,tm_hour,tm_min,tm_sec; } OSCalendarTime;
typedef int OSThread;
typedef void *OSDynLoad_Module;
typedef int VPADChan,VPADReadError,FSMode,FSError,FSAClientHandle,FSADirectoryHandle;
typedef struct { unsigned flags,size; } FSAStat;
typedef struct { FSAStat info; char name[256]; } FSADirectoryEntry;
typedef FILE *FSAFileHandle;
typedef struct { unsigned hold; } VPADStatus;
typedef struct { unsigned width,height,depth,pitch,dim,mipLevels,format,aa,use,tileMode,imageSize,alignment; void *image; unsigned mipmapSize; void *mipmaps; } GX2Surface;
typedef struct { GX2Surface surface; unsigned viewMip,viewFirstSlice,viewNumSlices; } GX2ColorBuffer;
typedef unsigned GX2ScanTarget;
enum { VPAD_BUTTON_DOWN=256,VPAD_BUTTON_UP=512,VPAD_BUTTON_L=32,VPAD_BUTTON_ZR=64,VPAD_BUTTON_PLUS=8,VPAD_BUTTON_MINUS=4,
       VPAD_BUTTON_R=16,VPAD_BUTTON_ZL=128,VPAD_READ_SUCCESS=0,
       FS_ERROR_END_OF_DIR=-0x30004,FS_ERROR_UNSUPPORTED_COMMAND=-0x30020,FS_ERROR_UNAVAILABLE_COMMAND=-0x3001f,
       FSA_MOUNT_FLAG_LOCAL_MOUNT=0,FS_STAT_DIRECTORY=0x80000000u,
       FS_ERROR_OK=0,FS_ERROR_NOT_FOUND=-1,FS_ERROR_ALREADY_EXISTS=-2,FS_OPEN_FLAG_NONE=0,
       GX2_SCAN_TARGET_DRC0=4,GX2_SURFACE_DIM_TEXTURE_2D=1,GX2_SURFACE_DIM_TEXTURE_2D_MSAA=6,GX2_SURFACE_DIM_TEXTURE_2D_ARRAY=5,GX2_SURFACE_DIM_TEXTURE_2D_MSAA_ARRAY=7,
       GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8=26,GX2_SURFACE_FORMAT_SRGB_R8_G8_B8_A8=1050,
       GX2_AA_MODE1X=0,GX2_AA_MODE8X=3,GX2_SURFACE_USE_TEXTURE=1,GX2_SURFACE_USE_COLOR_BUFFER=2,
       GX2_TILE_MODE_LINEAR_ALIGNED=1,GX2_TILE_MODE_DEFAULT=0, GX2_INVALIDATE_MODE_COLOR_BUFFER=16,
       OS_THREAD_ATTRIB_AFFINITY_ANY=7, OS_DYNLOAD_OK=0, OS_DYNLOAD_EXPORT_FUNC=0, OSTimerClockSpeed=1000 };
static int problem_mode, tick, nextkey, until, nextpic, nextaudio, scans, dmas, outstanding, pixels;
static int fake_mount_count,mounted,fail_create,joins;
static int simulated_exit;
static uint64_t title_id=0x0005000012345678ULL;
static unsigned char frame[896*480*4];
static void *allocate(uint32_t size,int32_t align) { if(problem_mode==14 && size>1000000) return NULL; __atomic_add_fetch(&outstanding,1,__ATOMIC_RELAXED); return calloc(1,size); }
static void deallocate(void *p) { assert(__atomic_sub_fetch(&outstanding,1,__ATOMIC_RELAXED)>=0); free(p); }
void *(*MEMAllocFromMappedMemoryEx)(uint32_t,int32_t)=allocate;
void *(*MEMAllocFromMappedMemoryForGX2Ex)(uint32_t,int32_t)=allocate;
void (*MEMFreeToMappedMemory)(void*)=deallocate;
#ifndef THREADED
static void OSSleepTicks(unsigned ms);
#define OSGetSystemTime() ((OSTime)tick)
#define OSCreateThread(...) (!fail_create)
#define OSResumeThread(...)
#define OSJoinThread(...) (joins++)
#else
#include "threads.h"
#endif
#define OSGetTime() ((OSTime)tick)
#define OSIsAddressValid(address) 1
#define OSGetTitleID() title_id
#define OSMillisecondsToTicks(n) (n)
#define OSReport printf
#define OSSetThreadName(...)
#define OSSetThreadPriority(...)
#define OSDynLoad_Acquire(...) 1
#define OSDynLoad_FindExport(...) 1
#define OSDynLoad_Release(...)
#define DCFlushRange(...)
#define DCInvalidateRange(...)
#define GX2Invalidate(...)
#define GX2Flush()
#define GX2DrawDone() (problem_mode!=16)
#define GX2GetDisplayListWriteStatus() (problem_mode==2)
static void GX2CalcSurfaceSizeAndAlignment(GX2Surface *s) {
    s->pitch=(s->width+63u)&~63u; s->imageSize=s->pitch*s->height*pixel_bytes(s->format); s->alignment=64;
}
static void GX2CopySurface(const GX2Surface *s,int a,int b,GX2Surface *d,int c,int e) {
    assert(a>=0 && a<14 && d->width==s->width>>a && d->height==s->height>>a);
    assert(d->format==s->format && d->pitch>=d->width && c==0 && e==0);
    size_t count=d->imageSize;
    const unsigned char *p=a?s->mipmaps:s->image;
    assert(p && b>=0 && (size_t)(b+1)*count<=(a?s->mipmapSize:s->imageSize));
    pixels++;
    memcpy(d->image,p+b*count,count);
}
#define GX2ResolveAAColorBuffer(cb,d,x,y) GX2CopySurface(&(cb)->surface,(cb)->viewMip,(cb)->viewFirstSlice,d,0,0)
#define FSAInit() 0
#define FSAAddClient(c) (problem_mode==11?0:1)
#define FSADelClient(c) 0
#define FSAMakeDir(...) 0
static const char *namepart(const char *s) {
    const char *r=strrchr(s,'/'); assert(r); return r+1;
}
static int FSAMount(int c,const char *from,const char *to,int flags,void *arg,int len) {
    assert(c==1 && !strcmp(from,"/dev/sdcard01") && !strcmp(to,"/vol/external01") && !flags);
    fake_mount_count++;
    if(problem_mode==10) return -9;
    mounted=1; return problem_mode==12?FS_ERROR_ALREADY_EXISTS:FS_ERROR_OK;
}
static int FSAOpenDir(int c,const char *p,FSADirectoryHandle *h) {
    assert(!strcmp(p,"/vol/external01/wiiu/environments/aroma/plugins"));
    *h=0; return problem_mode==13?-1:0;
}
static int dir_i;
static int FSAReadDir(int c,FSADirectoryHandle h,FSADirectoryEntry *item) {
    static const char *list[]={"PadLink.wps.off","PadRec.wps","screenshot.wps","PadLink_PC03.zip","PadRec.OLD","PadRec.wps.backup","PADLINK.WPS"};
    item->info.flags=0;
    if(dir_i<7) {
        if(dir_i==6) item->info.flags=FS_STAT_DIRECTORY;
        strcpy(item->name,list[dir_i++]); return 0;
    }
    if(dir_i++==7) {
        if(problem_mode==7) { strcpy(item->name,"pAdLiNk (3).WpS"); return 0; }
        if(problem_mode==8) { strcpy(item->name,"PadRec_old.wps"); return 0; }
        if(problem_mode==9) return -13;
    }
    return FS_ERROR_END_OF_DIR;
}
static int FSACloseDir(int c,FSADirectoryHandle h) { dir_i=0; return 0; }
static int FSAGetStat(int c,const char *p,FSAStat *st) {
    if(!strcmp(p,"/vol/external01/wiiu")) { st->flags=FS_STAT_DIRECTORY; return mounted?0:-1; }
    FILE *f=fopen(namepart(p),"rb");
    if(!f) return -1;
    st->flags=0; fseek(f,0,SEEK_END); st->size=(unsigned)ftell(f);
    fclose(f); return 0;
}
static void OSTicksToCalendarTime(OSTime t,OSCalendarTime *d) { *d=(OSCalendarTime){2026,11,23,15,15,0}; }
#define FSASetPosFile(c,f,p) fseek(f,p,SEEK_SET)
#define FSACloseFile(c,f) fclose(f)
#ifdef ROLLOVER
#include "rollover.h"
#else
static int FSAOpenFileEx(int c,const char *s,const char *mode,int a,int b,int d,FILE **out) {
    *out=fopen(namepart(s),!strcmp(mode,"a")?"ab":"wb");return *out?0:-1;
}
#if defined(HOUR)
#define FSAGetFreeSpaceSize(c,p,v) (*(v)=tick>=3601900?65000000u:2000000000u,0)
#else
#define FSAGetFreeSpaceSize(c,p,v) (*(v)=problem_mode==4?1000u:1000000000u,0)
#endif
#define FSAFlushFile(c,f) fflush(f)
#ifdef CHAINCHECK
static int lose_at, instant_return, reject_final_rename;
#undef FSAGetFreeSpaceSize
#define FSAGetFreeSpaceSize(c,p,v) (*(v)=problem_mode==4?1000u:1000000000u,problem_mode==18?FS_ERROR_UNSUPPORTED_COMMAND:0)
#define FSARename(c,f,t) (reject_final_rename?-1:rename(namepart(f),namepart(t)))
#else
#define FSARename(c,f,t) rename(namepart(f),namepart(t))
#endif
static int FSAWriteFile(int c,void *p,int size,int n,FILE *f,unsigned flags) {
    if(problem_mode==5 && n>1000 && tick>10200) return -1;
    return (int)fwrite(p,size,n,f);
}
#endif
#define memset embedded_memset
#define memcpy embedded_memcpy
#include "video.c"
#include "sd.c"
#include "main.c"
#undef memset
#undef memcpy
static int32_t fake_input(int channel,VPADStatus *s,uint32_t count,int *err) { return 1; }
static void fake_scan(const GX2ColorBuffer *cb,unsigned t) { scans++; }
static void fake_dma(short *p,unsigned n) { dmas++; }
static void press(unsigned k) {
    VPADStatus data={VPAD_BUTTON_R|VPAD_BUTTON_ZL|k};
    unsigned h=data.hold;
    for(int i=0;i<5;i++) { assert(input(0,&data,1,0)==1); assert(data.hold==h); }
    data.hold=0; input(0,&data,1,0);
}
#ifdef THREADED
#include "threads.c"
#else
#ifdef VIEWCHECK
static GX2ColorBuffer fixture;
#endif
static void OSSleepTicks(unsigned ms) {
#ifdef TONETEST
    if(problem_mode==17) {
        for(int boundary=480;boundary<=1480;boundary+=500)
            if(tick<boundary && tick+(int)ms>=boundary) press(VPAD_BUTTON_DOWN);
    }
#endif
    tick+=ms;
    assert(tick<3620000);
#ifdef CHAINCHECK
    if(lose_at>0 && tick>=lose_at) {
        lose_at=0;
        assert(opened && LOAD(accepting));
        lost(); lost();
        assert(!LOAD(capture_audio) && !LOAD(accepting) && !running());
        if(instant_return) {
            gained(); gained();
            VPADStatus idle={0}; input(0,&idle,1,0);
            assert(!video_seen() && !running() && opened);
            nextpic=tick+130;
        }
    }
#endif
    if(simulated_exit && tick>=simulated_exit) { STORE(exit_flag,1u); return; }
    if(tick>=nextkey && nextkey>0) { nextkey=-1; press(VPAD_BUTTON_MINUS); }
    if(tick>=until && until>0) {
        until=-1; press(VPAD_BUTTON_PLUS);
#ifdef BOOTCHECK
        if(LOAD(routes[0])==REGISTERED) from_aroma(PAD_ONE,bindings[0],&bindings[0]);
#endif
    }
    if(tick>=nextpic) {
        nextpic=tick+(problem_mode==15?34:14);
        GX2ColorBuffer cb={0};
        cb.surface=(GX2Surface){854,480,1,896,1,1,26,0,3,1,sizeof frame,64,frame};
        if(problem_mode==3) cb.surface.format=999;
        if(problem_mode==1) cb.surface.aa=1;
        if(LOAD(state)==WAIT) {
            for(int y=0;y<480;y++) for(int x=0;x<896;x++) {
                unsigned char *p=frame+4*(y*896+x);
                p[0]=x<427?222:18; p[1]=y<240?32:180; p[2]=tick/10; p[3]=255;
                if(x>=854) memset(p,255,4);
            }
        }
#ifdef VIEWCHECK
        cb=fixture;
#endif
        rec_scan(&cb,1); rec_scan(&cb,4);
    }
    while(nextaudio<=tick) {
        short pcm[288]={0};
        pcm[0]=0x1234; pcm[1]=-234;
#if defined(LONGRUN) || defined(ROLLOVER)
        /* A nonconstant sentinel detects a dropped/repeated packet at file
           boundaries, even when the split falls on a 144-sample multiple. */
        static unsigned sequence;
        if(LOAD(capture_audio)) pcm[1]=(short)(sequence++%7);
#endif
        if(problem_mode!=6) dma1(pcm,576);
        nextaudio+=3;
    }
}
static void simulate(int mode,int begin,int stop,int toggle) {
    problem_mode=mode; nextpic=nextaudio=tick=begin; until=stop; nextkey=toggle;
    if(!LOAD(wanted)) press(VPAD_BUTTON_PLUS);
    assert(LOAD(wanted));
    record();
    assert(!opened && client<0 && !outstanding);
}
static void keytest(void) {
    VPADStatus s;
    for(unsigned bits=0;bits<0x80000u;bits++) {
        STORE(wanted,0u); STORE(sound,1u); STORE(lite,0u); STORE(tone_level,0u); STORE(held,0u);
        s.hold=bits;
        for(int i=0;i<2;i++) { assert(input(0,&s,1,0)==1 && s.hold==bits); }
        assert(LOAD(wanted)==(bits==(128u|16u|8u)));
        assert(!LOAD(sound)==(bits==(128u|16u|4u)));
        assert(LOAD(lite)==(bits==(128u|16u|512u)));
        assert(LOAD(tone_level)==(bits==(128u|16u|256u)));
    }
    STORE(wanted,0u); STORE(sound,1u); STORE(lite,0u); STORE(tone_level,0u); STORE(held,0u);
    s.hold=0xf8u; input(0,&s,1,0);
    s.hold=0x98u; input(0,&s,1,0);
    assert(!LOAD(wanted));
    s.hold=0; input(0,&s,1,0);
    s.hold=0x98u; int err=-1; input(0,&s,1,&err); input(1,&s,1,0);
    assert(!LOAD(wanted));
    STORE(report,0u);
    puts("524288 physical key masks, repeats, rejected edges and bad input OK");
}
#if defined(VIEWCHECK)
#include "views.h"
#elif defined(BOOTCHECK)
#include "bootcheck.h"
#elif defined(TONETEST)
#include "tonetest.h"
#elif defined(CHAINCHECK)
#include "chaincheck.h"
#elif defined(ROLLOVER)
static void stop_at_split(void) { press(VPAD_BUTTON_PLUS); }
int main(int argc,char **argv) {
    assert(argc==2 && MAXFRAMES==15);
    scenario=argv[1];
    original_rec_scan=fake_scan; original_input=fake_input;
    original_dma1=fake_dma; original_dma2=fake_dma;
    start();
    if(test_is("silent") || test_is("lite_silent")) press(VPAD_BUTTON_MINUS);
    if(test_is("lite") || test_is("lite_silent")) {
        press(VPAD_BUTTON_UP); assert(LOAD(lite));
        press(VPAD_BUTTON_PLUS); press(VPAD_BUTTON_UP); assert(LOAD(wanted) && LOAD(lite));
    }
    simulate(0,0,3315,-1);
    assert(!LOAD(wanted) && !LOAD(capture_audio) && !LOAD(accepting));
    assert(!outstanding && fake_mount_count==1);
    quit();
    return 0;
}
#else
int main(void) {
#ifdef LONGRUN
    title_id=0x0005000010162b00ULL;
    original_rec_scan=fake_scan; original_input=fake_input;
    original_dma1=fake_dma; original_dma2=fake_dma;
    start();
#ifdef HOUR
    simulate(15,0,-1,-1);
    assert(!LOAD(wanted) && tick>=3602000 && tick<3602100 && !outstanding);
    assert(pixels>=36020 && pixels<=36021 && fake_mount_count==1);
    printf("Six full parts and 2s tail, %d GPU copies, %d DMA submissions, %d simulated ms.\n",pixels,dmas,tick);
#else
    simulate(15,0,1201515,-1);
    assert(!LOAD(wanted) && tick>=1201515 && tick<1201525 && !outstanding);
    assert(pixels>=12015 && pixels<=12016 && fake_mount_count==1);
    printf("Two full parts and 1.5s tail, %d GPU copies, %d DMA submissions, %d simulated ms.\n",pixels,dmas,tick);
#endif
    quit();
    return 0;
#endif
    for(unsigned a=0;a<2;a++) {
        unsigned char *chunk=calloc(1,CHUNK_CAP+1), *idx=calloc(1,MAXINDEX+1);
        Avi container;
        avi_begin(&container,idx,a);
        for(int k=0;k<MAXFRAMES;k++) {
            assert(avi_pair(&container,chunk,MAXJPEG-(k&1),1)==MAXJPEG+8+(a?8+PCM:0));
        }
        assert(!avi_pair(&container,chunk,100,0));
        assert((uint64_t)container.media+HEAD+MAXINDEX<0x80000000ull && !chunk[CHUNK_CAP] && !idx[MAXINDEX]);
        avi_header(&container,chunk);
        free(idx); free(chunk);
    }
    short left[288]={123,456},right[288]={-10,-20}; unsigned char dst[144*4];
    audio_begin(); audio_push(left,576,1); audio_push(right,576,2);
    assert(audio_take(dst,144)==144 && dst[0]==123 && dst[2]==200 && dst[3]==1);
    assert(audio_take(dst,144)==0);
    for(unsigned i=0;i<sizeof dst;i++) assert(!dst[i]);
    audio_begin(); audio_push(right,576,2);
    assert(audio_take(dst,144)==144 && dst[0]==246 && dst[2]==236);
    audio_end();
    puts("6000-frame boundaries and stereo input selection OK");
    original_rec_scan=fake_scan; original_input=fake_input;
    original_dma1=fake_dma; original_dma2=fake_dma;
    title_id=0x0005001012345678ULL; start(); assert(!created);
    title_id=0x0005000012345678ULL; fail_create=1; start(); assert(!created && LOAD(exit_flag));
    fail_create=0; start(); assert(created);
    keytest();
    assert(LOAD(sound)==1);
    simulate(0,0,2600,1450);
    assert(mounted && fake_mount_count==1);
    assert(!LOAD(sound) && LOAD(wanted));
    record();
    assert(!LOAD(wanted) && !outstanding);
    press(VPAD_BUTTON_MINUS);
    assert(LOAD(sound)==1);
    simulate(1,3000,4100,-1);
    simulate(2,4400,-1,-1);
    simulate(4,9200,-1,-1);
    simulate(5,9600,10900,-1);
    simulate(6,11000,13400,-1);
    simulate(3,13500,-1,-1);
    for(int m=7;m<=13;m++) {
        problem_mode=m;
        if(m==10 || m==12) mounted=0;
        int ok=sd_begin();
        assert(ok==(m==12));
        if(!ok) puts(sd_problem());
        sd_end();
        assert(!opened && client<0 && !outstanding);
    }
    assert(fake_mount_count==3);
    simulate(14,18000,-1,-1);
    int start_pics=pixels;
    simulate(15,19000,21040,-1);
    assert(pixels-start_pics>=20);
    puts("Mount fallback, duplicate prevention, 30fps input cadence and memory failure OK");
    GX2ColorBuffer black={0};
    black.surface=(GX2Surface){854,480,1,896,1,1,26,0,3,1,sizeof frame,64,frame};
    memset(frame,0,sizeof frame);
    for(unsigned a=3;a<sizeof frame;a+=4) frame[a]=255;
    unsigned char *rgb=malloc(WIDTH*HEIGHT*4);
    assert(video_begin()); video_request();
    rec_scan(&black,1); assert(!video_ready());
    rec_scan(&black,4); assert(video_fetch(rgb)==2);
    for(unsigned a=2;a<sizeof frame;a+=4) frame[a]=255;
    video_request(); rec_scan(&black,4); assert(video_fetch(rgb)==1);
    free(rgb); assert(video_close() && !outstanding);
    puts("Opaque black detection, blue-only input and TV exclusion OK");
    assert(video_begin()); video_request(); lost();
    assert(!LOAD(accepting) && LOAD(state)==IDLE);
    gained();
    STORE(state,GPU);
    int before=tick;
    assert(video_close()==0 && LOAD(timed_out) && tick-before==250 && !video_begin());
    STORE(state,IDLE); STORE(timed_out,0u);
    STORE(problem,SYNC); assert(!video_close() && !video_begin());
    STORE(problem,NOTHING);
    puts("Foreground loss, stalled GPU wait limit and sync fault latch OK");
    assert(!LOAD(wanted) && !outstanding);
    printf("Forwarded %u scan calls and %u DMA calls.\n",scans,dmas);
    quit(); quit(); assert(!created && joins==1);
    return 0;
}
#endif
#endif

