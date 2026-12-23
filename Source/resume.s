# PadRec 0.12.0, GPL-3.0-or-later. PowerPC 750.
# Companion to the C implementation in main.c and combos.h.
# Only the private recorder states OFF=0 ON=1 PENDING=2 are valid.
# No changes to GX2, DMA, storage, codec, imports or WUPS ABI.
.text
.globl pause_intent, reacquire, enter_title, skip_title, stop_all
.globl toggle_api, toggle_vpad, worker_ready

# lost() has cleared foreground. Change 1 to 2. Never revive a stop
# or write fault, even on repeated FG_LOST, EXIT_REQUEST and APP_END.
pause_intent:
    addi 10,10,wanted@l
    li 7,2
    sync
.Lpause:
    lwarx 6,0,10
    cmpwi 6,1
    bne .Lpaused
    stwcx. 7,0,10
    bne .Lpause
.Lpaused:
    isync
    b __pr_text+0xec

# gained() has checked exit_flag. Avoid a stale pre-HOME DRC indicator.
reacquire:
    lis 9,foreground@ha
    lwz 10,foreground@l(9)
    cmpwi 10,0
    bne .Lgain
    lis 8,seen_drc@ha
    sync
    stw 10,seen_drc@l(8)
.Lgain:
    b __pr_text+0x800

# start() just set per-title tone and report. r9=0, r11=1.
# Only preserve sound and lite during a live cross-title recording.
enter_title:
    sync
    lis 10,wanted@ha
    lwz 10,wanted@l(10)
    cmpwi 10,2
    bne .Ldefaults
    lis 10,routes@ha
    lwz 10,routes@l(10)
    cmpwi 10,2
    beq .Ldefaults
    lis 10,held@ha
    sync
    stw 11,held@l(10)
    lis 8,foreground@ha
    b __pr_text+0xacc
.Ldefaults:
    b __pr_text+0xaa0

skip_title:
    lis 9,wanted@ha
    li 10,0
    sync
    stw 10,wanted@l(9)
    lis 9,title_kind@ha
    b __pr_text+0xa00

# DEINIT or OSCreateThread failure. Call the normal cleanup first.
stop_all:
    stwu 1,-32(1)
    mflr 0
    stw 0,36(1)
    bl quit
    lwz 0,36(1)
    lis 9,wanted@ha
    li 10,0
    sync
    stw 10,wanted@l(9)
    mtlr 0
    addi 1,1,32
    blr

# Replace both compiler instances of the button XOR with !old,
# under the original reservation loop. Neither path adds a new combo.
toggle_api:
.Lapi:
    lwarx 10,0,9
    cntlzw 10,10
    srwi 10,10,5
    stwcx. 10,0,9
    bne .Lapi
    isync
    blr
toggle_vpad:
.Lpad:
    lwarx 8,0,10
    cntlzw 8,8
    srwi 8,8,5
    stwcx. 8,0,10
    bne .Lpad
    isync
    b __pr_text+0xeb4

# Only called at run()'s entry to record(), never by callbacks.
worker_ready:
    lis 9,wanted@ha
    lwz 10,wanted@l(9)
    cmpwi 10,2
    beq .Lwaiting
    b running
.Lwaiting:
    stwu 1,-32(1)
    mflr 0
    stw 0,36(1)
    stw 31,28(1)
    li 31,960
.Lpoll:
    lis 9,wanted@ha
    lwz 10,wanted@l(9)
    cmpwi 10,2
    bne .Ldone
    lis 9,exit_flag@ha
    lwz 10,exit_flag@l(9)
    cmpwi 10,0
    bne .Ldone
    lis 9,foreground@ha
    lwz 10,foreground@l(9)
    cmpwi 10,0
    beq .Ldone
    isync
    bl video_seen
    cmpwi 3,0
    bne .Lresume
    cmpwi 31,0
    beq .Ltimeout
    addi 31,31,-1
    bl OSGetSystemInfo
    lwz 4,0(3)
    srwi 4,4,7
    li 3,0
    bl OSSleepTicks
    b .Lpoll
.Lresume:
    li 7,1
    b .Lclaim
.Ltimeout:
    li 7,0
.Lclaim:
    lis 9,wanted@ha
    addi 9,9,wanted@l
    sync
.Lcas:
    lwarx 10,0,9
    cmpwi 10,2
    bne .Ldone
    stwcx. 7,0,9
    bne .Lcas
    isync
    cmpwi 7,0
    beq .Lfail
    # FG_LOST could have seen PENDING just before the CAS. Only
    # re-pend a still-live claim, never a manual stop.
    bl running
    cmpwi 3,0
    bne .Llog
    lis 9,wanted@ha
    addi 9,9,wanted@l
    li 7,2
    sync
.Lrepend:
    lwarx 10,0,9
    cmpwi 10,1
    bne .Ldone
    stwcx. 7,0,9
    bne .Lrepend
    isync
    b .Ldone
.Llog:
    lis 3,.Lresumed@ha
    addi 3,3,.Lresumed@l
    bl sd_probe
    b .Ldone
.Lfail:
    lis 3,.Ltimedout@ha
    addi 3,3,.Ltimedout@l
    bl notice
    lis 3,.Ltimedout@ha
    addi 3,3,.Ltimedout@l
    bl sd_probe
.Ldone:
    lwz 31,28(1)
    lwz 0,36(1)
    mtlr 0
    addi 1,1,32
    b running
.Lresumed:
    .asciz "RESUME | GamePad detected"
.Ltimedout:
    .asciz "PadRec: resume timed out"
    .balign 4,0
