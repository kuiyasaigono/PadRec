/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PAD_REC_JPEG_H
#define PAD_REC_JPEG_H

/* Single worker only. Input is tightly packed R,G,B,X with no row padding.
 * The two buffers must not overlap. Returns zero if out is too small.
 * Native: WIDTH x HEIGHT. Lite: WIDTH_LITE x HEIGHT_LITE. */
unsigned encode_jpeg(const unsigned char *rgba, unsigned char *out, unsigned capacity);
unsigned encode_jpeg_lite(const unsigned char *rgba, unsigned char *out, unsigned capacity);

#endif
