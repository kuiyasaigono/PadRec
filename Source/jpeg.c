/* SPDX-License-Identifier: GPL-3.0-or-later
 * Integer baseline JFIF encoder. One 16x8 MCU at a time, 4:2:2 with
 * full chroma height, Annex K example Huffman tables.
 * No libraries, dynamic allocation, unaligned reads or endian assumptions.
 */
#include "jpeg.h"
#include "avi.h"

typedef unsigned char u8;
_Static_assert(WIDTH > 0 && WIDTH_LITE > 0 && HEIGHT%8==0 && HEIGHT_LITE%8==0,
               "Need complete MCU rows");

/* Maps scan order to natural order. */
static const u8 zig[64]={
     0, 1, 8,16, 9, 2, 3,10,17,24,32,25,18,11, 4, 5,
    12,19,26,33,40,48,41,34,27,20,13, 6, 7,14,21,28,
    35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,
    58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63
};
static const u8 qbase[2][64]={
    {16,11,10,16,24,40,51,61, 12,12,14,19,26,58,60,55,
     14,13,16,24,40,57,69,56, 14,17,22,29,51,87,80,62,
     18,22,37,56,68,109,103,77, 24,35,55,64,81,104,113,92,
     49,64,78,87,103,121,120,101, 72,92,95,98,112,100,103,99},
    {17,18,24,47,99,99,99,99, 18,21,26,66,99,99,99,99,
     24,26,56,99,99,99,99,99, 47,66,99,99,99,99,99,99,
     99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99,
     99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99}
};
/* Number of codes of lengths 1..16 for DC-Y, AC-Y, DC-C, AC-C. */
static const u8 counts[4][16]={
    {0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0},
    {0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,125},
    {0,3,1,1,1,1,1,1,1,1,1,0,0,0,0,0},
    {0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,119}
};
static const u8 ac[2][162]={
    {
    0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,0x31,0x41,0x06,0x13,0x51,0x61,0x07,
    0x22,0x71,0x14,0x32,0x81,0x91,0xa1,0x08,0x23,0x42,0xb1,0xc1,0x15,0x52,0xd1,0xf0,
    0x24,0x33,0x62,0x72,0x82,0x09,0x0a,0x16,0x17,0x18,0x19,0x1a,0x25,0x26,0x27,0x28,
    0x29,0x2a,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,
    0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,
    0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x83,0x84,0x85,0x86,0x87,0x88,0x89,
    0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,
    0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,
    0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xe1,0xe2,
    0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa},
    {
    0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,0x06,0x12,0x41,0x51,0x07,0x61,0x71,
    0x13,0x22,0x32,0x81,0x08,0x14,0x42,0x91,0xa1,0xb1,0xc1,0x09,0x23,0x33,0x52,0xf0,
    0x15,0x62,0x72,0xd1,0x0a,0x16,0x24,0x34,0xe1,0x25,0xf1,0x17,0x18,0x19,0x1a,0x26,
    0x27,0x28,0x29,0x2a,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,
    0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,
    0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x82,0x83,0x84,0x85,0x86,0x87,
    0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,
    0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,
    0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,
    0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa}
};

typedef struct { unsigned short code, n; } Code;
typedef struct { u8 *out; unsigned cap, pos, bits, n; } Sink;
static Code ht[4][256];
static unsigned recip[2][64];

