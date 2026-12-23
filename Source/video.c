/* SPDX-License-Identifier: GPL-3.0-or-later
 * One in-flight surface, exclusively handed off to the recording thread.
 * Do not keep a game's color buffer after its scan call returns.
 */
#include "video.h"
#include "plugin.h"
#include "avi.h"
#include "pixels.h"
#include "tone.h"
#include <gx2/event.h>
#include <gx2/state.h>
#include <gx2/mem.h>
#include <gx2/displaylist.h>
#include <coreinit/cache.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>

enum { IDLE, WAIT, GPU, READY };
enum { NOTHING, OK, FORMAT, SIZE, MEMORY, LIST, SYNC, NOIMAGE, MIP, SLICE, DIM, AA, LAYOUT };
/* Never retain game pointers. GPU -> IDLE or READY transfers ownership.
   Format the descriptor on the worker only after video_close. */
typedef struct {
    unsigned valid,format,w,h,dim,depth,mip,levels,slice,count,aa,pitch,tile,bytes,image,mips;
} FrameInfo;
static FrameInfo last;
static char details[232];
static void remember(const GX2ColorBuffer *cb) {
    const GX2Surface *s=&cb->surface;
    last=(FrameInfo){1,s->format,s->width,s->height,s->dim,s->depth,
        cb->viewMip,s->mipLevels,cb->viewFirstSlice,cb->viewNumSlices,s->aa,
        s->pitch,s->tileMode,s->imageSize,s->image!=0,s->mipmaps!=0};
}
static unsigned state, problem, accepting, timed_out, seen_drc;
void video_reset_seen(void) { STORE(seen_drc,0u); }
int video_seen(void) { return LOAD(seen_drc)!=0; }
static GX2Surface linear, resolved;
__typeof__(rec_scan) *original_rec_scan __attribute__((section(".data"))) = 0;

static void release(GX2Surface *d) {
    if(d->image) MEMFreeToMappedMemory(d->image);
    *d=(GX2Surface){0};
}
static int prepare(GX2Surface *d,unsigned w,unsigned h,unsigned fmt,unsigned bpp,int cpu) {
    if(d->image && d->width==w && d->height==h && d->format==fmt) return 1;
    release(d);
    d->dim=GX2_SURFACE_DIM_TEXTURE_2D;
    d->width=w; d->height=h;
    d->depth=1; d->mipLevels=1; d->format=fmt;
    d->aa=GX2_AA_MODE1X;
    d->use=GX2_SURFACE_USE_TEXTURE | GX2_SURFACE_USE_COLOR_BUFFER;
    d->tileMode=cpu ? GX2_TILE_MODE_LINEAR_ALIGNED : GX2_TILE_MODE_DEFAULT;
    GX2CalcSurfaceSizeAndAlignment(d);
    if(!d->imageSize || d->imageSize>10u*1024*1024 || !d->alignment ||
       d->alignment>0x100000 || (d->alignment&(d->alignment-1))) return 0;
    if(cpu && (d->pitch<d->width || d->pitch>4096 || d->pitch*d->height*bpp>d->imageSize)) return 0;
    d->image=MEMAllocFromMappedMemoryForGX2Ex(d->imageSize,d->alignment);
    if(!d->image) return 0;
    DCFlushRange(d->image,d->imageSize);
    return 1;
}
static unsigned capture(const GX2ColorBuffer *cb) {
    const GX2Surface *s=&cb->surface;
    remember(cb);
    unsigned fmt=s->format, bpp=pixel_bytes(fmt);
    if(!bpp) return FORMAT;
    if(!s->image) return NOIMAGE;
    if(!s->width || !s->height || s->width>8192 || s->height>8192) return SIZE;
    unsigned level=cb->viewMip, slice=cb->viewFirstSlice;
    if(level && (level>=14 || level>=s->mipLevels || !s->mipmaps || !s->mipmapSize)) return MIP;
    unsigned w=s->width>>level, h=s->height>>level;
    if(!w || !h || w>1920 || h>1080) return SIZE;
    if((unsigned)s->aa>GX2_AA_MODE8X || (s->aa && level)) return AA;
    unsigned layers=1;
    switch((unsigned)s->dim) {
        case GX2_SURFACE_DIM_TEXTURE_2D:
        case GX2_SURFACE_DIM_TEXTURE_2D_MSAA:
            /* The depth field is unused for a plain 2D view. */
            break;
        case GX2_SURFACE_DIM_TEXTURE_2D_ARRAY:
        case GX2_SURFACE_DIM_TEXTURE_2D_MSAA_ARRAY:
            layers=s->depth; break;
        default: return DIM;
    }
    if(!layers || slice>=layers || cb->viewNumSlices>layers-slice ||
       (s->aa && cb->viewNumSlices>1)) return SLICE;
    if(!s->pitch || s->pitch<s->width || s->pitch>16384 || (unsigned)s->tileMode>16) return LAYOUT;
    if(GX2GetDisplayListWriteStatus()) return LIST;
    if(!prepare(&linear,w,h,fmt,bpp,1)) return MEMORY;
    if(s->aa!=GX2_AA_MODE1X) {
        if(!prepare(&resolved,w,h,fmt,bpp,0)) return MEMORY;
        GX2ResolveAAColorBuffer(cb,&resolved,0,0);
        GX2Invalidate(GX2_INVALIDATE_MODE_COLOR_BUFFER,resolved.image,resolved.imageSize);
        s=&resolved; level=slice=0;
    }
    /* Copy in the native format. The worker converts and scales if needed. */
    GX2CopySurface(s,level,slice,&linear,0,0);
    GX2Invalidate(GX2_INVALIDATE_MODE_COLOR_BUFFER,linear.image,linear.imageSize);
    GX2Flush();
    return GX2DrawDone()?OK:SYNC;
}
void rec_scan(const GX2ColorBuffer *cb,GX2ScanTarget target) {
    if((target & GX2_SCAN_TARGET_DRC0) && cb && !LOAD(seen_drc)) STORE(seen_drc,1u);
    if((target & GX2_SCAN_TARGET_DRC0) && cb && LOAD(accepting) && LOAD(state)==WAIT) {
        unsigned want=WAIT;
        if(claim(state,want,GPU)) {
            if(!LOAD(accepting)) { STORE(state,IDLE); original_rec_scan(cb,target); return; }
            unsigned code=capture(cb);
            STORE(problem,code);
            STORE(state,code==OK?READY:IDLE);
        }
    }
    original_rec_scan(cb,target);
}
int video_fault(void) {
    unsigned p=LOAD(problem);
    return p==SYNC || p==MEMORY || LOAD(timed_out);
}
int video_begin(void) {
    if(video_fault() || LOAD(state)!=IDLE) return 0;
    last.valid=0;
    STORE(accepting,1u);
    return 1;
}
void video_cancel(void) {
    STORE(accepting,0u);
    unsigned waiting=WAIT;
    claim(state,waiting,IDLE);
}
void video_request(void) {
    if(!LOAD(accepting) || video_fault()) return;
    unsigned idle=IDLE;
    claim(state,idle,WAIT);
}
int video_ready(void) { return LOAD(state)==READY; }
/* Map destination pixel centres onto source centres in Q8. The largest
   product is 1707 * 1920 * 128. Clamp both taps to the visible rectangle,
   including for a one-pixel mip level; never sample the row padding. */
