/* SPDX-License-Identifier: GPL-3.0-or-later
 * PadRec for Aroma. No sockets, file descriptors, or controller injection.
 * The program uses only freestanding C, WUT imports and the WUPS wire ABI.
 */
#include "plugin.h"
#include "audio.h"
#include "video.h"
#include "sd.h"
#include "jpeg.h"
#include <coreinit/debug.h>
#include <coreinit/title.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <coreinit/dynload.h>
#include <coreinit/memorymap.h>
#include <vpad/input.h>
#include <stddef.h>

SECTION(".wups.meta") static char metadata[] =
    "name=PadRec\0wups=0.9.1\0version=0.12.0\0author=PadRec\0license=GPL\0"
    "description=GamePad MJPEG and optional stereo audio to SD\0"
    "buildtimestamp=" __DATE__ " " __TIME__;
void __wups_start(void) {}
void *memset(void *dst,int c,size_t n) {
    volatile unsigned char *p=dst;
    while(n--) *p++=(unsigned char)c;
    return dst;
}
void *memcpy(void *dst,const void *src,size_t n) {
    unsigned char *d=dst; const unsigned char *s=src;
    while(n--) *d++=*s++;
    return dst;
}
typedef struct { uint8_t r,g,b,a; } Color;
typedef int (*Notify)(const char *,int,float,float,Color,Color,void (*)(void*,void*),void*);
static Notify notify;
typedef int (*IsReady)(unsigned char *);
static IsReady overlay;
static OSDynLoad_Module mod;
static unsigned exit_flag=1,foreground,wanted,sound=1,report,held,capture_audio;
static unsigned seen_pad,lite,tone_level;
/* Only recording intent and audio/quality preferences cross title boundaries.
   No SD flags, file handles or image pointers are used to resume. */
enum { REC_OFF=0, REC_ON=1, REC_PENDING=2 };
enum { SKIP_TITLE, GAME_TITLE, WII_MENU, MII_MAKER };
static int created,title_kind;
#include "combos.h"
/* Presets for the two reported games, Japan / America / Europe.
   No brightness guesses based on scene content. A new title resets it. */
static unsigned initial_tone(uint64_t id) {
    if((unsigned)(id>>32)!=0x00050000) return TONE_OFF;
    switch((uint32_t)id) {
        case 0x10162b00: case 0x10176900: case 0x10176a00: /* Splatoon */
        case 0x1010eb00: case 0x1010ec00: case 0x1010ed00: /* Mario Kart 8 */
            return TONE_SRGB;
        default:return TONE_OFF;
    }
}
static const char *tone_label(unsigned setting) {
    if(setting==TONE_SRGB) return "PadRec: Gamma sRGB";
    if(setting==TONE_SOFT) return "PadRec: Gamma Soft";
    return "PadRec: Gamma OFF";
}
/* The HOME-button overlay is a separate applet. Do not follow it into
   another process. Only opt in to these six specific system titles. */