static inline void byte(Sink *s, unsigned b){
    if (s->pos<s->cap) s->out[s->pos]=(u8)b;
    ++s->pos;
}
static void word(Sink *s, unsigned w){ byte(s,w>>8); byte(s,w); }
static inline void push(Sink *s, unsigned v, unsigned n){
    s->bits=(s->bits<<n)|v;
    s->n+=n;
    while(s->n>=8){
        s->n-=8;
        unsigned b=(s->bits>>s->n)&255;
        byte(s,b);
        if(b==255) byte(s,0);
    }
}
static inline void huff(Sink *s, Code c){ push(s,c.code,c.n); }
static void header(Sink *s,unsigned width,unsigned height,unsigned yscale,unsigned cscale){
    static const u8 jfif[]={0xff,0xd8,0xff,0xe0,0,16,'J','F','I','F',0,1,1,0,0,1,0,1,0,0};
    for(unsigned i=0;i<sizeof jfif;i++) byte(s,jfif[i]);
    word(s,0xffdb); word(s,132);
    for(unsigned t=0;t<2;t++){
        byte(s,t);
        for(unsigned i=0;i<64;i++){
            unsigned q=(qbase[t][zig[i]]*(t?cscale:yscale)+50)/100;
            byte(s,q);
            recip[t][i]=((1u<<20)+q-1)/q;
        }
    }
    word(s,0xffc0); word(s,17); byte(s,8); word(s,height); word(s,width); byte(s,3);
    byte(s,1); word(s,0x2100); byte(s,2); word(s,0x1101); byte(s,3); word(s,0x1101);
    word(s,0xffc4); word(s,418);
    for(unsigned t=0;t<4;t++){
        byte(s,((t&1)<<4)|(t>>1));
        for(unsigned i=0;i<16;i++) byte(s,counts[t][i]);
        unsigned code=0,k=0;
        for(unsigned i=0;i<16;i++){
            for(unsigned j=0;j<counts[t][i];j++,k++){
                unsigned symbol=(t&1)?ac[t>>1][k]:k;
                byte(s,symbol);
                ht[t][symbol].code=(unsigned short)code++;
                ht[t][symbol].n=(unsigned short)(i+1);
            }
            code<<=1;
        }
    }
    word(s,0xffda); word(s,12); byte(s,3);
    word(s,0x0100); word(s,0x0211); word(s,0x0311); byte(s,0); byte(s,63); byte(s,0);
}

/* Pairwise sums share the even coefficients. The coefficients are cosines
 * in Q14. Each pass transposes, so every input to the next pass is a row.
 * 12 + 18 shift bits remove both Q14 factors and the 1/4 DCT scale. */
static inline void fdct(const int *x, int *y, int shift){
    int a=x[0]+x[7], b=x[1]+x[6], c=x[2]+x[5], d=x[3]+x[4];
    int u=x[0]-x[7], v=x[1]-x[6], w=x[2]-x[5], z=x[3]-x[4];
    int r=1<<(shift-1);
    y[0] =((a+b+c+d)*11585+r)>>shift;
    y[8] =(u*16069+v*13623+w*9102+z*3196+r)>>shift;
    y[16]=((a-d)*15137+(b-c)*6270+r)>>shift;
    y[24]=(u*13623-v*3196-w*16069-z*9102+r)>>shift;
    y[32]=((a-b-c+d)*11585+r)>>shift;
    y[40]=(u*9102-v*16069+w*3196+z*13623+r)>>shift;
    y[48]=((a-d)*6270-(b-c)*15137+r)>>shift;
    y[56]=(u*3196-v*9102+w*13623-z*16069+r)>>shift;
}
static inline int quant(int v, unsigned inv){
    unsigned a=(unsigned)(v<0?-v:v);
    int q=(int)((a*inv+(1u<<19))>>20);
    return v<0?-q:q;
}
static inline void symbol(Sink *s,const Code *table,unsigned run,int v){
    unsigned a=(unsigned)(v<0?-v:v);
    unsigned n=a?32u-(unsigned)__builtin_clz(a):0;
    huff(s,table[(run<<4)+n]);
    if(n) push(s,v<0?((1u<<n)-1-a):a,n);
}
static void block(Sink *s,int *input,unsigned t,int *last){
    /* A constant tile has just the DC coefficient. Skip both DCT passes,
       particularly useful for maps, menus and letterboxed scenes. */
    int i=1;
    while(i<64 && input[i]==input[0]) ++i;
    if(i==64) {
        int dc=quant(input[0]*8,recip[t][0]);
        symbol(s,ht[t*2],0,dc-*last);
        *last=dc;
        huff(s,ht[t*2+1][0]);
        return;
    }
    int tmp[64];
    for(int i=0;i<8;i++) fdct(input+i*8,tmp+i,12);
    for(int i=0;i<8;i++) fdct(tmp+i*8,input+i,18);
    const unsigned *inv=recip[t];
    const Code *at=ht[t*2+1];
    int dc=quant(input[0],inv[0]);
    symbol(s,ht[2*t],0,dc-*last);
    *last=dc;
    unsigned run=0;
    for(unsigned i=1;i<64;i++){
        int q=quant(input[zig[i]],inv[i]);
        if(!q){ ++run; continue; }
        while(run>=16){ huff(s,at[0xf0]); run-=16; }
        symbol(s,at,run,q);
        run=0;
    }
    if(run) huff(s,at[0]);
}

