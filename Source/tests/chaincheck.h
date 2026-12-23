/* SPDX-License-Identifier: GPL-3.0-or-later
 * Deterministic title transitions with the actual worker, SD writer and
 * legacy VPAD route. Test files share a frozen wall clock on purpose. */
static const uint64_t game_id=0x0005000010162b00ULL;
static const uint64_t menu_id=0x0005001010040000ULL;
static const uint64_t mii_id=0x000500101004a100ULL;
static void idle_key(void) { VPADStatus idle={0}; input(0,&idle,1,0); }
static void begin_title(uint64_t id) {
    title_id=id;
    tick=nextpic=nextaudio=nextkey=until=simulated_exit=0;
    lose_at=instant_return=reject_final_rename=problem_mode=0;
    start(); start();
    assert(created && !LOAD(exit_flag) && LOAD(foreground) && !video_seen());
}
static void closed(void) {
    assert(!opened && client<0 && !outstanding && !LOAD(accepting));
    assert(!LOAD(capture_audio) && !LOAD(state));
}
static void end_title(unsigned expect) {
    quit(); quit(); /* both exit request and end */
    closed();
    assert(!created && LOAD(exit_flag) && !LOAD(foreground));
    assert(LOAD(wanted)==expect);
}
static void pending_next(void) {
    begin_title(menu_id);
    assert(LOAD(wanted)==REC_OFF && LOAD(sound) && !LOAD(lite));
    press(VPAD_BUTTON_PLUS);
    assert(running());
    end_title(REC_PENDING); /* switching even before the first frame */
}
static void stays_off(void) {
    begin_title(game_id);
    assert(LOAD(wanted)==REC_OFF);
    int copies=pixels;
    OSSleepTicks(50); assert(video_seen() && !worker_ready() && copies==pixels);
    end_title(REC_OFF);
}
int main(void) {
    original_rec_scan=fake_scan; original_input=fake_input;
    original_dma1=fake_dma; original_dma2=fake_dma;

    /* A released title returns before even its first AVI is closed. The
       worker must still close that file and wait for a new DRC scan. */
    begin_title(menu_id);
    press(VPAD_BUTTON_PLUS); lose_at=1015; instant_return=1;
    until=2350; simulated_exit=2650;
    run(0,0); closed(); assert(!lose_at && until<0 && LOAD(wanted)==REC_OFF);
    end_title(REC_OFF); stays_off();

    /* Keep Lite and audio off through two title changes, reset gamma.
       Wait >4 seconds for first video but don't keep the old SD session. */
    begin_title(menu_id);
    press(VPAD_BUTTON_UP); press(VPAD_BUTTON_MINUS); press(VPAD_BUTTON_PLUS);
    lose_at=1215; record(); closed(); end_title(REC_PENDING);
    begin_title(game_id);
    assert(LOAD(lite) && !LOAD(sound) && LOAD(tone_level)==TONE_SRGB);
    press(VPAD_BUTTON_PLUS); /* stale held key must not cancel */
    assert(LOAD(wanted)==REC_PENDING);
    press(VPAD_BUTTON_UP); assert(LOAD(lite));
    nextpic=6200;
    assert(worker_ready() && tick>=6200 && tick<6300);
    lose_at=tick+1215; record(); closed(); end_title(REC_PENDING);
    begin_title(mii_id); idle_key();
    assert(LOAD(lite) && !LOAD(sound) && LOAD(tone_level)==TONE_OFF);
    assert(worker_ready()); until=tick+1215; record();
    closed(); end_title(REC_OFF); stays_off();

    /* Once a stop/cancel has won, delayed DRC or duplicate callbacks
       must never turn it back into a start. */
    pending_next(); begin_title(game_id); idle_key();
    nextpic=32000;
    assert(!worker_ready() && tick>=29500 && tick<=30100 && LOAD(wanted)==REC_OFF);
    nextpic=0; OSSleepTicks(50); assert(video_seen() && !worker_ready());
    end_title(REC_OFF); stays_off();
    pending_next(); begin_title(menu_id); idle_key();
    nextpic=5500; until=300;
    assert(!worker_ready() && tick<500 && !video_seen() && LOAD(wanted)==REC_OFF);
    end_title(REC_OFF); stays_off();

    /* Disallowed system titles, plugin unload, worker failure, and a
       record shortcut owned by another plugin all cancel the handoff. */
    pending_next(); title_id=0x0005001012345678ULL; start();
    assert(!created && !LOAD(wanted)); end_title(REC_OFF); stays_off();
    pending_next(); title_id=0x0005000013374842ULL; start();
    assert(!created && !LOAD(wanted)); end_title(REC_OFF); stays_off();
    pending_next(); deinit(); assert(!LOAD(wanted)); stays_off();
    pending_next(); fail_create=1; title_id=game_id; start(); fail_create=0;
    assert(!created && !LOAD(wanted)); stays_off();
    pending_next(); STORE(routes[KEY_RECORD],CONFLICT);
    begin_title(game_id); assert(!LOAD(wanted) && combo_conflict());
    press(VPAD_BUTTON_PLUS); assert(!LOAD(wanted));
    end_title(REC_OFF); STORE(routes[KEY_RECORD],LEGACY); stays_off();

    /* Probe succeeded but storage or DRC setup failed at resume time. */
    const int errors[]={4,18,7,8,11,14,3};
    for(unsigned i=0;i<sizeof errors/sizeof errors[0];i++) {
        pending_next(); begin_title(game_id); idle_key();
        assert(worker_ready());
        problem_mode=errors[i]; record(); closed();
        assert(!LOAD(wanted)); end_title(REC_OFF); stays_off();
    }

    /* A failed final rename takes priority over an immediate foreground
       return. Leave the sole .tmp for independent recovery validation. */
    begin_title(menu_id); press(VPAD_BUTTON_PLUS);
    lose_at=1215; instant_return=reject_final_rename=1;
    record(); closed(); assert(!lose_at && !LOAD(wanted));
    end_title(REC_OFF); stays_off();
    deinit();
    puts("Menu/game/Mii handoffs, delayed display, timeout, cancel, failures and teardown OK");
    return 0;
}
