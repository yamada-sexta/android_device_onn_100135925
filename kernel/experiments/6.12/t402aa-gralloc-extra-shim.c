/*
 * SPDX-License-Identifier: GPL-2.0-only OR MIT
 *
 * MediaTek libgralloc_extra.so compatibility shim for minigbm cros_gralloc_handle
 * on Linux 6.12 (t402aa / MT6768).
 */

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <pthread.h>

/* Matches system/core/libcutils/include/cutils/native_handle.h */
typedef struct native_handle {
	int version;
	int numFds;
	int numInts;
	int data[0];
} native_handle_t;
typedef const native_handle_t *buffer_handle_t;

/* Matches external/minigbm/cros_gralloc/cros_gralloc_handle.h */
#define DRV_MAX_PLANES 4
#define DRV_MAX_FDS (DRV_MAX_PLANES + 1)

struct cros_gralloc_handle_compat {
	native_handle_t base;
	int32_t fds[DRV_MAX_FDS];
	uint32_t strides[DRV_MAX_PLANES];
	uint32_t offsets[DRV_MAX_PLANES];
	uint32_t sizes[DRV_MAX_PLANES];
	uint32_t id;
	uint32_t width;
	uint32_t height;
	uint32_t format; /* DRM fourcc */
	uint32_t tiling;
	uint64_t format_modifier;
	uint64_t use_flags;
	uint32_t magic;
	uint32_t pixel_stride;
	int32_t droid_format;
	int64_t usage;
	uint32_t num_planes;
	uint64_t reserved_region_size;
	uint64_t total_size;
} __attribute__((packed));

#define CROS_GRALLOC_MAGIC 0xABCDDCBAu

#define DRM_FOURCC(a, b, c, d) \
	((uint32_t)(a) | ((uint32_t)(b) << 8) | ((uint32_t)(c) << 16) | ((uint32_t)(d) << 24))
#define DRM_FORMAT_NV12           DRM_FOURCC('N', 'V', '1', '2')
#define DRM_FORMAT_NV21           DRM_FOURCC('N', 'V', '2', '1')
#define DRM_FORMAT_YVU420         DRM_FOURCC('Y', 'V', '1', '2')
#define DRM_FORMAT_YVU420_ANDROID DRM_FOURCC('9', '9', '9', '7')

enum {
	GRALLOC_EXTRA_OK = 0,
	GRALLOC_EXTRA_UNKNOWN = -1,
	GRALLOC_EXTRA_NOT_SUPPORTED = -2,
	GRALLOC_EXTRA_NO_IMPLEMENTATION = -3,
	GRALLOC_EXTRA_INVALIDE_PARAMS = -4,
	GRALLOC_EXTRA_INVALIDE_OPERATION = -5,
	GRALLOC_EXTRA_ERROR = -6,
};

/* Per-buffer sideband metadata store (replaces /proc/ged ged_ge_get/set) */
#define MAX_TRACKED_BUFS 256
struct tracked_buf_meta {
	uint32_t id;
	uint32_t sf_info[16];
	uint32_t ion_debug[16];
	uint32_t hdr_info[56];
	uint32_t video_info[15];
};

static pthread_mutex_t g_meta_lock = PTHREAD_MUTEX_INITIALIZER;
static struct tracked_buf_meta g_meta[MAX_TRACKED_BUFS];
static uint32_t g_meta_cursor = 0;

static struct tracked_buf_meta *find_or_alloc_meta_locked(uint32_t id, int create)
{
	for (int i = 0; i < MAX_TRACKED_BUFS; i++) {
		if (g_meta[i].id == id && id != 0)
			return &g_meta[i];
	}
	if (!create)
		return NULL;
	uint32_t slot = g_meta_cursor++ % MAX_TRACKED_BUFS;
	memset(&g_meta[slot], 0, sizeof(g_meta[slot]));
	g_meta[slot].id = id;
	return &g_meta[slot];
}

