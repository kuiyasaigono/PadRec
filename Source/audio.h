/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PAD_REC_AUDIO_H
#define PAD_REC_AUDIO_H

/* begin, end and take run on the same worker. push can run concurrently
 * on either audio hook. A frame is one pair of 48 kHz signed 16-bit samples. */
void audio_begin(void);
void audio_end(void);
void audio_push(const short *data, unsigned bytes, unsigned source);
/* Writes frames * 4 bytes, including trailing silence for any underrun.
 * Returns the number of real stereo frames copied. */
unsigned audio_take(unsigned char *out, unsigned frames);

#endif