typedef struct { uint16_t lo,hi,mix; } Taps;
static Taps taps(unsigned i,unsigned src,unsigned dst) {
    unsigned pos=((2*i+1)*src*128u+dst/2)/dst;
    pos=pos>128?pos-128:0;
    unsigned base=pos>>8;
    if(base>=src-1) return (Taps){src-1,src-1,0};
    return (Taps){base,base+1,pos&255};
}
static int byte_rgb(unsigned fmt) {
    return fmt==C_RGBA8 || fmt==C_SRGB8 || fmt==C_UINT8;
}
static unsigned frame_tone;
void video_tone(unsigned mode) {
    frame_tone=mode<=TONE_SOFT?mode:TONE_OFF;
}
static unsigned copy_native(unsigned char *rgb,unsigned width,unsigned height) {
    const unsigned char *image=linear.image;
    unsigned fmt=linear.format,bpp=pixel_bytes(fmt);
    int word_copy=byte_rgb(fmt) && !(((uintptr_t)image|(uintptr_t)rgb)&3u);
    unsigned bright=0;
    for(unsigned y=0;y<height;y++) {
        const unsigned char *row=image+y*linear.pitch*bpp;
        unsigned char *out=rgb+y*width*4;
        if(frame_tone && byte_rgb(fmt)) {
            const unsigned char *t=tone8[frame_tone-1];
            for(unsigned x=0;x<width;x++,out+=4,row+=4) {
                out[0]=t[row[0]]; out[1]=t[row[1]]; out[2]=t[row[2]]; out[3]=row[3];
                bright|=out[0]|out[1]|out[2];
            }
        } else if(word_copy) {
            const uint32_t *src32=(const uint32_t *)row;
            uint32_t *dst32=(uint32_t *)out, channels=0;
            for(unsigned x=0;x<width;x++) {
                uint32_t pixel=src32[x];
                dst32[x]=pixel; channels|=pixel;
            }
            const unsigned char *c=(const unsigned char *)&channels;
            bright|=c[0]|c[1]|c[2];
        } else {
            for(unsigned x=0;x<width;x++,out+=4) {
                tone_pixel(fmt,row+x*bpp,out,frame_tone);
                bright|=out[0]|out[1]|out[2];
            }
        }
    }
    return bright;
}
/* Worker only. Decode packed formats once per source row. Adjacent taps
   use opposite slots; the row tags are reset on each new frame. */