static const struct cros_gralloc_handle_compat *as_cros(buffer_handle_t handle)
{
	const size_t expected_words =
		(sizeof(struct cros_gralloc_handle_compat) - sizeof(native_handle_t)) / sizeof(int);

	if (!handle || handle->version != (int)sizeof(native_handle_t))
		return NULL;
	if (handle->numFds < 0 || handle->numFds > DRV_MAX_FDS || handle->numInts < 0)
		return NULL;
	/*
	 * Codec2 C2HandleGralloc embeds cros_gralloc_handle at offset 0 and appends
	 * trailing ExtraData ints, so total payload words may be >= expected_words.
	 */
	if ((size_t)handle->numFds + (size_t)handle->numInts < expected_words)
		return NULL;

	const struct cros_gralloc_handle_compat *h =
		(const struct cros_gralloc_handle_compat *)handle;
	if (h->magic != CROS_GRALLOC_MAGIC)
		return NULL;
	if (h->num_planes == 0 || h->num_planes > DRV_MAX_PLANES ||
	    (uint32_t)handle->numFds < h->num_planes)
		return NULL;
	return h;
}

static int32_t resolve_hal_format(const struct cros_gralloc_handle_compat *h)
{
	int32_t fmt = h->droid_format;
	if (fmt == 0x23 || fmt == 0x22) {
		switch (h->format) {
		case DRM_FORMAT_NV12:
			return 0x1000; /* HAL_PIXEL_FORMAT_NV12 */
		case DRM_FORMAT_NV21:
			return 0x11;   /* HAL_PIXEL_FORMAT_YCrCb_420_SP */
		case DRM_FORMAT_YVU420:
		case DRM_FORMAT_YVU420_ANDROID:
			return 0x32315659; /* HAL_PIXEL_FORMAT_YV12 */
		default:
			break;
		}
	}
	return fmt;
}

static uint32_t default_yuv_colorspace_bits(const struct cros_gralloc_handle_compat *h)
{
	switch (h->format) {
	case DRM_FORMAT_NV12:
	case DRM_FORMAT_NV21:
	case DRM_FORMAT_YVU420:
	case DRM_FORMAT_YVU420_ANDROID:
		/*
		 * MediaTek Mali r49p1 overrides IMapper4 DATASPACE with
		 * sf_info.status[31:29] whenever gralloc_extra_query(100) succeeds.
		 * Returning 0 maps to UNKNOWN standard/range and disables the
		 * hardware YUV->RGB CSC matrix. Supply stock MediaTek defaults:
		 *   0x40000000 = BT601_FULL   (Camera / JFIF)
		 *   0x60000000 = BT709_NARROW (HD video >= 720p)
		 *   0x20000000 = BT601_NARROW (SD video / generic YUV)
		 */
		if (h->usage & 0x20000ULL) /* GRALLOC_USAGE_HW_CAMERA_WRITE */
			return 0x40000000u;
		if (h->height >= 720 || h->width >= 1280)
			return 0x60000000u;
		return 0x20000000u;
	default:
		return 0u;
	}
}

static int32_t resolve_stride(const struct cros_gralloc_handle_compat *h)
{
	if (h->pixel_stride > 0)
		return (int32_t)h->pixel_stride;
	if (h->strides[0] > 0)
		return (int32_t)h->strides[0];
	return (int32_t)h->width;
}

static int32_t resolve_vstride(const struct cros_gralloc_handle_compat *h)
{
	if (h->num_planes >= 2 && h->strides[0] > 0 && h->offsets[1] > 0) {
		uint32_t vs = h->offsets[1] / h->strides[0];
		if (vs >= h->height)
			return (int32_t)vs;
	}
	return (int32_t)h->height;
}