static inline int luma(const u8 *p){
    return ((77*p[0]+150*p[1]+29*p[2]+128)>>8)-128;
}
/* Only the last MCU column can be incomplete. Never read bytes past the
 * source row, including the final row. SOF0 retains the exact dimensions. */
static void extend_edge(u8 *edge,const u8 *src,unsigned stride,unsigned valid){
    for(unsigned j=0;j<8;j++){
        const u8 *row=src+j*stride;
        for(unsigned i=0;i<16;i++){
            const u8 *p=row+4*(i<valid?i:valid-1);
            for(unsigned c=0;c<4;c++) edge[4*i+c]=p[c];
        }
        edge+=64;
    }
}
static unsigned encode(const u8 *rgba,u8 *out,unsigned capacity,unsigned width,
                       unsigned height,unsigned yscale,unsigned cscale){
    Sink s={out,capacity,0,0,0};
    int lastY=0,lastCb=0,lastCr=0;
    int y[64],cb[64],cr[64];
    u8 edge[8*64];
    header(&s,width,height,yscale,cscale);
    for(unsigned my=0;my<height;my+=8) for(unsigned mx=0;mx<width;mx+=16){
        unsigned stride=width*4;
        const u8 *m=rgba+stride*my+mx*4;
        if(width-mx<16){
            extend_edge(edge,m,stride,width-mx);
            stride=64;
            m=edge;
        }
        for(unsigned k=0;k<2;k++){
            const u8 *org=m+k*32;
            for(unsigned j=0;j<8;j++) for(unsigned i=0;i<4;i++){
                const u8 *p=org+j*stride+i*8;
                int r=p[0]+p[4],g=p[1]+p[5],b=p[2]+p[6];
                y[j*8+i*2]=luma(p);
                y[j*8+i*2+1]=luma(p+4);
                /* Horizontal pair average. No mixing between rows. */
                cb[j*8+k*4+i]=(-43*r-85*g+128*b+256)>>9;
                cr[j*8+k*4+i]=(128*r-107*g-21*b+256)>>9;
            }
            block(&s,y,0,&lastY);
        }
        block(&s,cb,1,&lastCb);
        block(&s,cr,1,&lastCr);
        if(s.pos>=capacity) return 0;
    }
    if(s.n) push(&s,(1u<<(8-s.n))-1,8-s.n);
    word(&s,0xffd9);
    return s.pos<=capacity?s.pos:0;
}
unsigned encode_jpeg(const u8 *rgba,u8 *out,unsigned capacity){
    if(!rgba || !out || capacity<610) return 0;
    unsigned n=encode(rgba,out,capacity,WIDTH,HEIGHT,30,24); /* Y85, C88 */
    /* Rare high-entropy frames can exceed the fixed AVI packet budget.
       Retry at Q60, then Q30, without changing sampling or dimensions. */
    if(!n && capacity==MAXJPEG) n=encode(rgba,out,capacity,WIDTH,HEIGHT,80,80);
    if(!n && capacity==MAXJPEG) n=encode(rgba,out,capacity,WIDTH,HEIGHT,166,166);
    return n;
}
unsigned encode_jpeg_lite(const u8 *rgba,u8 *out,unsigned capacity){
    if(!rgba || !out || capacity<610) return 0;
    return encode(rgba,out,capacity,WIDTH_LITE,HEIGHT_LITE,50,50); /* Q75 */
}
