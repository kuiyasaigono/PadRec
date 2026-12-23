/* SPDX-License-Identifier: GPL-3.0-or-later
 * Simulate the WUPS lifecycle, including pre-title callbacks, persisted
 * handles, no overlay, notification errors, and native/fallback routing.
 */
static ComboOptions registered[4];
static int adds, removes, manager, duplicate, retries, visible_at, fail_notifications;
static int messages,events[16],first_notify;
static int add_combo(void *owner,const ComboOptions *o,ComboHandle *h,unsigned *s) {
    assert(owner==&manager && o->event==3 && o->controllers==1 && !o->hold_ms);
    assert(o->keys==0x98 || o->keys==0x94 || o->keys==0x290 || o->keys==0x190);
    unsigned k=o->keys==0x98?0:(o->keys==0x94?1:(o->keys==0x290?2:3));
    registered[k]=*o; h->value=&registered[k]; *s=duplicate==(int)k+1?2:1;
    adds++; return 0;
}
static int remove_combo(void *owner,ComboHandle handle) {
    assert(owner==&manager && handle.value);
    removes++; return 0;
}
static void fire(unsigned n,unsigned device) {
    ComboOptions *o=&registered[n]; assert(o->callback);
    o->callback(device,(ComboHandle){o},o->context);
}
static int display(unsigned char *v) { *v=tick>=visible_at; return 0; }
static int deliver(const char *m,int type,float secs,float wait,Color f,Color bg,void (*cb)(void*,void*),void *u) {
    assert(!type && secs>0 && !wait && !cb && !u);
    if(!first_notify) first_notify=tick;
    if(fail_notifications) { ++retries; return -18; }
    assert(messages<16);
    events[messages++]=strstr(m,"starting")?1:strstr(m,"REC + audio")?2:strstr(m,"AVI saved")?3:0;
    return 0;
}
static void lifecycle(void) {
    ComboAPI api={1,&manager,add_combo,remove_combo,{0}};
    assert(!init_combos(api)); setup_combos(); setup_combos();
}
static void fresh(void) {
    tick=nextaudio=nextpic=until=nextkey=0; problem_mode=0;
    start(); assert(created);
    notify=deliver; overlay=display;
}
int main(void) {
    original_rec_scan=fake_scan; original_input=fake_input;
    original_dma1=fake_dma; original_dma2=fake_dma;
    ComboAPI bad={9,&manager,add_combo,remove_combo,{0}};
    assert(!init_combos(bad)); setup_combos(); assert(!adds);
    lifecycle(); assert(adds==4 && !combo_conflict());
    fire(0,1); assert(!LOAD(wanted));
    title_id=0x0005001012345678ULL; start(); assert(!created);
    title_id=0x0005000012345678ULL;
    fresh(); visible_at=4600; simulated_exit=10000;
    run(0,0); assert(first_notify>=4600 && first_notify<5050 && messages==1);
    assert(client<0 && !outstanding); quit();
    fresh(); fail_notifications=1; simulated_exit=15000;
    run(0,0); assert(retries==3 && !outstanding); quit();
    fresh(); fail_notifications=0; visible_at=0;
    lost(); fire(0,1); gained(); fire(0,2); assert(!LOAD(wanted));
    fire(1,1); press(VPAD_BUTTON_MINUS); assert(!LOAD(sound));
    simulated_exit=500; run(0,0); quit();
    fresh(); assert(!LOAD(tone_level)); fire(3,1); press(VPAD_BUTTON_DOWN);
    assert(LOAD(tone_level)==TONE_SRGB);
    simulated_exit=500; run(0,0); quit();
    fresh(); assert(!LOAD(lite) && !LOAD(tone_level));
    fire(2,1); press(VPAD_BUTTON_UP); assert(LOAD(lite));
    simulated_exit=500; run(0,0); quit();
    fresh(); assert(!LOAD(lite)); fire(0,1); press(VPAD_BUTTON_PLUS);
    fire(2,1); assert(!LOAD(lite));
    assert(LOAD(wanted) && LOAD(sound)); until=1500; simulated_exit=2000;
    int prev=messages;
    run(0,0); assert(!LOAD(wanted) && messages==prev+3 && !outstanding);
    assert(events[prev]==1 && events[prev+1]==2 && events[prev+2]==3);
    quit(); assert(!removes && adds==4);
    fresh(); problem_mode=7; fire(0,1); simulated_exit=400; run(0,0);
    assert(!LOAD(wanted) && !outstanding); deinit(); assert(removes==4);
    duplicate=1; lifecycle(); fresh(); assert(combo_conflict());
    fire(0,1); press(VPAD_BUTTON_PLUS); assert(!LOAD(wanted));
    fire(1,1); assert(!LOAD(sound)); deinit(); assert(removes==8 && !combo_started);
    duplicate=3; lifecycle(); fresh(); assert(combo_conflict());
    fire(2,1); press(VPAD_BUTTON_UP); assert(!LOAD(lite));
    fire(0,1); assert(LOAD(wanted)); fire(0,1); assert(!LOAD(wanted));
    deinit(); assert(removes==12);
    duplicate=4; lifecycle(); fresh(); assert(combo_conflict());
    fire(3,1); press(VPAD_BUTTON_DOWN); assert(!LOAD(tone_level));
    fire(0,1); assert(LOAD(wanted)); fire(0,1);
    deinit(); assert(removes==16);
    assert(!sd_probe("append test\ninvalid"));
    problem_mode=7; assert(!sd_begin());
    sd_end(); assert(!outstanding);
    puts("Game startup and WUPS native route tested without reading a live device");
    return 0;
}