static size_t attr_ge_bytes(int attr)
{
	switch (attr) {
	case 100: return 16 * 4;  /* GRALLOC_EXTRA_GET_IOCTL_ION_SF_INFO */
	case 101: return 68 * 4;  /* HDR10+ / SMVR */
	case 102: return 16 * 4;  /* GRALLOC_EXTRA_GET_IOCTL_ION_DEBUG */
	case 103: return 1 * 4;   /* SECURE_HANDLE_HWC */
	case 106: return 1 * 4;
	case 107: return 15 * 4;  /* VIDEO_INFO */
	case 108: return 56 * 4;  /* HDR_INFO */
	case 109: return 2 * 4;
	case 110: return 4 * 4;
	case 111: return 2 * 4;
	case 112: return 16 * 4;
	case 113: return 4 * 4;
	case 114: return 643 * 4;
	case 115: return 1 * 4;
	case 116: return 15 * 4;
	case 117: return 1 * 4;
	case 118: return 24 * 4;
	case 119: return 256 * 4;
	case 120: return 30 * 4;
	default:  return 0;
	}
}

int gralloc_extra_query(buffer_handle_t handle, int attr, void *out)
{
	const struct cros_gralloc_handle_compat *h = as_cros(handle);
	if (!h || !out)
		return GRALLOC_EXTRA_INVALIDE_OPERATION;

	switch (attr) {
	case 1: /* GRALLOC_EXTRA_GET_ION_FD */
		*(int32_t *)out = h->fds[0];
		return GRALLOC_EXTRA_OK;
	case 2: /* GRALLOC_EXTRA_GET_FB_MVA */
		return GRALLOC_EXTRA_NOT_SUPPORTED;
	case 3: /* GRALLOC_EXTRA_GET_SECURE_HANDLE */
		return GRALLOC_EXTRA_INVALIDE_OPERATION;
	case 10: /* GRALLOC_EXTRA_GET_WIDTH */
		*(int32_t *)out = (int32_t)h->width;
		return GRALLOC_EXTRA_OK;
	case 11: /* GRALLOC_EXTRA_GET_HEIGHT */
		*(int32_t *)out = (int32_t)h->height;
		return GRALLOC_EXTRA_OK;
	case 12: /* GRALLOC_EXTRA_GET_STRIDE */
		*(int32_t *)out = resolve_stride(h);
		return GRALLOC_EXTRA_OK;
	case 13: /* GRALLOC_EXTRA_GET_VERTICAL_STRIDE */
		*(int32_t *)out = resolve_vstride(h);
		return GRALLOC_EXTRA_OK;
	case 14: { /* GRALLOC_EXTRA_GET_ALLOC_SIZE */
		uint64_t bo_sz = h->total_size > h->reserved_region_size
			? (h->total_size - h->reserved_region_size)
			: h->total_size;
		*(int32_t *)out = (int32_t)bo_sz;
		return GRALLOC_EXTRA_OK;
	}
	case 15: /* GRALLOC_EXTRA_GET_FORMAT */
		*(int32_t *)out = resolve_hal_format(h);
		return GRALLOC_EXTRA_OK;
	case 16: /* GRALLOC_EXTRA_GET_REQ_FORMAT / LAYER_COUNT */
		*(int32_t *)out = h->droid_format;
		return GRALLOC_EXTRA_OK;
	case 17: /* GRALLOC_EXTRA_GET_USAGE */
		*(uint32_t *)out = (uint32_t)h->usage;
		return GRALLOC_EXTRA_OK;
	case 18: /* GRALLOC_EXTRA_GET_BYTE_2ND_STRIDE */
		*(int32_t *)out = h->num_planes >= 2 ? (int32_t)h->strides[1] : 0;
		return GRALLOC_EXTRA_OK;
	case 19: /* GRALLOC_EXTRA_GET_VERTICAL_2ND_STRIDE */
		*(int32_t *)out = h->num_planes >= 2 ? (resolve_vstride(h) / 2) : 0;
		return GRALLOC_EXTRA_OK;
	case 20: /* GRALLOC_EXTRA_GET_ORIENTATION / HEIGHT_2 */
		*(int32_t *)out = 0;
		return GRALLOC_EXTRA_OK;
	case 50: /* GRALLOC_EXTRA_GET_ID */
		*(uint64_t *)out = (uint64_t)h->id;
		return GRALLOC_EXTRA_OK;
	case 51: /* GRALLOC_EXTRA_GET_PRODUCER_USAGE */
	case 52: /* GRALLOC_EXTRA_GET_CONSUMER_USAGE */
		*(uint64_t *)out = (uint64_t)h->usage;
		return GRALLOC_EXTRA_OK;
	case 53: /* GRALLOC_EXTRA_GET_ALLOC_FORMAT / BACKING_ID */
		*(uint64_t *)out = (uint64_t)h->id;
		return GRALLOC_EXTRA_OK;
	case 100: { /* GRALLOC_EXTRA_GET_IOCTL_ION_SF_INFO */
		uint32_t *sf = (uint32_t *)out;
		pthread_mutex_lock(&g_meta_lock);
		struct tracked_buf_meta *m = find_or_alloc_meta_locked(h->id, 0);
		if (m)
			memcpy(sf, m->sf_info, sizeof(m->sf_info));
		else
			memset(sf, 0, sizeof(m->sf_info));
		pthread_mutex_unlock(&g_meta_lock);
		/* sf[9] is sf_info.status at byte offset 0x24; bits [31:29] hold YUV CSC. */
		if ((sf[9] & 0xE0000000u) == 0u)
			sf[9] |= default_yuv_colorspace_bits(h);
		return GRALLOC_EXTRA_OK;
	}
	case 102: { /* GRALLOC_EXTRA_GET_IOCTL_ION_DEBUG */
		pthread_mutex_lock(&g_meta_lock);
		struct tracked_buf_meta *m = find_or_alloc_meta_locked(h->id, 0);
		if (m)
			memcpy(out, m->ion_debug, sizeof(m->ion_debug));
		else
			memset(out, 0, sizeof(m->ion_debug));
		pthread_mutex_unlock(&g_meta_lock);
		return GRALLOC_EXTRA_OK;
	}
	case 107:
	case 116: {
		pthread_mutex_lock(&g_meta_lock);
		struct tracked_buf_meta *m = find_or_alloc_meta_locked(h->id, 0);
		if (m)
			memcpy(out, m->video_info, sizeof(m->video_info));
		else
			memset(out, 0, sizeof(m->video_info));
		pthread_mutex_unlock(&g_meta_lock);
		return GRALLOC_EXTRA_OK;
	}
	case 108: {
		pthread_mutex_lock(&g_meta_lock);
		struct tracked_buf_meta *m = find_or_alloc_meta_locked(h->id, 0);
		if (m)
			memcpy(out, m->hdr_info, sizeof(m->hdr_info));
		else
			memset(out, 0, sizeof(m->hdr_info));
		pthread_mutex_unlock(&g_meta_lock);
		return GRALLOC_EXTRA_OK;
	}
	default: {
		size_t sz = attr_ge_bytes(attr);
		if (sz > 0) {
			memset(out, 0, sz);
			return GRALLOC_EXTRA_OK;
		}
		return GRALLOC_EXTRA_NOT_SUPPORTED;
	}
	}
}