static int classify_title(uint64_t id) {
    if(id==0x0005000013374842ULL) return SKIP_TITLE;
    unsigned family=(unsigned)(id>>32);
    if(family==0x00050000 || family==0x00050002) return GAME_TITLE;
    if(family!=0x00050010) return SKIP_TITLE;
    switch((uint32_t)id) {
        case 0x10040000: case 0x10040100: case 0x10040200: return WII_MENU;
        case 0x1004a000: case 0x1004a100: case 0x1004a200: return MII_MAKER;
        default:return SKIP_TITLE;
    }
}
static const char *location(void) {
    if(title_kind==WII_MENU) return "START | Wii U Menu";
    if(title_kind==MII_MAKER) return "START | Mii Maker";
    return "START | Game";
}
static OSThread worker __attribute__((aligned(64)));
static unsigned char stack[96*1024] __attribute__((aligned(64)));
static void find_notify(void) {
    if(mod) return;
    OSDynLoad_Module h=0;
    if(OSDynLoad_Acquire("homebrew_notifications",&h)==OS_DYNLOAD_OK) {
        void *fn=0;
        if(OSDynLoad_FindExport(h,OS_DYNLOAD_EXPORT_FUNC,"NMAddStaticNotification",&fn)!=OS_DYNLOAD_OK || !fn) {
            OSDynLoad_Release(h);
            return;
        }
        notify=(Notify)fn; mod=h;
        fn=0;
        if(OSDynLoad_FindExport(h,OS_DYNLOAD_EXPORT_FUNC,"NMIsOverlayReady",&fn)==OS_DYNLOAD_OK)
            overlay=(IsReady)fn;
    }
}
static int notice(const char *msg) {
    OSReport("[PadRec] %s\n",msg);
    if(!LOAD(foreground) || LOAD(exit_flag)) return 0;
    if(!notify) find_notify();
    return notify && notify(msg,0,3.5f,0.0f,(Color){255,255,255,255},(Color){15,53,68,245},0,0)==0;
}
static int32_t input(VPADChan,VPADStatus *,uint32_t,VPADReadError *);
ORIGINAL(input);
static int32_t input(VPADChan channel,VPADStatus *buf,uint32_t count,VPADReadError *err) {
    int32_t n=original_input(channel,buf,count,err);
    if(channel!=0 || !count || n<1 || !buf || (err && *err!=VPAD_READ_SUCCESS) ||
       !LOAD(foreground) || LOAD(exit_flag)) return n;
    if(!LOAD(seen_pad)) STORE(seen_pad,1u);
    if(LOAD(routes[0])!=LEGACY && LOAD(routes[1])!=LEGACY && LOAD(routes[KEY_QUALITY])!=LEGACY &&
       LOAD(routes[KEY_TONE])!=LEGACY) return n;
    /* A single fallback path for unregistered combos. Ignore stick emulation
       and repeat flags, not other physical keys.
       Only arm on the final button edge. Releasing L/ZR from four shoulders must
       never turn a rejected combination into an accepted one. */
    unsigned h=buf[0].hold & 0x7ffffu;
    unsigned base=VPAD_BUTTON_R|VPAD_BUTTON_ZL;
    unsigned buttons=h&(VPAD_BUTTON_PLUS|VPAD_BUTTON_MINUS|VPAD_BUTTON_UP|VPAD_BUTTON_DOWN);
    if(!buttons) { STORE(held,0u); return n; }
    if(SWAP(held,1u)) return n;
    if(h!=(base|buttons)) return n;
    if(buttons==VPAD_BUTTON_PLUS && LOAD(routes[KEY_RECORD])==LEGACY) dispatch_key(KEY_RECORD);
    if(buttons==VPAD_BUTTON_UP && LOAD(routes[KEY_QUALITY])==LEGACY) dispatch_key(KEY_QUALITY);
    if(buttons==VPAD_BUTTON_DOWN && LOAD(routes[KEY_TONE])==LEGACY) dispatch_key(KEY_TONE);
    if(buttons==VPAD_BUTTON_MINUS && LOAD(routes[KEY_AUDIO])==LEGACY) dispatch_key(KEY_AUDIO);
    return n;
}
static void dma1(short *,unsigned);
static void dma2(short *,unsigned);
ORIGINAL(dma1);
ORIGINAL(dma2);
static void tap(short *p,unsigned n,unsigned source) {
    if(!LOAD(capture_audio) || !LOAD(sound) || !p || n<576 || n>2304 || n%576) return;
    uintptr_t address=(uintptr_t)p;
    if((address&1u) || address>UINTPTR_MAX-575) return;
    if(!OSIsAddressValid(address) || !OSIsAddressValid(address+575)) return;
    audio_push(p,n,source);
}
static void dma1(short *p,unsigned n) {
    tap(p,n,1);
    original_dma1(p,n);
}
static void dma2(short *p,unsigned n) {
    tap(p,n,2);
    original_dma2(p,n);
}
static int running(void) { return !LOAD(exit_flag) && LOAD(foreground) && LOAD(wanted)==REC_ON; }
static int same(unsigned mode) { return running() && mode==LOAD(sound); }
static void nap(unsigned ms) { OSSleepTicks(OSMillisecondsToTicks(ms)); }
/* Only the worker may re-arm, outside record(). Wait for a fresh scan
   before applying the normal 4 s capture deadline. Manual stop wins. */
