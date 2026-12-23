/* SPDX-License-Identifier: GPL-3.0-or-later
 * Full simulated recorder -> AVI for padded 2D, layered, mip and AA views.
 * Feed different pixels to every other slice and to the mip base level.
 */
typedef struct { unsigned fmt; uint64_t red,green; } Layout;
static const Layout layouts[]={
    {8,31,63u<<5},{10,31,31u<<5},{11,15,15u<<4},{12,31u<<11,31u<<6},
    {25,1023,1023u<<10},{26,255,255u<<8},{27,1023u<<22,1023u<<12},
    {31,65535,65535u<<16},{0x11a,255,255u<<8},{0x419,1023,1023u<<10},
    {0x41a,255,255u<<8},{0x816,15u<<6,15u<<17},{0x820,0x3c00,0x3c00u<<16}
};
static void check_bad(GX2ColorBuffer cb,unsigned reason) {
    assert(video_begin());
    int old=pixels;
    video_request(); rec_scan(&cb,4);
    assert(!video_ready() && LOAD(problem)==reason && old==pixels);
    assert(video_close() && video_details() && !outstanding);
}
static void check_descriptors(void) {
    GX2ColorBuffer v={0};
    v.surface=(GX2Surface){854,480,1,896,1,1,26,0,3,1,sizeof frame,64,frame};
    GX2ColorBuffer c=v;
    c.viewMip=1; check_bad(c,MIP);
    c=v; c.surface.dim=5; c.surface.depth=2; c.viewFirstSlice=2; check_bad(c,SLICE);
    c=v; c.surface.image=0; check_bad(c,NOIMAGE);
    c=v; c.surface.dim=3; check_bad(c,DIM);
    c=v; c.surface.aa=4; check_bad(c,AA);
    c=v; c.surface.format=0x31; check_bad(c,FORMAT);
    c=v; c.surface.pitch=6; check_bad(c,LAYOUT);
    c=v; c.surface.width=4096; check_bad(c,SIZE);
    c=v; c.surface.dim=7; c.surface.depth=2; c.viewNumSlices=2; c.surface.aa=1; check_bad(c,SLICE);
    c=v; c.viewMip=32; c.surface.mipLevels=64; check_bad(c,MIP);
}
/* Confirm all visible RGBX bytes survive until JPEG in HQ mode. The
   synthetic ramp and white row padding make pitch/crop errors obvious. */
