/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
enum { WIDTH=854, HEIGHT=480, WIDTH_LITE=512, HEIGHT_LITE=288, FPS=10, RATE=48000,
       SAMPLES=RATE/FPS, PCM=SAMPLES*4, 
#ifdef PADREC_TEST_FRAMES
       MAXFRAMES=PADREC_TEST_FRAMES,
#else
       MAXFRAMES=FPS*600,
#endif
       MAXJPEG=320*1024, HEAD=324, MAXINDEX=8+MAXFRAMES*32,
       CHUNK_CAP=MAXJPEG+PCM+16 };
_Static_assert(!(MAXJPEG&1) && HEAD+MAXINDEX+(unsigned long long)MAXFRAMES*CHUNK_CAP<0x80000000ull,
               "Single AVI segment must fit a signed 32-bit file offset");
typedef struct { unsigned frames, media, peak, have_audio, sound; unsigned char *idx; unsigned width,height; } Avi;
void avi_begin(Avi *a, unsigned char *index, unsigned sound);
void avi_begin_lite(Avi *a, unsigned char *index, unsigned sound);
void avi_header(const Avi *a, unsigned char *out);
unsigned avi_pair(Avi *a, unsigned char *chunk, unsigned jpeg_bytes, int audio_present);

