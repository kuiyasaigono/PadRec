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
int main(void) {
    original_rec_scan=fake_scan; original_input=fake_input;
    original_dma1=fake_dma; original_dma2=fake_dma;
    memset(frame,0x7c,sizeof frame);
    title_id=0x0005001010040000ULL;
    start(); start(); assert(created && mock_thread!=NULL && title_kind==WII_MENU);
    drive(120); assert(!LOAD(wanted) && !pixels && !LOAD(capture_audio));
    press(VPAD_BUTTON_PLUS); drive(780);
    assert(LOAD(capture_audio) && LOAD(wanted) && pixels>=3);
    press(VPAD_BUTTON_MINUS); drive(650);
    assert(!LOAD(capture_audio) && LOAD(wanted) && !LOAD(sound));
    lost(); drive(240); assert(!LOAD(wanted) && !LOAD(accepting));
    gained(); VPADStatus idle={0}; input(0,&idle,1,0);
    press(VPAD_BUTTON_PLUS); drive(480); quit(); quit();
    assert(!created && !mock_thread && joins==1 && !LOAD(accepting) && !outstanding);
    title_id=0x0005000012345678ULL;
    start(); assert(title_kind==GAME_TITLE);
    int copies=pixels;
    drive(150); assert(!LOAD(wanted) && !LOAD(capture_audio) && pixels==copies);
    press(VPAD_BUTTON_PLUS); drive(470); quit();
    assert(!created && !mock_thread && joins==2 && !outstanding);
    puts("Threaded host: live mode change, focus loss, app exit, restart and join OK");
    return 0;
}