int gralloc_extra_perform(buffer_handle_t handle, int attr, void *in)
{
	const struct cros_gralloc_handle_compat *h = as_cros(handle);
	if (!h)
		return GRALLOC_EXTRA_INVALIDE_OPERATION;

	if (!in)
		return GRALLOC_EXTRA_OK;

	switch (attr) {
	case 100: { /* GRALLOC_EXTRA_SET_IOCTL_ION_SF_INFO */
		pthread_mutex_lock(&g_meta_lock);
		struct tracked_buf_meta *m = find_or_alloc_meta_locked(h->id, 1);
		if (m)
			memcpy(m->sf_info, in, sizeof(m->sf_info));
		pthread_mutex_unlock(&g_meta_lock);
		return GRALLOC_EXTRA_OK;
	}
	case 102: { /* GRALLOC_EXTRA_SET_IOCTL_ION_DEBUG */
		pthread_mutex_lock(&g_meta_lock);
		struct tracked_buf_meta *m = find_or_alloc_meta_locked(h->id, 1);
		if (m)
			memcpy(m->ion_debug, in, sizeof(m->ion_debug));
		pthread_mutex_unlock(&g_meta_lock);
		return GRALLOC_EXTRA_OK;
	}
	case 107:
	case 116: {
		pthread_mutex_lock(&g_meta_lock);
		struct tracked_buf_meta *m = find_or_alloc_meta_locked(h->id, 1);
		if (m)
			memcpy(m->video_info, in, sizeof(m->video_info));
		pthread_mutex_unlock(&g_meta_lock);
		return GRALLOC_EXTRA_OK;
	}
	case 108: {
		pthread_mutex_lock(&g_meta_lock);
		struct tracked_buf_meta *m = find_or_alloc_meta_locked(h->id, 1);
		if (m)
			memcpy(m->hdr_info, in, sizeof(m->hdr_info));
		pthread_mutex_unlock(&g_meta_lock);
		return GRALLOC_EXTRA_OK;
	}
	default:
		return GRALLOC_EXTRA_OK;
	}
}

