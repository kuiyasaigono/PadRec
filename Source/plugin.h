/* SPDX-License-Identifier: GPL-3.0-or-later
 * WUPS 0.9.1 binary interface for a C plugin without newlib or WUT startup.
 * See WiiUPluginSystem include/wups/{hooks,function_patching,meta}.h
 * and https://wiiu-env.github.io/WiiUPluginSystem/dev_function_replacing .
 */
#pragma once
#include <stdint.h>
#define SECTION(s) __attribute__((section(s),used,aligned(4)))
typedef struct { unsigned type; void (*entry)(void); } Hook;
typedef struct {
    unsigned type, paddr, vaddr;
    const char *name;
    unsigned library;
    const char *replacement_name;
    void (*replacement)(void);
    void *original;
    int process;
} Patch;
enum { LIB_GX2=7, LIB_SND_CORE=50, LIB_SNDCORE2=52, LIB_VPAD=63, GAME_AND_MENU=16 };
enum { INIT_PLUGIN=15, DEINIT_PLUGIN=16, APP_START=17, FG_LOST=18, FG_GAIN=19,
       EXIT_REQUEST=20, APP_END=21, INIT_BUTTON_COMBO=24 };
_Static_assert(sizeof(Patch)==36 && sizeof(Hook)==8, "32-bit PowerPC required");
#define PATCH(lib,sym,fn) {1,0,0,#sym,lib,#fn,(void (*)(void))fn,&original_##fn,GAME_AND_MENU}
#define ORIGINAL(fn) static __typeof__(fn) *original_##fn __attribute__((section(".data"))) = 0
#define LOAD(p) __atomic_load_n(&(p),__ATOMIC_ACQUIRE)
#define STORE(p,x) __atomic_store_n(&(p),(x),__ATOMIC_RELEASE)
#define SWAP(p,x) __atomic_exchange_n(&(p),(x),__ATOMIC_ACQ_REL)
#define claim(p,expected,to) __atomic_compare_exchange_n(&(p),&(expected),(to),0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)
extern void *(*MEMAllocFromMappedMemoryEx)(uint32_t,int32_t);
extern void *(*MEMAllocFromMappedMemoryForGX2Ex)(uint32_t,int32_t);
extern void (*MEMFreeToMappedMemory)(void *);

