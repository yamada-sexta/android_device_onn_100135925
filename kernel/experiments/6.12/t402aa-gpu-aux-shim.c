/*
 * SPDX-License-Identifier: GPL-2.0-only OR MIT
 *
 * No-op MediaTek libgpu_aux.so shim for stock Mali-G52 libGLES_mali.so
 * (arm64 + arm32) on onn 100135925 / t402aa (MT6768 / Linux 6.12).
 *
 * Disables MediaTek AUX/PQ/MDP sideband buffer conversion cleanly so
 * libGLES_mali.so uses direct buffer paths without libdpframework/libpq_prot.
 */

#include <stddef.h>
#include <stdint.h>

#define EXPORT __attribute__((visibility("default")))

EXPORT int GpuAuxCheckAuxPath(void *arg0, void *arg1)
{
	(void)arg0;
	(void)arg1;
	return 0;
}

EXPORT int GpuAuxIsSupportFormat(int fmt)
{
	(void)fmt;
	return 0;
}

EXPORT void *GpuAuxCreateContext(int width, int height)
{
	(void)width;
	(void)height;
	return NULL;
}

/* Note: MediaTek spells this "Destory" in stock libGLES_mali.so */
EXPORT int GpuAuxDestoryContext(void *ctx)
{
	(void)ctx;
	return 0;
}

EXPORT int GpuAuxPrepareBuffer(void *ctx, void *src, int num_bufs)
{
	(void)ctx;
	(void)src;
	(void)num_bufs;
	return -1;
}

EXPORT int GpuAuxDoConversionIfNeedV2(void *ctx, void *arg1, void *arg2, void *arg3)
{
	(void)ctx;
	(void)arg1;
	(void)arg2;
	(void)arg3;
	return -1;
}

EXPORT int GpuAuxGetAuxOutFormat(void *ctx)
{
	(void)ctx;
	return 1;
}

EXPORT int GpuAuxGetCurrentIdx(void *ctx)
{
	(void)ctx;
	return -1;
}

EXPORT void *GpuAuxGetCurrentAuxBuffer(void *ctx)
{
	(void)ctx;
	return NULL;
}

/* Required by Mali r49p1 libGLES_mali.so (no-op fallback to direct path) */
EXPORT int GpuAuxBlitAHardwareBuffer(void *ctx, void *src, void *dst)
{
	(void)ctx;
	(void)src;
	(void)dst;
	return -1;
}