static void check_sampling(void) {
    GX2ColorBuffer v={0};
    v.surface=(GX2Surface){854,480,1,896,1,1,26,0,3,1,sizeof frame,64,frame};
    memset(frame,0xff,sizeof frame);
    for(unsigned y=0;y<480;y++) for(unsigned x=0;x<854;x++) {
        unsigned char *p=frame+4*(896*y+x);
        p[0]=(unsigned char)x; p[1]=(unsigned char)y;
        p[2]=(unsigned char)((x^y)&1?255:0); p[3]=0;
    }
    unsigned char *out=malloc(WIDTH*HEIGHT*4+64);
    assert(out && video_begin());
    memset(out,0x66,WIDTH*HEIGHT*4+64);
    video_request(); rec_scan(&v,4);
    assert(video_fetch(out)==1);
    for(unsigned y=0;y<480;y++)
        assert(!memcmp(out+y*854*4, frame+y*896*4,854*4));
    for(unsigned k=0;k<64;k++) assert(out[WIDTH*HEIGHT*4+k]==0x66);
    memset(out,0x77,WIDTH_LITE*HEIGHT_LITE*4+64);
    video_request(); rec_scan(&v,4);
    assert(video_fetch_lite(out)==1);
    for(unsigned y=0;y<HEIGHT_LITE;y++) for(unsigned x=0;x<WIDTH_LITE;x++) {
        double sx=(x+0.5)*854.0/WIDTH_LITE-0.5,sy=(y+0.5)*480.0/HEIGHT_LITE-0.5;
        unsigned ix=(unsigned)sx,iy=(unsigned)sy;
        double dx=sx-ix,dy=sy-iy;
        const unsigned char *p=frame+4*(iy*896+ix);
        for(unsigned k=0;k<3;k++) {
            double u=p[k]*(1-dx)+p[k+4]*dx;
            double w=p[k+896*4]*(1-dx)+p[k+896*4+4]*dx;
            int ref=(int)(u*(1-dy)+w*dy+0.5);
            assert(abs(ref-out[4*(y*WIDTH_LITE+x)+k])<=1);
        }
    }
    for(unsigned k=0;k<64;k++) assert(out[WIDTH_LITE*HEIGHT_LITE*4+k]==0x77);
    assert(video_close() && !outstanding);
    free(out);
    puts("854x480 all source pixels and pitch; 512x288 bilinear reference and guards OK");
}
int main(void) {
    original_rec_scan=fake_scan; original_input=fake_input;
    original_dma1=fake_dma; original_dma2=fake_dma;
    for(unsigned r=0;r<=0x200;r+=0x100) {
        assert(classify_title(0x0005001010040000ULL+r)==WII_MENU);
        assert(classify_title(0x000500101004a000ULL+r)==MII_MAKER);
    }
    assert(!classify_title(0x0005001010040300ULL));
    assert(!classify_title(0x000500101004e000ULL));
    assert(!classify_title(0x0005003010000000ULL));
    assert(!classify_title(0x0005000013374842ULL));
    assert(classify_title(0x0005000212340000ULL)==GAME_TITLE);
    check_descriptors(); check_sampling();
    for(unsigned j=0;j<sizeof layouts/sizeof *layouts;j++) {
        const Layout *l=layouts+j;
        unsigned region=(j/3%3)*256;
        title_id=j%3==0?0x0005001010040000ULL+region:
                 j%3==1?0x000500101004a000ULL+region:0x0005000012340000ULL;
        start(); assert(created && !LOAD(wanted) && LOAD(sound));
        if(j&1) press(VPAD_BUTTON_MINUS);
        unsigned w=(j%2)?854:640,h=(j%2)?480:360;
        unsigned p=(w+63)&~63u;
        unsigned bpp=pixel_bytes(l->fmt), bytes=p*h*bpp;
        unsigned level=(j%4==2), slice=(j%4!=0), aa=(j%4==3);
        unsigned layers=slice+1;
        unsigned char *base=calloc(layers,level?bytes*4:bytes);
        unsigned char *mips=level?calloc(layers,bytes):0;
        assert(base && (!level || mips));
        unsigned char *q=(level?mips:base)+bytes*slice;
        for(unsigned y=0;y<h;y++) for(unsigned x=0;x<p;x++) {
            uint64_t val=x>=w?~(uint64_t)0:((x<w/2?l->red:0)|(y>=h/2?l->green:0));
            for(unsigned i=0;i<bpp;i++) q[(y*p+x)*bpp+i]=(unsigned char)(val>>(8*i));
        }
        fixture=(GX2ColorBuffer){0};
        GX2Surface *s=&fixture.surface;
        s->width=w<<level; s->height=h<<level; s->pitch=level?((2*w+63)&~63u):p;
        s->dim=aa?7:(slice?5:1); s->depth=slice?2:0;
        s->image=base; s->imageSize=layers*(level?bytes*4:bytes);
        s->format=l->fmt; s->aa=aa; s->tileMode=1;
        s->mipLevels=level+1; s->mipmaps=mips; s->mipmapSize=level?bytes*layers:0;
        fixture.viewFirstSlice=slice; fixture.viewMip=level; fixture.viewNumSlices=1;
        simulate(0,0,1230,-1);
        assert(!LOAD(wanted) && !outstanding);
        quit(); assert(!created);
        free(mips); free(base);
    }
    puts("Menu, Mii Maker, game, 10 invalid descriptors, mip/slice and MSAA selections OK");
    return 0;
}
