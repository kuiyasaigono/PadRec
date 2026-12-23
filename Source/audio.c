/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "audio.h"

enum { FRAMES = 144, BYTES = FRAMES * 4, SLOTS = 256 };
_Static_assert(sizeof(short) == 2 && sizeof(unsigned) == 4, "Unexpected PCM ABI");
_Static_assert(__atomic_always_lock_free(4, 0), "Need lock-free 32-bit atomics");

typedef struct {
    unsigned generation;
    unsigned char le[BYTES];
} Packet;

/* Free-running packet positions, modulo 2^32. Only the worker advances rd.
 * A non-blocking writer gate serializes hooks. No hook waits on the worker. */
static Packet packets[SLOTS];
static unsigned rd, wr, active, gate;
static unsigned selected, selected_generation; /* writer gate only */
static unsigned serial, consumed;               /* worker only */

void audio_end(void) {
    __atomic_store_n(&active, 0u, __ATOMIC_RELEASE);
}

void audio_begin(void) {
    audio_end();
    /* An old writer can still be copying a packet. Never rewind wr or touch
     * its storage. If it publishes later, take skips its generation. */
    unsigned pos = __atomic_load_n(&wr, __ATOMIC_ACQUIRE);
    __atomic_store_n(&rd, pos, __ATOMIC_RELEASE);
    consumed = 0;
    if (++serial == 0) ++serial;
    __atomic_store_n(&active, serial, __ATOMIC_RELEASE);
}

void audio_push(const short *data, unsigned bytes, unsigned source) {
    unsigned gen = __atomic_load_n(&active, __ATOMIC_ACQUIRE);
    if (!gen || !data || ((__UINTPTR_TYPE__)data & 1u) || (source != 1 && source != 2) ||
        bytes < BYTES || bytes > 4u * BYTES || bytes % BYTES) return;

    unsigned free_gate = 0;
    if (!__atomic_compare_exchange_n(&gate, &free_gate, 1u, 1,
                                     __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return;
    if (__atomic_load_n(&active, __ATOMIC_ACQUIRE) != gen) goto done;
    if (selected_generation != gen) {
        selected_generation = gen;
        selected = source;
    }
    if (selected != source) goto done;
    unsigned pos = __atomic_load_n(&wr, __ATOMIC_RELAXED);
    if (pos - __atomic_load_n(&rd, __ATOMIC_ACQUIRE) >= SLOTS) goto done;

    /* The first 144 interleaved frames belong to GamePad 1. Do not copy
     * any following controller buffers. Store little-endian PCM for AVI. */
    Packet *p = &packets[pos % SLOTS];
    p->generation = gen;
    for (unsigned i = 0; i < FRAMES * 2; ++i) {
        unsigned short sample = (unsigned short)data[i];
        p->le[2*i] = (unsigned char)sample;
        p->le[2*i+1] = (unsigned char)(sample >> 8);
    }
    __atomic_store_n(&wr, pos + 1, __ATOMIC_RELEASE);
done:
    __atomic_store_n(&gate, 0u, __ATOMIC_RELEASE);
}

unsigned audio_take(unsigned char *out, unsigned frames) {
    if (!out || frames > (~0u / 4u)) return 0;
    unsigned gen = __atomic_load_n(&active, __ATOMIC_ACQUIRE);
    unsigned pos = __atomic_load_n(&rd, __ATOMIC_RELAXED);
    unsigned copied = 0;
    while (gen && copied < frames && pos != __atomic_load_n(&wr, __ATOMIC_ACQUIRE)) {
        const Packet *p = &packets[pos % SLOTS];
        if (p->generation == gen) {
            unsigned n = frames - copied;
            if (n > FRAMES - consumed) n = FRAMES - consumed;
            for (unsigned j = 0; j < 4*n; ++j)
                out[4*copied+j] = p->le[4*consumed+j];
            copied += n;
            consumed += n;
            if (consumed < FRAMES) break;
        }
        consumed = 0;
        ++pos;
        __atomic_store_n(&rd, pos, __ATOMIC_RELEASE);
    }
    /* Byte stores keep the freestanding build independent of memset. */
    volatile unsigned char *tail = out;
    for (unsigned j = 4 * copied; j < 4 * frames; ++j) tail[j] = 0;
    return copied;
}