int gralloc_extra_sf_set_status(void *sf_info, uint32_t mask, uint32_t value)
{
	if (!sf_info)
		return GRALLOC_EXTRA_INVALIDE_PARAMS;
	uint32_t *status = (uint32_t *)((uint8_t *)sf_info + 0x24);
	*status = (*status & ~mask) | (value & mask);
	return GRALLOC_EXTRA_OK;
}

int gralloc_extra_sf_set_status2(void *sf_info, uint32_t mask, uint32_t value)
{
	if (!sf_info)
		return GRALLOC_EXTRA_INVALIDE_PARAMS;
	uint32_t *status2 = (uint32_t *)((uint8_t *)sf_info + 0x38);
	*status2 = (*status2 & ~mask) | (value & mask);
	return GRALLOC_EXTRA_OK;
}

int gralloc_extra_need_resident(int usage)
{
	return usage & 0x60000;
}

int gralloc_extra_get_platform_format(int format, uint64_t usage)
{
	if (format == 0x23) {
		if ((usage & 0x24000ULL) == 0x24000ULL)
			return 0x11;
		if ((usage & 0x20800ULL) == 0x20800ULL || (usage & 0x10000ULL) ||
		    (usage & 0x20100ULL) == 0x20100ULL)
			return 0x32315659;
		if (usage & 0x20000ULL)
			return (usage & 0xffULL) ? 0x11 : 0x32315659;
		return 0x23;
	}
	if (format == 0x22) {
		if ((usage & 0x24000ULL) == 0x24000ULL)
			return 0x11;
		if (usage & 0x10000ULL)
			return 0x32315659;
		if ((usage & 0x60000ULL) == 0x60000ULL)
			return 0x111;
		if ((usage & 0x20100ULL) == 0x20100ULL || (usage & 0x20800ULL) == 0x20800ULL)
			return 0x32315659;
		return (usage & 0x20000ULL) ? 0x14 : 0x01;
	}
	return format;
}

int ge_alloc(buffer_handle_t handle) { (void)handle; return -1; }
int ge_free(int fd) { (void)fd; return 0; }
int ge_retain(buffer_handle_t handle) { (void)handle; return 0; }
int ge_release(buffer_handle_t handle) { (void)handle; return 0; }
int ge_query_ion_debug(buffer_handle_t handle, int fd, void *out) {
	(void)fd;
	return gralloc_extra_query(handle, 102, out);
}
int ge_perform_ion_debug(buffer_handle_t handle, int fd, void *in) {
	(void)fd;
	return gralloc_extra_perform(handle, 102, in);
}
int ge_perform_alloc_sec_hwc(buffer_handle_t handle, int fd, void *in) {
	(void)handle; (void)fd; (void)in;
	return GRALLOC_EXTRA_NOT_SUPPORTED;
}
int ge_perform_free_sec_hwc(buffer_handle_t handle, int fd, void *in) {
	(void)handle; (void)fd; (void)in;
	return GRALLOC_EXTRA_NOT_SUPPORTED;
}
