/* SPDX-License-Identifier: GPL-3.0-or-later
 * Apply the selected display curve only to the recording worker's copy.
 * The format sets the packing, not the user's intended transfer function.
 * Preserve fine shadow levels before the final 8-bit conversion. */
#pragma once
#include "pixels.h"
#include "tone_lut.h"
static inline unsigned float_q12(unsigned v,unsigned bits) {
    unsigned e=(v>>bits)&31u, one=1u<<bits, m=v&(one-1u);
    if(!e || (e==31 && m)) return 0;
    if(e>=15) return 4096;
    unsigned bias=bits+3;
    if(e>=bias) return (one+m)<<(e-bias);
    unsigned s=bias-e;
    return (one+m+(1u<<(s-1)))>>s;
}
static inline void tone_pixel(unsigned fmt,const unsigned char *p,unsigned char *dst,unsigned mode) {
    if(mode!=TONE_SRGB && mode!=TONE_SOFT) { unpack(fmt,p,dst); return; }
    unsigned i=mode-1;
    const unsigned char *t=tone12[i];
    unsigned v;
    dst[3]=255;
    switch(fmt) {
        case C_RGB10: case C_SRGB10: case C_BGR10: {
            const unsigned char *table=tone10[i];
            v=little16(p)|(little16(p+2)<<16);
            if(fmt==C_BGR10) {
                dst[0]=table[v>>22]; dst[1]=table[(v>>12)&1023]; dst[2]=table[(v>>2)&1023];
            } else {
                dst[0]=table[v&1023]; dst[1]=table[(v>>10)&1023]; dst[2]=table[(v>>20)&1023];
            }
            return;
        }
        case C_RGBA16:
            for(unsigned c=0;c<3;c++) dst[c]=t[(little16(p+c*2)*4096u+32767u)/65535u];
            return;
        case C_RGBA16F:
            for(unsigned c=0;c<3;c++) {
                v=little16(p+c*2);
                dst[c]=(v&0x8000u)?0:t[float_q12(v,10)];
            }
            return;
        case C_R11G11B10F:
            v=little16(p)|(little16(p+2)<<16);
            dst[0]=t[float_q12(v,6)];
            dst[1]=t[float_q12(v>>11,6)];
            dst[2]=t[float_q12(v>>22,5)];
            return;
        default:
            unpack(fmt,p,dst);
            for(unsigned c=0;c<3;c++) dst[c]=tone8[i][dst[c]];
    }
}