static int worker_ready(void) {
    unsigned waits=960;
    while(LOAD(wanted)==REC_PENDING && !LOAD(exit_flag) && LOAD(foreground)) {
        unsigned expect=REC_PENDING;
        if(video_seen()) {
            if(claim(wanted,expect,REC_ON)) {
                /* lost() could have observed PENDING just before this CAS.
                   Keep the handoff alive if we lost the title during it. */
                if(!running()) {
                    expect=REC_ON;
                    claim(wanted,expect,REC_PENDING);
                } else sd_probe("RESUME | GamePad detected");
            }
            break;
        }
        if(!waits) {
            if(claim(wanted,expect,REC_OFF)) {
                notice("PadRec: resume timed out");
                sd_probe("PadRec: resume timed out");
            }
            break;
        }
        --waits;
        OSSleepTicks(OSTimerClockSpeed/32);
    }
    return running();
}
static void record(void) {
    unsigned mode=LOAD(sound), small=LOAD(lite), applied=LOAD(tone_level);
    unsigned char *rgb=0,*packet=0,*index=0;
    const char *error=0, *warning=0;
    int saved=0,attempted=0,begun=0;
    int first=1, late=0, resynced=0, last_audio=0;
    Avi avi={0};
    STORE(report,0u);
    int shown=notice(mode?"PadRec: starting + audio":"PadRec: starting (silent)");
    if(!MEMAllocFromMappedMemoryEx || !MEMFreeToMappedMemory || !MEMAllocFromMappedMemoryForGX2Ex) {
        error="PadRec: MemoryMapping missing"; goto cleanup;
    }
    attempted=1;
    if(!sd_begin()) { error=sd_problem(); goto cleanup; }
    sd_status(location());
    sd_status(tone_label(applied));
    sd_status(small?"OUTPUT | Lite 512x288 422":"OUTPUT | HQ 854x480 422");
    sd_status(shown?"START | notification accepted":"START | notification unavailable");
    if(!same(mode)) goto cleanup;
    rgb=MEMAllocFromMappedMemoryEx((small?WIDTH_LITE*HEIGHT_LITE:WIDTH*HEIGHT)*4,64);
    packet=MEMAllocFromMappedMemoryEx(CHUNK_CAP,64);
    index=MEMAllocFromMappedMemoryEx(8+MAXFRAMES*(mode?32:16),64);
    if(!rgb || !packet || !index) { error="PadRec: out of memory"; goto cleanup; }
    if(small) avi_begin_lite(&avi,index,mode);
    else avi_begin(&avi,index,mode);
    if(!video_begin()) { error=video_problem(); goto cleanup; }
    begun=1;
    if(!same(mode)) goto cleanup;
    OSTime wait=OSGetSystemTime(), tps=(OSTime)OSTimerClockSpeed;
    const OSTime period=tps/FPS;
    while(same(mode) && !video_ready()) {
        if(video_fault() || OSGetSystemTime()-wait>4*tps) { error=video_problem(); goto cleanup; }
        video_request(); nap(5);
    }
    if(!same(mode)) goto cleanup;
    unsigned n=0, black=0, stale=0;
    if(!sd_room()) { error=sd_problem(); goto cleanup; }
    if(!same(mode)) goto cleanup;
    if(!sd_open(&avi)) { error="PadRec: SD open failed"; goto cleanup; }
    OSTime boundary=OSGetSystemTime();
    if(mode) { audio_begin(); STORE(capture_audio,1u); }
    for(;;) {
        /* The frame clock and PCM queue span all parts. For a short stall,
           catch up using the previously encoded image, without consuming
           the fresh GPU frame until the worker is back on schedule. */
        OSTime lag=OSGetSystemTime()-boundary;
        if(lag>tps/2) {
            /* The PCM queue is bounded. After a long stall resume at the
               present time instead of terminating or accumulating drift. */
            if(mode) audio_begin();
            boundary=OSGetSystemTime();
            lag=0;
            resynced=1;
        }
        int catchup=n && lag>=period;
        unsigned level=LOAD(tone_level);
        if(!catchup) video_tone(level);
        unsigned fresh=catchup?0:(small?video_fetch_lite(rgb):video_fetch(rgb));
        if(fresh) {
            if(level!=applied) {
                applied=level;
                notice(tone_label(applied));
                sd_status(tone_label(applied));
            }
            stale=0;
            black=fresh==2?black+1:0;
            n=small?encode_jpeg_lite(rgb,packet+8,MAXJPEG):encode_jpeg(rgb,packet+8,MAXJPEG);
            if(!n) { error="PadRec: JPEG failed"; break; }
            if(black==40) {
                warning="PadRec: black DRC frames";
                notice(warning);
            }
        } else if(video_fault() || !n || (!catchup && ++stale>=15*FPS)) {
            error=video_problem(); break;
        }
        if(catchup) late=1;
        /* Defer opening a subsequent part until we have a valid frame.
           On a stop during the split there is no empty file to finalize. */
        if(!first && !avi.frames) {
            if(!same(mode)) break;
            saved=0;
            if(!sd_open(&avi)) { error="PadRec: SD open failed"; goto cleanup; }
        }
        boundary+=period;
        OSTime now;
        while(same(mode) && (now=OSGetSystemTime())<boundary+period/5) {
            if(now>=boundary-period*2/5 && !video_ready()) video_request();
            nap(3);
        }
        if(same(mode) && !video_ready()) video_request();
        unsigned got=0;
        if(mode) got=audio_take(packet+16+n+(n&1),SAMPLES);
        unsigned bytes=avi_pair(&avi,packet,n,got!=0);
        if(!bytes || !sd_put(packet,bytes)) {
            error="PadRec: write failed, check .tmp"; goto cleanup;
        }
        if(first) {
            if(small) notice(mode?"PadRec: REC + audio 512x288":"PadRec: REC (silent) 512x288");
            else notice(mode?"PadRec: REC + audio 854x480":"PadRec: REC (silent) 854x480");
            first=0;
        }
        if(mode && avi.frames==20 && !avi.have_audio) {
            warning="PadRec: no GamePad audio";
            notice(warning);
        }
        if(!same(mode)) break;
        if(avi.frames%FPS==0 && !sd_room()) { error=sd_problem(); break; }
        if(avi.frames==MAXFRAMES) {
            if(!sd_commit(&avi)) {
                error="PadRec: finalize failed, check .tmp"; goto cleanup;
            }
            saved=1; last_audio=avi.have_audio;
            if(small) avi_begin_lite(&avi,index,mode);
            else avi_begin(&avi,index,mode);
            sd_status("SPLIT | AVI saved");
            if(!same(mode)) break;
            if(!sd_room() || !sd_next()) { error=sd_problem(); break; }
            if(!same(mode)) break;
        }
    }
    STORE(capture_audio,0u); audio_end();
    video_cancel();
    if(avi.frames) {
        saved=sd_commit(&avi);
        last_audio=avi.have_audio;
        if(!saved) error="PadRec: finalize failed, check .tmp";
    }
cleanup:
    STORE(capture_audio,0u); audio_end();
    if(!video_close() && !error) error=video_problem();
    if(rgb) MEMFreeToMappedMemory(rgb);
    if(packet) MEMFreeToMappedMemory(packet);
    if(index) MEMFreeToMappedMemory(index);
    const char *details=begun?video_details():0;
    sd_error(error?error:warning,details);
    if(attempted && details) sd_status(details);
    if(attempted) {
        if(late) sd_status("TIMING | held frames to catch up");
        if(resynced) sd_status("TIMING | resumed after stall, gap possible");
        if(error || warning) sd_status(error?error:warning);
        if(saved) sd_status(mode?(last_audio?"SAVED | audio":"SAVED | no audio data"):"SAVED | silent");
        else if(!error) sd_status("Cancelled before first frame");
    }
    sd_end();
    if(error && !attempted) sd_probe(error);
    if(error) STORE(wanted,0u);
    if(saved && !running())
        notice(mode?(last_audio?"PadRec: AVI saved + audio":"PadRec: saved (no audio data)"):"PadRec: AVI saved (silent)");
    if(error) notice(error);
}
static const char *activity(void) {
    if(LOAD(seen_pad)) return video_seen()?"VPAD=yes DRC=yes":"VPAD=yes DRC=not seen";
    return video_seen()?"VPAD=not seen DRC=yes":"VPAD=not seen DRC=not seen";
}
static int run(int argc,void *arg) {
    (void)argc; (void)arg;
    const OSTime tps=OSTimerClockSpeed, boot=OSGetSystemTime();
    OSTime retry=boot+2*tps;
    int probed=0,checked=0,announced=0,tries=0;
    const char *issue=0;
    while(!LOAD(exit_flag)) {
        if(!LOAD(foreground)) { nap(35); continue; }
        OSTime now=OSGetSystemTime();
        if(!probed && (now-boot>=tps || running() || LOAD(report))) {
            issue=sd_probe(key_info());
            if(issue) OSReport("[PadRec] %s\n",issue);
            probed=1;
        }
        if(worker_ready()) { announced=1; record(); }
        else {
            unsigned pending=SWAP(report,0u);
            if(pending) {
                announced=1;
                const char *msg=pending==3?tone_label(LOAD(tone_level)):
                                pending==2?(LOAD(lite)?"PadRec: Lite 512x288":"PadRec: HQ 854x480"):
                                     (LOAD(sound)?"PadRec: audio ON":"PadRec: audio OFF");
                notice(msg); sd_probe(msg);
            }
            if(!announced && now>=retry && tries<3 && LOAD(foreground)) {
                unsigned char visible=0;
                if(!notify) find_notify();
                int ready=overlay && overlay(&visible)==0 && visible;
                if((ready && (video_seen() || LOAD(seen_pad))) || now-boot>=8*tps) {
                    const char *msg=combo_conflict()?key_info():(issue?issue:"PadRec 0.12 ready: R + ZL + Plus");
                    announced=notice(msg);
                    ++tries;
                    if(announced || tries==3)
                        sd_probe(announced?"READY | notification accepted":"READY | notification failed");
                    retry=now+2*tps;
                } else retry=now+tps/3;
            }
            if(!checked && now-boot>=9*tps && !running()) {
                checked=1; sd_probe(activity());
            }
            nap(35);
        }
    }
    return 0;
}
static void lost(void) {
    STORE(foreground,0u);
    unsigned expect=REC_ON;
    claim(wanted,expect,REC_PENDING);
    STORE(capture_audio,0u);
    STORE(held,1u); video_cancel();
}
static void gained(void) {
    if(!LOAD(exit_flag)) {
        if(!LOAD(foreground)) video_reset_seen();
        STORE(foreground,1u);
    }
}
static void quit(void) {
    STORE(exit_flag,1u); lost();
    if(created) {
        OSSetThreadPriority(&worker,10);
        OSJoinThread(&worker,0); created=0;
    }
    sd_title_end();
    notify=0; overlay=0;
    if(mod) { OSDynLoad_Release(mod); mod=0; }
}
static void stop_all(void) { quit(); STORE(wanted,REC_OFF); }
static void start(void) {
    if(created) return;
    uint64_t id=OSGetTitleID();
    title_kind=classify_title(id);
    if(title_kind==SKIP_TITLE) { STORE(wanted,REC_OFF); return; }
    STORE(tone_level,initial_tone(id));
    STORE(report,0u);
    if(LOAD(wanted)==REC_PENDING && LOAD(routes[KEY_RECORD])!=CONFLICT) {
        STORE(held,1u);
    } else {
        STORE(sound,1u); STORE(lite,0u); STORE(held,0u);
        STORE(wanted,REC_OFF);
    }
    STORE(foreground,1u); STORE(exit_flag,0u);
    video_reset_seen(); STORE(seen_pad,0u);
    find_notify();
    if(!OSCreateThread(&worker,run,0,0,stack+sizeof stack,sizeof stack,18,OS_THREAD_ATTRIB_AFFINITY_ANY)) {
        notice("PadRec: worker failed"); stop_all(); return;
    }
    created=1; OSSetThreadName(&worker,"PadRec SD");
    OSResumeThread(&worker);
}
static void deinit(void) { stop_all(); remove_combos(); }
SECTION(".wups.hooks") static Hook hooks[]={
    {INIT_BUTTON_COMBO,(void (*)(void))init_combos},{INIT_PLUGIN,setup_combos},
    {APP_START,start},{FG_LOST,lost},{FG_GAIN,gained},{EXIT_REQUEST,quit},{APP_END,quit},{DEINIT_PLUGIN,deinit}
};
SECTION(".wups.load") static Patch patches[]={
    PATCH(LIB_GX2,GX2CopyColorBufferToScanBuffer,rec_scan),
    PATCH(LIB_VPAD,VPADRead,input),
    PATCH(LIB_SNDCORE2,AI2InitDMA,dma1),
    PATCH(LIB_SND_CORE,AI2InitDMA,dma2)
};

