/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "avi.h"
/* Worker only. NULL means the line was written, flushed and closed.
   Probe owns a temporary session. Status uses the recording's session. */
const char *sd_probe(const char *line);
const char *sd_status(const char *line);
int sd_begin(void);
int sd_next(void);
const char *sd_problem(void);
int sd_open(Avi *a);
int sd_put(unsigned char *pair,unsigned count);
int sd_commit(const Avi *a);
int sd_room(void);
void sd_end(void);
void sd_title_end(void);
void sd_error(const char *message,const char *details);

