/* SPDX-License-Identifier: GPL-3.0-or-later
 * WUPS 0.9.1 combo v1. See include/wups/button_combo/defines.h and
 * libraries/libwups/button_combo.cpp. The manager belongs to this plugin.
 */
typedef struct { void *value; } ComboHandle;
typedef void (*ComboCB)(unsigned,ComboHandle,void *);
typedef struct {
    const char *label;
    ComboCB callback;
    void *context;
    unsigned event,controllers,keys,hold_ms;
} ComboOptions;
typedef int (*AddCombo)(void *,const ComboOptions *,ComboHandle *,unsigned *);
typedef int (*RemoveCombo)(void *,ComboHandle);
typedef struct {
    unsigned version;
    void *owner;
    AddCombo add;
    RemoveCombo remove;
    void (*unused[11])(void);
} ComboAPI;
#if UINTPTR_MAX == 0xffffffffu
_Static_assert(sizeof(ComboAPI)==60 && sizeof(ComboOptions)==28 &&
               offsetof(ComboOptions,keys)==20, "WUPS combo layout");
#endif
enum { PAD_ONE=1, PRESS_DOWN=3, KEY_RECORD=0, KEY_AUDIO=1, KEY_QUALITY=2, KEY_TONE=3, NKEYS=4,
       LEGACY=0, REGISTERED=1, CONFLICT=2 };
static ComboAPI combo_api;
static ComboHandle bindings[NKEYS];
static unsigned routes[NKEYS];
static int combo_started;
static int init_combos(ComboAPI args) {
    if(args.version<=1 && args.owner && args.add && args.remove) combo_api=args;
    return 0; /* unrecognized ABI leaves the VPAD path available */
}
static void dispatch_key(unsigned k) {
    if(LOAD(exit_flag) || !LOAD(foreground)) return;
    if(k==KEY_RECORD) {
        unsigned prev=LOAD(wanted);
        while(!claim(wanted,prev,prev==REC_OFF?REC_ON:REC_OFF)) {}
    }
    else if(k==KEY_AUDIO) {
        __atomic_fetch_xor(&sound,1u,__ATOMIC_ACQ_REL);
        STORE(report,1u);
    } else if(k==KEY_QUALITY && !LOAD(wanted)) {
        /* Dimensions are fixed for the duration of a recording. */
        __atomic_fetch_xor(&lite,1u,__ATOMIC_ACQ_REL);
        STORE(report,2u);
    } else if(k==KEY_TONE && title_kind==GAME_TITLE) {
        unsigned prev=LOAD(tone_level);
        while(!claim(tone_level,prev,prev==TONE_SOFT?TONE_OFF:prev+1u)) {}
        if(!LOAD(wanted)) STORE(report,3u);
    }
}
static void from_aroma(unsigned controller,ComboHandle h,void *user) {
    (void)h;
    if(controller!=PAD_ONE) return;
    for(unsigned key=0;key<NKEYS;key++) {
        if(user==&bindings[key] && LOAD(routes[key])==REGISTERED) {
            dispatch_key(key); return;
        }
    }
}
static void setup_combos(void) {
    if(combo_started || !combo_api.add) return;
    combo_started=1;
    static const char *const labels[NKEYS]={"PadRec - record","PadRec - audio","PadRec - picture","PadRec - brightness"};
    static const unsigned keys[NKEYS]={VPAD_BUTTON_PLUS,VPAD_BUTTON_MINUS,VPAD_BUTTON_UP,VPAD_BUTTON_DOWN};
    for(unsigned k=0;k<NKEYS;k++) {
        const ComboOptions o={
            labels[k],from_aroma,&bindings[k],PRESS_DOWN,PAD_ONE,
            VPAD_BUTTON_R|VPAD_BUTTON_ZL|keys[k],0
        };
        unsigned status=0;
        int rc=combo_api.add(combo_api.owner,&o,&bindings[k],&status);
        if(status==CONFLICT) STORE(routes[k],CONFLICT);
        else if(rc==0 && status==REGISTERED && bindings[k].value) STORE(routes[k],REGISTERED);
    }
}
static void remove_combos(void) {
    for(unsigned k=0;k<NKEYS;k++) {
        STORE(routes[k],LEGACY);
        if(bindings[k].value && combo_api.remove)
            combo_api.remove(combo_api.owner,bindings[k]);
        bindings[k].value=0;
    }
    combo_started=0;
    combo_api=(ComboAPI){0};
}
static int combo_conflict(void) {
    return LOAD(routes[0])==CONFLICT || LOAD(routes[1])==CONFLICT || LOAD(routes[KEY_QUALITY])==CONFLICT ||
           (title_kind==GAME_TITLE && LOAD(routes[KEY_TONE])==CONFLICT);
}
static const char *key_info(void) {
    if(LOAD(routes[0])==CONFLICT) return "PadRec: R+ZL+Plus conflict";
    if(LOAD(routes[1])==CONFLICT) return "PadRec: R+ZL+Minus conflict";
    if(LOAD(routes[KEY_QUALITY])==CONFLICT) return "PadRec: R+ZL+Up conflict";
    if(title_kind==GAME_TITLE && LOAD(routes[KEY_TONE])==CONFLICT) return "PadRec: R+ZL+Down conflict";
    if(LOAD(routes[0])==REGISTERED && LOAD(routes[1])==REGISTERED)
        return "0.12 active | record=Aroma audio=Aroma";
    if(LOAD(routes[0])==REGISTERED) return "0.12 active | record=Aroma audio=VPAD";
    if(LOAD(routes[1])==REGISTERED) return "0.12 active | record=VPAD audio=Aroma";
    return "0.12 active | record=VPAD audio=VPAD";
}