static const unsigned char *sample_row(unsigned y,unsigned tags[2]) {
    static unsigned char rows[2][1920*4];
    unsigned fmt=linear.format,bpp=pixel_bytes(fmt);
    const unsigned char *row=(const unsigned char *)linear.image+y*linear.pitch*bpp;
    if(!frame_tone && byte_rgb(fmt)) return row;
    unsigned slot=y&1;
    if(tags[slot]!=y) {
        for(unsigned x=0;x<linear.width;x++)
            tone_pixel(fmt,row+x*bpp,rows[slot]+x*4,frame_tone);
        tags[slot]=y;
    }
    return rows[slot];
}
static unsigned scale_rgb(unsigned char *rgb,unsigned width,unsigned height) {
    static Taps columns[WIDTH];
    _Static_assert(WIDTH_LITE<=WIDTH,"tap table too short");
    unsigned tags[2]={~0u,~0u},bright=0;
    for(unsigned x=0;x<width;x++) columns[x]=taps(x,linear.width,width);
    for(unsigned y=0;y<height;y++) {
        Taps v=taps(y,linear.height,height);
        const unsigned char *top=sample_row(v.lo,tags);
        const unsigned char *bottom=sample_row(v.hi,tags);
        unsigned char *out=rgb+y*width*4;
        for(unsigned x=0;x<width;x++,out+=4) {
            Taps h=columns[x];
            const unsigned char *a=top+h.lo*4,*b=top+h.hi*4;
            const unsigned char *c=bottom+h.lo*4,*d=bottom+h.hi*4;
            for(unsigned k=0;k<3;k++) {
                int u=a[k]*256+(b[k]-a[k])*h.mix;
                int w=c[k]*256+(d[k]-c[k])*h.mix;
                out[k]=(unsigned char)((u*256+(w-u)*v.mix+32768)>>16);
            }
            out[3]=255;
            bright|=out[0]|out[1]|out[2];
        }
    }
    return bright;
}
static unsigned fetch_rgb(unsigned char *rgb,unsigned width,unsigned height) {
    if(!video_ready()) return 0;
    DCInvalidateRange(linear.image,linear.imageSize);
    unsigned bright=linear.width==width && linear.height==height
        ?copy_native(rgb,width,height):scale_rgb(rgb,width,height);
    STORE(state,IDLE);
    return bright?1:2;
}
unsigned video_fetch(unsigned char *rgb) {
    return fetch_rgb(rgb,WIDTH,HEIGHT);
}
unsigned video_fetch_lite(unsigned char *rgb) {
    return fetch_rgb(rgb,WIDTH_LITE,HEIGHT_LITE);
}
static char *field(char *p,const char *key,unsigned value,unsigned base) {
    char digits[10]; unsigned i=0;
    while(*key && p<details+sizeof details-1) *p++=*key++;
    do { digits[i++]="0123456789abcdef"[value%base]; value/=base; } while(value);
    while(i && p<details+sizeof details-1) *p++=digits[--i];
    *p=0; return p;
}
const char *video_details(void) {
    if(LOAD(timed_out) || LOAD(state)!=IDLE || !last.valid) return 0;
    char *p=field(details,"DRC fmt=0x",last.format,16);
    p=field(p," ",last.w,10); p=field(p,"x",last.h,10);
    p=field(p," dim=",last.dim,10); p=field(p," depth=",last.depth,10);
    p=field(p," mip=",last.mip,10); p=field(p,"/",last.levels,10);
    p=field(p," slice=",last.slice,10); p=field(p," count=",last.count,10);
    p=field(p," aa=",last.aa,10); p=field(p," pitch=",last.pitch,10);
    p=field(p," tile=",last.tile,10); p=field(p," bytes=",last.bytes,10);
    p=field(p," image=",last.image,10); field(p," mips=",last.mips,10);
    return details;
}
const char *video_problem(void) {
    if(LOAD(timed_out)) return "PadRec: GPU busy, restart game";
    switch(LOAD(problem)) {
        case FORMAT:return "PadRec: DRC pixel format (see log)";
        case NOIMAGE:return "PadRec: DRC image missing";
        case MIP:return "PadRec: invalid DRC mip";
        case SLICE:return "PadRec: invalid DRC slice";
        case DIM:return "PadRec: unsupported DRC dimension";
        case AA:return "PadRec: unsupported DRC samples";
        case LAYOUT:return "PadRec: invalid DRC layout";
        case SIZE:return "PadRec: unsupported DRC size";
        case MEMORY:return "PadRec: GX2 memory full";
        case LIST:return "PadRec: display list only";
        case SYNC:return "PadRec: GPU sync failed";
        default:return "PadRec: no DRC frames";
    }
}
int video_close(void) {
    video_cancel();
    if(LOAD(timed_out)) return 0;
    unsigned polls=0;
    for(;;) {
        unsigned s=LOAD(state);
        if(s==GPU) {
            if(++polls>250) { STORE(timed_out,1u); return 0; }
            OSSleepTicks(OSMillisecondsToTicks(1)); continue;
        }
        if(claim(state,s,IDLE)) break;
    }
    /* A GPU timeout leaves ownership uncertain. Do not recycle an in-flight
       allocation. Recording is refused for the rest of this title on timeout. */
    if(LOAD(problem)==SYNC) return 0;
    release(&linear); release(&resolved); STORE(problem,NOTHING);
    return 1;
}

