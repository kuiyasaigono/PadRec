/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <gx2/surface.h>
#include <gx2/swap.h>
void rec_scan(const GX2ColorBuffer *cb, GX2ScanTarget target);
extern __typeof__(rec_scan) *original_rec_scan;
enum { TONE_OFF=0, TONE_SRGB=1, TONE_SOFT=2 };
/* Recording worker only. Snapshot the setting before consuming one frame. */
void video_tone(unsigned mode);
void video_request(void);
void video_reset_seen(void);
int video_seen(void);
int video_ready(void);
unsigned video_fetch(unsigned char *rgb);
unsigned video_fetch_lite(unsigned char *rgb);
const char *video_problem(void);
const char *video_details(void);
int video_begin(void);
int video_fault(void);
void video_cancel(void);
int video_close(void);

