/* SPDX-License-Identifier: GPL-3.0-or-later */
static void check_curve(void) {
    unsigned char src[8]={0},dst[4];
    for(unsigned level=0;level<=2;level++) {
        for(unsigned x=0;x<1024;x++) {
            unsigned v=x|(x<<10)|(x<<20);
            for(unsigned j=0;j<4;j++) src[j]=(unsigned char)(v>>(8*j));
            tone_pixel(C_RGB10,src,dst,level);
            unsigned expected=level?tone10[level-1][x]:normalized(x,1023);
            assert(dst[0]==expected && dst[1]==expected && dst[2]==expected && dst[3]==255);
            for(unsigned j=0;j<4;j++) src[j]=(unsigned char)((v<<2)>>(8*j));
            tone_pixel(C_BGR10,src,dst,level);
            assert(dst[0]==expected && dst[1]==expected && dst[2]==expected);
        }
        for(unsigned x=0;x<256;x++) {
            memset(src,x,4);
            tone_pixel(C_RGBA8,src,dst,level);
            unsigned value=level?tone8[level-1][x]:x;
            assert(dst[0]==value && dst[1]==value && dst[2]==value);
        }
    }
    assert(tone10[0][1]==3 && tone8[0][0]==0 && tone8[0][255]==255);
    assert(tone8[0][18]==75 && tone8[0][128]==188 && tone8[1][128]==158);
    for(unsigned x=0;x<65536;x++) {
        src[0]=x; src[1]=x>>8;
        tone_pixel(C_RGBA16,src,dst,TONE_SRGB);
        assert(dst[0]==tone12[0][(x*4096u+32767)/65535u]);
        tone_pixel(C_RGBA16F,src,dst,TONE_SRGB);
        unsigned exp=(x>>10)&31, m=x&1023;
        double d=1+m/1024.0;
        if((x&32768) || !exp || (exp==31 && m)) d=0.0;
        else if(exp>=15) d=1.0;
        else for(unsigned i=exp;i<15;i++) d*=0.5;
        assert(dst[0]==tone12[0][(unsigned)(d*4096+0.5)]);
    }
    const unsigned formats[]={8,10,11,12,25,26,27,31,0x11a,0x419,0x41a,0x816,0x820};
    for(unsigned j=0;j<13;j++) {
        unsigned fmt=formats[j];
        for(unsigned i=0;i<512;i++) {
            for(unsigned k=0;k<8;k++) src[k]=(unsigned char)(i*(k+17)+k);
            unsigned char original[4];
            unpack(fmt,src,original);
            tone_pixel(fmt,src,dst,TONE_OFF);
            assert(!memcmp(original,dst,4));
        }
    }
}
int main(void) {
    original_rec_scan=fake_scan; original_input=fake_input;
    original_dma1=fake_dma; original_dma2=fake_dma;
    check_curve();
    const unsigned ids[]={0x10162b00,0x10176900,0x10176a00,0x1010eb00,0x1010ec00,0x1010ed00};
    for(unsigned i=0;i<6;i++) {
        assert(initial_tone(0x0005000000000000ULL|ids[i])==TONE_SRGB);
        assert(initial_tone(0x0005001000000000ULL|ids[i])==TONE_OFF);
    }
    for(unsigned i=0;i<5;i++) {
        const uint64_t titles[]={0x0005000010162b00ULL,0x000500001010eb00ULL,
                                 0x0005001010040000ULL,0x000500101004a000ULL,
                                 0x0005000012345678ULL};
        title_id=titles[i]; start();
        assert(created && LOAD(tone_level)==(i<2?TONE_SRGB:TONE_OFF));
        if(i==1) press(VPAD_BUTTON_UP);
        simulate(17,0,1990,-1);
        assert(!LOAD(wanted) && LOAD(tone_level)==(i<2?TONE_SRGB:TONE_OFF));
        quit(); assert(!outstanding);
    }
    puts("Recording gamma: 6 presets, live cycle, menu and Mii isolation, packed and float shadow levels OK");
    return 0;
}
