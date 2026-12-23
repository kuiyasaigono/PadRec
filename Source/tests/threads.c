/* SPDX-License-Identifier: GPL-3.0-or-later */
static void drive(int duration) {
    short pcm[288]={0x1234,-234};
    GX2ColorBuffer cb={0};
    cb.surface=(GX2Surface){854,480,1,896,1,1,26,0,3,1,sizeof frame,64,frame};
    OSTime now=stamp(),stop=now+duration,pic=now,audio=now;
    while((now=stamp())<stop) {
        if(now>=pic) { rec_scan(&cb,4); pic+=33; }
        while(now>=audio) { dma2(pcm,576); audio+=3; }
        Sleep(1);
    }
}
/* Require fresh GPU copies, rather than just observing the requested state. */
static void wait_live(unsigned audio) {
    const int before=pixels;
    const OSTime deadline=stamp()+6000;
    do {
        drive(60);
        assert(stamp()<deadline);
    } while(pixels<before+4 || !LOAD(accepting) || LOAD(capture_audio)!=audio);
    drive(220);
    assert(LOAD(accepting) && LOAD(capture_audio)==audio && LOAD(sound)==audio);
}
int main(void) {
    original_rec_scan=fake_scan; original_input=fake_input;
    original_dma1=fake_dma; original_dma2=fake_dma;
    memset(frame,0x7c,sizeof frame);
    title_id=0x0005001010040000ULL;
    start(); start(); assert(created && mock_thread!=NULL && title_kind==WII_MENU);
    drive(120); assert(!LOAD(wanted) && !pixels && !LOAD(capture_audio));
    press(VPAD_BUTTON_PLUS); wait_live(1);
    press(VPAD_BUTTON_MINUS); wait_live(0);
    lost(); drive(240); assert(!LOAD(capture_audio) && !LOAD(accepting));
    gained(); VPADStatus idle={0}; input(0,&idle,1,0);
    wait_live(0); /* foreground return, no start key */
    quit(); quit(); /* exit request and application end */
    assert(!created && !mock_thread && joins==1 && !LOAD(accepting) && !outstanding);

    title_id=0x0005000012345678ULL;
    start(); assert(title_kind==GAME_TITLE);
    input(0,&idle,1,0);
    wait_live(0); /* application change preserves silent mode */
    press(VPAD_BUTTON_MINUS); wait_live(1);
    lost(); quit(); quit();
    assert(!created && !mock_thread && joins==2 && !outstanding);

    title_id=0x0005001010040000ULL;
    start(); input(0,&idle,1,0);
    wait_live(1); /* game to menu */
    press(VPAD_BUTTON_PLUS); drive(300);
    assert(!LOAD(accepting) && !LOAD(capture_audio));
    quit(); assert(!created && !mock_thread && joins==3 && !outstanding);
    title_id=0x0005000012345678ULL;
    int copies=pixels;
    start(); input(0,&idle,1,0); drive(1000);
    assert(!LOAD(accepting) && !LOAD(capture_audio) && pixels==copies);
    deinit(); assert(!created && !mock_thread && joins==4 && !outstanding);
    puts("Threaded host: live audio changes, foreground return, menu/game transitions and manual stop OK");
    return 0;
}
