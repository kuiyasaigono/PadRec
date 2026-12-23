/* SPDX-License-Identifier: GPL-3.0-or-later
 * GX2 linear surface storage is byte-addressed. Decode packed words as
 * little endian even on Espresso. Integer-only, alpha-independent conversion.
 * See WUT gx2/enum.h and LatteTextureGL.cpp's OpenGL input formats.
 */
#pragma once
#include <stdint.h>
enum {
    C_565=0x008, C_5551=0x00a, C_4444=0x00b, C_1555=0x00c,
    C_RGB10=0x019, C_RGBA8=0x01a, C_BGR10=0x01b, C_RGBA16=0x01f,
    C_UINT8=0x11a, C_SRGB10=0x419, C_SRGB8=0x41a,
    C_R11G11B10F=0x816, C_RGBA16F=0x820
};
static unsigned pixel_bytes(unsigned fmt) {
    switch(fmt) {
        case C_565: case C_5551: case C_4444: case C_1555: return 2;
        case C_RGB10: case C_RGBA8: case C_BGR10: case C_UINT8:
        case C_SRGB10: case C_SRGB8: case C_R11G11B10F: return 4;
        case C_RGBA16: case C_RGBA16F: return 8;
        default: return 0;
    }
}
static inline unsigned little16(const unsigned char *p) {
    return (unsigned)p[0] | ((unsigned)p[1]<<8);
}
static inline unsigned normalized(unsigned x,unsigned mask) {
    return ((x&mask)*255u+(mask>>1))/mask;
}
/* For both half float and unsigned 11/10-bit floats the exponent is
 * five bits, bias 15. Values below 2^-9 round to zero even at full scale. */
static inline unsigned float_channel(unsigned v,unsigned bits) {
    unsigned exp=(v>>bits)&31u, one=1u<<bits, m=v&(one-1);
    if(exp<6 || (exp==31 && m)) return 0;
    if(exp>=15) return 255;
    unsigned shift=15+bits-exp;
    return ((one+m)*255u+(1u<<(shift-1)))>>shift;
}
static void unpack(unsigned fmt,const unsigned char *p,unsigned char *out) {
    unsigned v;
    out[3]=255;
    switch(fmt) {
        case C_RGBA8: case C_SRGB8: case C_UINT8:
            out[0]=p[0]; out[1]=p[1]; out[2]=p[2]; return;
        case C_565:
            v=little16(p);
            out[0]=normalized(v,31); out[1]=normalized(v>>5,63); out[2]=normalized(v>>11,31); return;
        case C_5551:
            v=little16(p);
            out[0]=normalized(v,31); out[1]=normalized(v>>5,31); out[2]=normalized(v>>10,31); return;
        case C_4444:
            v=little16(p);
            out[0]=normalized(v,15); out[1]=normalized(v>>4,15); out[2]=normalized(v>>8,15); return;
        case C_1555:
            v=little16(p);
            out[0]=normalized(v>>11,31); out[1]=normalized(v>>6,31); out[2]=normalized(v>>1,31); return;
        case C_RGB10: case C_SRGB10:
            v=little16(p)|(little16(p+2)<<16);
            out[0]=normalized(v,1023); out[1]=normalized(v>>10,1023); out[2]=normalized(v>>20,1023); return;
        case C_BGR10:
            v=little16(p)|(little16(p+2)<<16);
            out[0]=normalized(v>>22,1023); out[1]=normalized(v>>12,1023); out[2]=normalized(v>>2,1023); return;
        case C_RGBA16:
            for(unsigned k=0;k<3;k++) out[k]=normalized(little16(p+2*k),65535);
            return;
        case C_RGBA16F:
            for(unsigned k=0;k<3;k++) {
                v=little16(p+2*k);
                out[k]=(v&0x8000u)?0:float_channel(v,10);
            }
            return;
        case C_R11G11B10F:
            v=little16(p)|(little16(p+2)<<16);
            out[0]=float_channel(v,6); out[1]=float_channel(v>>11,6); out[2]=float_channel(v>>22,5);
            return;
        default: out[0]=out[1]=out[2]=0;
    }
}

