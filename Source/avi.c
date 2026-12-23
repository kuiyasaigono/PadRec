/* SPDX-License-Identifier: GPL-3.0-or-later
 * RIFF AVI 1.0 with a single idx1. Byte stores for both endiannesses.
 */
#include "avi.h"
typedef unsigned char Byte;
static void le(Byte *p,unsigned v) { p[0]=v; p[1]=v>>8; p[2]=v>>16; p[3]=v>>24; }
static void tag(Byte *p,const char *s) { for(int i=0;i<4;i++) p[i]=s[i]; }
static void entry(Byte *p,const char *name,unsigned off,unsigned n) {
    tag(p,name); le(p+4,16); le(p+8,off); le(p+12,n);
}
void avi_begin(Avi *a,Byte *index,unsigned sound) {
    a->sound=!!sound;
    a->width=WIDTH; a->height=HEIGHT;
    a->idx=index; a->frames=a->media=a->peak=a->have_audio=0;
    tag(index,"idx1"); le(index+4,0);
}
void avi_begin_lite(Avi *a,Byte *index,unsigned sound) {
    avi_begin(a,index,sound);
    a->width=WIDTH_LITE; a->height=HEIGHT_LITE;
}
/* JPEG at chunk+8, PCM at chunk+16+even(jpeg_bytes). Missing audio
 * samples become zeros so a late packet cannot shorten the AVI timeline. */
unsigned avi_pair(Avi *a, Byte *p, unsigned n, int audio_present) {
    if(!n || n>MAXJPEG || a->frames>=MAXFRAMES) return 0;
    unsigned v=8+n+(n&1u), size=v+(a->sound?8+PCM:0);
    if(n&1u) p[n+8]=0;
    tag(p,"00dc"); le(p+4,n);
    unsigned stride=a->sound?32:16;
    Byte *e=a->idx+8+stride*a->frames;
    entry(e,"00dc",4+a->media,n);
    if(a->sound) {
        tag(p+v,"01wb"); le(p+v+4,PCM);
        entry(e+16,"01wb",4+a->media+v,PCM);
    }
    a->frames++; a->media+=size;
    le(a->idx+4,stride*a->frames);
    if(n>a->peak) a->peak=n;
    if(audio_present && a->sound) a->have_audio=1;
    return size;
}
void avi_header(const Avi *a,Byte *p) {
    unsigned frames=a->frames, idx=frames*(a->sound?32:16);
    for(unsigned i=0;i<HEAD;i++) p[i]=0;
    tag(p,"RIFF"); le(p+4,HEAD+a->media+idx); tag(p+8,"AVI ");
    tag(p+12,"LIST"); le(p+16,292); tag(p+20,"hdrl");
    tag(p+24,"avih"); le(p+28,56);
    le(p+32,1000000/FPS); le(p+36,(a->peak+10+(a->sound?8+PCM:0))*FPS);
    le(p+44,a->sound?0x110:0x10); le(p+48,frames); le(p+56,1+a->sound);
    le(p+60,a->sound&&a->peak<PCM?PCM:a->peak); le(p+64,a->width); le(p+68,a->height);
    tag(p+88,"LIST"); le(p+92,116); tag(p+96,"strl");
    tag(p+100,"strh"); le(p+104,56); tag(p+108,"vids"); tag(p+112,"MJPG");
    le(p+128,1); le(p+132,FPS); le(p+140,frames); le(p+144,a->peak);
    le(p+148,~0u); le(p+160,a->width|(a->height<<16));
    tag(p+164,"strf"); le(p+168,40); le(p+172,40); le(p+176,a->width);
    le(p+180,a->height); le(p+184,1|(24<<16));
    tag(p+188,"MJPG"); le(p+192,((a->width*3+3)&~3u)*a->height);
    tag(p+312,"LIST"); le(p+316,4+a->media); tag(p+320,"movi");
    if(!a->sound) { tag(p+212,"JUNK"); le(p+216,92); return; }
    tag(p+212,"LIST"); le(p+216,92); tag(p+220,"strl");
    tag(p+224,"strh"); le(p+228,56); tag(p+232,"auds");
    le(p+252,1); le(p+256,RATE); le(p+264,frames*SAMPLES);
    le(p+268,PCM); le(p+272,~0u); le(p+276,4);
    tag(p+288,"strf"); le(p+292,16); le(p+296,1|(2<<16));
    le(p+300,RATE); le(p+304,RATE*4); le(p+308,4|(16<<16));
}

