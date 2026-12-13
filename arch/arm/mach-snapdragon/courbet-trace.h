/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef COURBET_TRACE_H
#define COURBET_TRACE_H
struct udevice;
void courbet_trace_sample(struct udevice *p, unsigned int resumes);
void courbet_trace_export(void *blob, int chosen);
#endif
