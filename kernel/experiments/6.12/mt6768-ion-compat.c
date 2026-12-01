// SPDX-License-Identifier: GPL-2.0-only
/*
 * Legacy MediaTek /dev/ion compatibility bridge for Linux 6.12 on MT6768/t402aa.
 *
 * Allocates real DMA-BUFs from the 6.12 mtk_mm / mtk_mm-uncached DMA heaps and
 * maps contiguous 32-bit M4U IOVAs through the shared multimedia IOMMU domain
 * (iommu group 0) for legacy vendor daemons such as vpud, Codec2, MDP, and
 * camera HAL.
 */

#include <linux/compat.h>
#include <linux/device.h>
#include <linux/dma-buf.h>
#include <linux/dma-direction.h>
#include <linux/dma-heap.h>
#include <linux/dma-mapping.h>
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/idr.h>
#include <linux/iommu.h>
#include <linux/list.h>
#include <linux/miscdevice.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/scatterlist.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/workqueue.h>
#include <uapi/linux/dma-heap.h>

MODULE_IMPORT_NS(DMA_BUF);

/* ---- UAPI definitions matching 4.19 MediaTek ION ---- */

typedef int ion_user_handle_t;

enum ion_heap_type {
	ION_HEAP_TYPE_SYSTEM = 0,
	ION_HEAP_TYPE_SYSTEM_CONTIG,
	ION_HEAP_TYPE_CARVEOUT,
	ION_HEAP_TYPE_CHUNK,
	ION_HEAP_TYPE_DMA,
	ION_HEAP_TYPE_CUSTOM,
};

enum mtk_ion_heap_type {
	ION_HEAP_TYPE_MULTIMEDIA = 10,
	ION_HEAP_TYPE_FB = 11,
	ION_HEAP_TYPE_MULTIMEDIA_FOR_CAMERA = 12,
	ION_HEAP_TYPE_MULTIMEDIA_SEC = 13,
};

#define ION_FLAG_CACHED			1
#define ION_FLAG_CACHED_NEEDS_SYNC	2

struct ion_allocation_data {
	size_t len;
	size_t align;
	unsigned int heap_id_mask;
	unsigned int flags;
	ion_user_handle_t handle;
};

struct ion_fd_data {
	ion_user_handle_t handle;
	int fd;
};

struct ion_handle_data {
	ion_user_handle_t handle;
};

struct ion_custom_data {
	unsigned int cmd;
	unsigned long arg;
};

#define MAX_HEAP_NAME 32

struct ion_heap_data {
	char name[MAX_HEAP_NAME];
	__u32 type;
	__u32 heap_id;
	__u32 reserved0;
	__u32 reserved1;
	__u32 reserved2;
};

struct ion_heap_query {
	__u32 cnt;
	__u32 reserved0;
	__u64 heaps;
	__u32 reserved1;
	__u32 reserved2;
};

#define ION_IOC_MAGIC		'I'
#define ION_IOC_ALLOC		_IOWR(ION_IOC_MAGIC, 0, struct ion_allocation_data)
#define ION_IOC_FREE		_IOWR(ION_IOC_MAGIC, 1, struct ion_handle_data)
#define ION_IOC_MAP		_IOWR(ION_IOC_MAGIC, 2, struct ion_fd_data)
#define ION_IOC_SHARE		_IOWR(ION_IOC_MAGIC, 4, struct ion_fd_data)
#define ION_IOC_IMPORT		_IOWR(ION_IOC_MAGIC, 5, struct ion_fd_data)
#define ION_IOC_CUSTOM		_IOWR(ION_IOC_MAGIC, 6, struct ion_custom_data)
#define ION_IOC_SYNC		_IOWR(ION_IOC_MAGIC, 7, struct ion_fd_data)
#define ION_IOC_HEAP_QUERY	_IOWR(ION_IOC_MAGIC, 8, struct ion_heap_query)

enum ION_CMDS {
	ION_CMD_SYSTEM = 0,
	ION_CMD_MULTIMEDIA = 1,
	ION_CMD_MULTIMEDIA_SEC = 2,
};

enum ION_MM_CMDS {
	ION_MM_CONFIG_BUFFER = 0,
	ION_MM_SET_DEBUG_INFO,
	ION_MM_GET_DEBUG_INFO,
	ION_MM_SET_SF_BUF_INFO,
	ION_MM_GET_SF_BUF_INFO,
	ION_MM_CONFIG_BUFFER_EXT,
	ION_MM_ACQ_CACHE_POOL,
	ION_MM_QRY_CACHE_POOL,
	ION_MM_GET_IOVA,
	ION_MM_GET_IOVA_EXT,
};

enum ION_SYS_CMDS {
	ION_SYS_CACHE_SYNC = 0,
	ION_SYS_GET_PHYS,
	ION_SYS_GET_CLIENT,
	ION_SYS_SET_HANDLE_BACKTRACE,
	ION_SYS_SET_CLIENT_NAME,
	ION_SYS_DMA_OP,
};

enum ION_CACHE_SYNC_TYPE {
	ION_CACHE_CLEAN_BY_RANGE = 0,
	ION_CACHE_INVALID_BY_RANGE,
	ION_CACHE_FLUSH_BY_RANGE,
	ION_CACHE_CLEAN_BY_RANGE_USE_PA,
	ION_CACHE_INVALID_BY_RANGE_USE_PA,
	ION_CACHE_FLUSH_BY_RANGE_USE_PA,
	ION_CACHE_CLEAN_ALL,
	ION_CACHE_INVALID_ALL,
	ION_CACHE_FLUSH_ALL,
};

enum ION_DMA_TYPE {
	ION_DMA_MAP_AREA = 0,
	ION_DMA_UNMAP_AREA,
	ION_DMA_MAP_AREA_VA,
	ION_DMA_UNMAP_AREA_VA,
	ION_DMA_FLUSH_BY_RANGE,
	ION_DMA_FLUSH_BY_RANGE_USE_VA,
	ION_DMA_CACHE_FLUSH_ALL,
};

enum ION_DMA_DIR {
	ION_DMA_FROM_DEVICE = 0,
	ION_DMA_TO_DEVICE,
	ION_DMA_BIDIRECTIONAL,
};

#define ION_MM_DBG_NAME_LEN	48
#define ION_MM_SF_BUF_INFO_LEN	16

struct ion_sys_cache_sync_param {
	union {
		int handle;
		void *kernel_handle;
	};
	void *va;
	unsigned int size;
	enum ION_CACHE_SYNC_TYPE sync_type;
	unsigned long long iova;
};

struct ion_dma_param {
	union {
		int handle;
		void *kernel_handle;
	};
	void *va;
	unsigned int size;
	enum ION_DMA_TYPE dma_type;
	enum ION_DMA_DIR dma_dir;
};

struct ion_sys_get_phys_param {
	union {
		int handle;
		void *kernel_handle;
	};
	unsigned long phy_addr;
	unsigned long len;
};

struct ion_sys_client_name {
	char name[ION_MM_DBG_NAME_LEN];
};

struct ion_sys_get_client_param {
	unsigned int client;
};

struct ion_sys_data {
	enum ION_SYS_CMDS sys_cmd;
	union {
		struct ion_sys_cache_sync_param cache_sync_param;
		struct ion_sys_get_phys_param get_phys_param;
		struct ion_sys_get_client_param get_client_param;
		struct ion_sys_client_name client_name_param;
		struct ion_dma_param dma_param;
	};
};

struct ion_mm_config_buffer_param {
	union {
		int handle;
		void *kernel_handle;
	};
	int module_id;
	unsigned int security;
	unsigned int coherent;
	unsigned int reserve_iova_start;
	unsigned int reserve_iova_end;
};

struct ion_mm_buf_debug_info {
	union {
		int handle;
		void *kernel_handle;
	};
	char dbg_name[ION_MM_DBG_NAME_LEN];
	unsigned int value1;
	unsigned int value2;
	unsigned int value3;
	unsigned int value4;
};

struct ion_mm_sf_buf_info {
	union {
		int handle;
		void *kernel_handle;
	};
	unsigned int info[ION_MM_SF_BUF_INFO_LEN];
};

struct ion_mm_pool_info {
	size_t len;
	size_t align;
	unsigned int heap_id_mask;
	unsigned int flags;
	unsigned int ret;
};

struct ion_mm_get_iova_param {
	union {
		int handle;
		void *kernel_handle;
	};
	int module_id;
	unsigned int security;
	unsigned int coherent;
	unsigned int reserve_iova_start;
	unsigned int reserve_iova_end;
	unsigned long long phy_addr;
	unsigned long len;
};

struct ion_mm_data {
	enum ION_MM_CMDS mm_cmd;
	union {
		struct ion_mm_config_buffer_param config_buffer_param;
		struct ion_mm_buf_debug_info buf_debug_info_param;
		struct ion_mm_sf_buf_info sf_buf_info_param;
		struct ion_mm_pool_info pool_info_param;
		struct ion_mm_get_iova_param get_phys_param;
	};
};

#ifdef CONFIG_COMPAT
struct compat_ion_allocation_data {
	compat_size_t len;
	compat_size_t align;
	compat_uint_t heap_id_mask;
	compat_uint_t flags;
	compat_int_t handle;
};

struct compat_ion_custom_data {
	compat_uint_t cmd;
	compat_ulong_t arg;
};

struct compat_ion_handle_data {
	compat_int_t handle;
};

struct compat_ion_sys_cache_sync_param {
	union {
		compat_int_t handle;
		compat_uptr_t kernel_handle;
	};
	compat_uptr_t va;
	compat_size_t size;
	compat_uint_t sync_type;
	compat_u64 iova;
};

struct compat_ion_sys_get_phys_param {
	union {
		compat_int_t handle;
		compat_uptr_t kernel_handle;
	};
	compat_uint_t phy_addr;
	compat_size_t len;
};

struct compat_ion_dma_param {
	union {
		compat_int_t handle;
		compat_uptr_t kernel_handle;
	};
	compat_uptr_t va;
	compat_size_t size;
	compat_uint_t dma_type;
	compat_uint_t dma_dir;
};

struct compat_ion_sys_client_name {
	char name[ION_MM_DBG_NAME_LEN];
};

struct compat_ion_sys_get_client_param {
	compat_uint_t client;
};

struct compat_ion_sys_data {
	compat_uint_t sys_cmd;
	union {
		struct compat_ion_sys_cache_sync_param cache_sync_param;
		struct compat_ion_sys_get_phys_param get_phys_param;
		struct compat_ion_sys_get_client_param get_client_param;
		struct compat_ion_sys_client_name client_name_param;
		struct compat_ion_dma_param dma_param;
	};
};

struct compat_ion_mm_config_buf_param {
	union {
		compat_int_t handle;
		compat_uptr_t kernel_handle;
	};
	compat_uint_t module_id;
	compat_uint_t security;
	compat_uint_t coherent;
	compat_uint_t reserve_iova_start;
	compat_uint_t reserve_iova_end;
};

struct compat_ion_mm_buf_debug_info {
	union {
		compat_int_t handle;
		compat_uptr_t kernel_handle;
	};
	char dbg_name[ION_MM_DBG_NAME_LEN];
	compat_uint_t value1;
	compat_uint_t value2;
	compat_uint_t value3;
	compat_uint_t value4;
};

struct compat_ion_mm_sf_buf_info {
	union {
		compat_int_t handle;
		compat_uptr_t kernel_handle;
	};
	compat_uint_t info[ION_MM_SF_BUF_INFO_LEN];
};

struct compat_ion_mm_pool_info {
	compat_size_t len;
	compat_size_t align;
	compat_uint_t heap_id_mask;
	compat_uint_t flags;
	compat_int_t ret;
};

struct compat_ion_mm_get_iova_param {
	union {
		compat_int_t handle;
		compat_uptr_t kernel_handle;
	};
	compat_uint_t module_id;
	compat_uint_t security;
	compat_uint_t coherent;
	compat_uint_t reserve_iova_start;
	compat_uint_t reserve_iova_end;
	compat_u64 phy_addr;
	compat_size_t len;
};

struct compat_ion_mm_data {
	compat_uint_t mm_cmd;
	union {
		struct compat_ion_mm_config_buf_param config_buffer_param;
		struct compat_ion_mm_buf_debug_info buf_debug_info_param;
		struct compat_ion_mm_sf_buf_info sf_buf_info_param;
		struct compat_ion_mm_pool_info pool_info_param;
		struct compat_ion_mm_get_iova_param get_phys_param;
	};
};

#define COMPAT_ION_IOC_ALLOC	_IOWR(ION_IOC_MAGIC, 0, struct compat_ion_allocation_data)
#define COMPAT_ION_IOC_FREE	_IOWR(ION_IOC_MAGIC, 1, struct compat_ion_handle_data)
#define COMPAT_ION_IOC_CUSTOM	_IOWR(ION_IOC_MAGIC, 6, struct compat_ion_custom_data)
#endif /* CONFIG_COMPAT */

/* ---- Internal state ---- */

struct ion_compat_buffer {
	struct list_head link;
	struct dma_buf *dmabuf;
	struct dma_buf_attachment *attach;
	struct sg_table *sgt;
	dma_addr_t iova;
	size_t size;
	unsigned int flags;
	unsigned int refcnt;
	bool mapped;
	bool configured;
	int module_id;
	char dbg_name[ION_MM_DBG_NAME_LEN];
	u32 dbg_val[4];
	u32 sf_info[ION_MM_SF_BUF_INFO_LEN];
};

struct ion_compat_handle {
	int id;
	unsigned int refcnt;
	struct ion_compat_buffer *buf;
};

struct ion_compat_client {
	struct mutex lock;
	struct idr handles;
	char name[ION_MM_DBG_NAME_LEN];
	u32 client_id;
};

static DEFINE_MUTEX(ion_global_lock);
static LIST_HEAD(ion_buffers);
static struct device *ion_m4u_dev;
static atomic_t ion_client_seq = ATOMIC_INIT(1);

static void ion_reap_idle_buffers(struct work_struct *work);
static DECLARE_DELAYED_WORK(ion_reap_work, ion_reap_idle_buffers);

static struct device *ion_get_m4u_dev_locked(void)
{
	static const char *const candidates[] = {
		"16000000.vcodec_dec",
		"16000000.vcu",
		"17000000.vcodec_enc",
		"1400b000.disp_ovl0",
	};
	int i;

	if (ion_m4u_dev)
		return ion_m4u_dev;

	for (i = 0; i < ARRAY_SIZE(candidates); i++) {
		struct device *dev = bus_find_device_by_name(&platform_bus_type,
							     NULL, candidates[i]);
		if (!dev)
			continue;
		if (iommu_get_domain_for_dev(dev)) {
			pr_info("t402aa-ion-compat: using M4U device %s\n", dev_name(dev));
			ion_m4u_dev = dev;
			return ion_m4u_dev;
		}
		put_device(dev);
	}

	pr_err("t402aa-ion-compat: no M4U IOMMU-attached platform device found\n");
	return NULL;
}

static struct ion_compat_buffer *ion_buf_get_or_create(struct dma_buf *dmabuf,
						       unsigned int flags)
{
	struct ion_compat_buffer *buf;

	mutex_lock(&ion_global_lock);
	list_for_each_entry(buf, &ion_buffers, link) {
		if (buf->dmabuf == dmabuf) {
			buf->refcnt++;
			mutex_unlock(&ion_global_lock);
			/* Caller passed its own dmabuf ref; drop duplicate */
			dma_buf_put(dmabuf);
			return buf;
		}
	}

	buf = kzalloc(sizeof(*buf), GFP_KERNEL);
	if (!buf) {
		mutex_unlock(&ion_global_lock);
		return ERR_PTR(-ENOMEM);
	}

	buf->dmabuf = dmabuf;
	buf->size = dmabuf->size;
	buf->flags = flags;
	buf->refcnt = 1;
	list_add(&buf->link, &ion_buffers);
	mutex_unlock(&ion_global_lock);
	return buf;
}

static void ion_buf_destroy(struct ion_compat_buffer *buf)
{
	if (buf->attach && buf->sgt)
		dma_buf_unmap_attachment_unlocked(buf->attach, buf->sgt, DMA_BIDIRECTIONAL);
	if (buf->attach)
		dma_buf_detach(buf->dmabuf, buf->attach);
	dma_buf_put(buf->dmabuf);
	kfree(buf);
}

static void ion_destroy_buffer_list(struct list_head *buffers)
{
	struct ion_compat_buffer *buf, *next;

	list_for_each_entry_safe(buf, next, buffers, link) {
		list_del(&buf->link);
		ion_buf_destroy(buf);
	}
}

static void ion_reap_idle_buffers(struct work_struct *work)
{
	struct ion_compat_buffer *buf, *next;
	LIST_HEAD(expired);
	bool retry = false;

	mutex_lock(&ion_global_lock);
	list_for_each_entry_safe(buf, next, &ion_buffers, link) {
		if (buf->refcnt)
			continue;
		if (file_count(buf->dmabuf->file) == 1)
			list_move_tail(&buf->link, &expired);
		else
			retry = true;
	}
	if (retry)
		schedule_delayed_work(&ion_reap_work, HZ);
	mutex_unlock(&ion_global_lock);

	ion_destroy_buffer_list(&expired);
}

static void ion_buf_put(struct ion_compat_buffer *buf)
{
	mutex_lock(&ion_global_lock);
	if (--buf->refcnt) {
		mutex_unlock(&ion_global_lock);
		return;
	}

	/*
	 * The vendor HAL can free its temporary ION handle immediately after
	 * fetching the IOVA. The camera or codec still owns the DMA-BUF and
	 * uses that address asynchronously. Keep the mapping until the
	 * bridge's reference is the last one left.
	 */
	if (buf->mapped && file_count(buf->dmabuf->file) > 1) {
		pr_info_once("t402aa-ion-compat: retaining shared DMA-BUF mapping after ION handle close\n");
		schedule_delayed_work(&ion_reap_work, HZ);
		mutex_unlock(&ion_global_lock);
		return;
	}

	list_del(&buf->link);
	mutex_unlock(&ion_global_lock);
	ion_buf_destroy(buf);
}

static bool ion_iova_range_valid(const struct sg_table *sgt, size_t size, dma_addr_t iova)
{
	struct scatterlist *sg;
	u64 end = (u64)iova + size;
	u64 next = iova;
	unsigned int i;

	if (end <= next || end > (1ULL << 32))
		return false;

	for_each_sgtable_dma_sg(sgt, sg, i) {
		if (sg_dma_address(sg) != next || !sg_dma_len(sg))
			return false;
		next += sg_dma_len(sg);
		if (next >= end)
			return true;
	}
	return false;
}

static int ion_buf_ensure_iova(struct ion_compat_buffer *buf, dma_addr_t *iova_out)
{
	struct device *dev;
	struct dma_buf_attachment *attach;
	struct sg_table *sgt;
	dma_addr_t iova;

	mutex_lock(&ion_global_lock);
	if (buf->mapped) {
		*iova_out = buf->iova;
		mutex_unlock(&ion_global_lock);
		return 0;
	}

	dev = ion_get_m4u_dev_locked();
	if (!dev) {
		mutex_unlock(&ion_global_lock);
		return -ENODEV;
	}

	attach = dma_buf_attach(buf->dmabuf, dev);
	if (IS_ERR(attach)) {
		int err = PTR_ERR(attach);

		mutex_unlock(&ion_global_lock);
		pr_err("t402aa-ion-compat: dma_buf_attach failed: %d\n", err);
		return err;
	}

	sgt = dma_buf_map_attachment_unlocked(attach, DMA_BIDIRECTIONAL);
	if (IS_ERR(sgt)) {
		int err = PTR_ERR(sgt);

		dma_buf_detach(buf->dmabuf, attach);
		mutex_unlock(&ion_global_lock);
		pr_err("t402aa-ion-compat: dma_buf_map_attachment failed: %d\n", err);
		return err;
	}

	iova = sg_dma_address(sgt->sgl);
	if (!ion_iova_range_valid(sgt, buf->size, iova)) {
		dma_buf_unmap_attachment_unlocked(attach, sgt, DMA_BIDIRECTIONAL);
		dma_buf_detach(buf->dmabuf, attach);
		mutex_unlock(&ion_global_lock);
		pr_warn_ratelimited("t402aa-ion-compat: no contiguous 32-bit IOVA for %zu bytes\n",
				    buf->size);
		return -ERANGE;
	}

	buf->attach = attach;
	buf->sgt = sgt;
	buf->iova = iova;
	buf->mapped = true;
	*iova_out = iova;
	mutex_unlock(&ion_global_lock);
	return 0;
}

static int ion_client_add_buf(struct ion_compat_client *client,
			      struct ion_compat_buffer *buf, bool reuse_existing)
{
	struct ion_compat_handle *h;
	int id;

	mutex_lock(&client->lock);
	if (reuse_existing) {
		idr_for_each_entry(&client->handles, h, id) {
			if (h->buf == buf) {
				h->refcnt++;
				mutex_unlock(&client->lock);
				ion_buf_put(buf);
				return id;
			}
		}
	}

	h = kzalloc(sizeof(*h), GFP_KERNEL);
	if (!h) {
		mutex_unlock(&client->lock);
		return -ENOMEM;
	}

	id = idr_alloc(&client->handles, h, 1, INT_MAX, GFP_KERNEL);
	if (id < 0) {
		kfree(h);
		mutex_unlock(&client->lock);
		return id;
	}

	h->id = id;
	h->refcnt = 1;
	h->buf = buf;
	mutex_unlock(&client->lock);
	return id;
}

static struct ion_compat_buffer *ion_client_lookup_buf(struct ion_compat_client *client,
						       int handle_id)
{
	struct ion_compat_handle *h;
	struct ion_compat_buffer *buf = NULL;

	if (handle_id <= 0)
		return NULL;

	mutex_lock(&client->lock);
	h = idr_find(&client->handles, handle_id);
	if (h) {
		buf = h->buf;
		mutex_lock(&ion_global_lock);
		buf->refcnt++;
		mutex_unlock(&ion_global_lock);
	}
	mutex_unlock(&client->lock);
	return buf;
}

static int ion_client_free_handle(struct ion_compat_client *client, int handle_id)
{
	struct ion_compat_handle *h;
	struct ion_compat_buffer *buf = NULL;

	if (handle_id <= 0)
		return -EINVAL;

	mutex_lock(&client->lock);
	h = idr_find(&client->handles, handle_id);
	if (!h) {
		mutex_unlock(&client->lock);
		return -EINVAL;
	}

	if (--h->refcnt == 0) {
		idr_remove(&client->handles, handle_id);
		buf = h->buf;
		kfree(h);
	}
	mutex_unlock(&client->lock);

	if (buf)
		ion_buf_put(buf);
	return 0;
}

static struct dma_buf *ion_alloc_dmabuf(size_t len, unsigned int flags)
{
	bool cached = !!(flags & ION_FLAG_CACHED);
	const char *primary = cached ? "mtk_mm" : "mtk_mm-uncached";
	const char *fallback = cached ? "system" : "system-uncached";
	struct dma_heap *heap;
	struct dma_buf *dmabuf;

	if (len == 0)
		return ERR_PTR(-EINVAL);

	len = PAGE_ALIGN(len);
	heap = dma_heap_find(primary);
	if (!heap)
		heap = dma_heap_find(fallback);
	if (!heap) {
		pr_err("t402aa-ion-compat: dma heap %s/%s not found\n", primary, fallback);
		return ERR_PTR(-ENODEV);
	}

	dmabuf = dma_heap_buffer_alloc(heap, len, O_RDWR | O_CLOEXEC,
				       DMA_HEAP_VALID_HEAP_FLAGS);
	dma_heap_put(heap);
	return dmabuf;
}

static int ion_do_alloc(struct ion_compat_client *client, size_t len,
			unsigned int flags, int *handle_out)
{
	struct dma_buf *dmabuf;
	struct ion_compat_buffer *buf;
	int id;

	dmabuf = ion_alloc_dmabuf(len, flags);
	if (IS_ERR(dmabuf))
		return PTR_ERR(dmabuf);

	buf = ion_buf_get_or_create(dmabuf, flags);
	if (IS_ERR(buf)) {
		dma_buf_put(dmabuf);
		return PTR_ERR(buf);
	}

	id = ion_client_add_buf(client, buf, false);
	if (id < 0) {
		ion_buf_put(buf);
		return id;
	}

	*handle_out = id;
	return 0;
}

static int ion_do_share(struct ion_compat_client *client, int handle_id, int *fd_out)
{
	struct ion_compat_buffer *buf;
	int fd;

	buf = ion_client_lookup_buf(client, handle_id);
	if (!buf)
		return -EINVAL;

	get_dma_buf(buf->dmabuf);
	fd = dma_buf_fd(buf->dmabuf, O_CLOEXEC);
	if (fd < 0)
		dma_buf_put(buf->dmabuf);
	else
		*fd_out = fd;

	ion_buf_put(buf);
	return fd < 0 ? fd : 0;
}

static int ion_do_import(struct ion_compat_client *client, int fd, int *handle_out)
{
	struct dma_buf *dmabuf;
	struct ion_compat_buffer *buf;
	int id;

	dmabuf = dma_buf_get(fd);
	if (IS_ERR(dmabuf))
		return PTR_ERR(dmabuf);

	buf = ion_buf_get_or_create(dmabuf, ION_FLAG_CACHED);
	if (IS_ERR(buf)) {
		dma_buf_put(dmabuf);
		return PTR_ERR(buf);
	}

	id = ion_client_add_buf(client, buf, true);
	if (id < 0) {
		ion_buf_put(buf);
		return id;
	}

	*handle_out = id;
	return 0;
}

static int ion_do_cache_sync(struct ion_compat_buffer *buf, unsigned int sync_type)
{
	switch (sync_type) {
	case ION_CACHE_CLEAN_BY_RANGE:
	case ION_CACHE_CLEAN_BY_RANGE_USE_PA:
	case ION_CACHE_CLEAN_ALL:
		dma_buf_end_cpu_access(buf->dmabuf, DMA_TO_DEVICE);
		break;
	case ION_CACHE_INVALID_BY_RANGE:
	case ION_CACHE_INVALID_BY_RANGE_USE_PA:
	case ION_CACHE_INVALID_ALL:
		dma_buf_begin_cpu_access(buf->dmabuf, DMA_FROM_DEVICE);
		break;
	case ION_CACHE_FLUSH_BY_RANGE:
	case ION_CACHE_FLUSH_BY_RANGE_USE_PA:
	case ION_CACHE_FLUSH_ALL:
	default:
		dma_buf_end_cpu_access(buf->dmabuf, DMA_BIDIRECTIONAL);
		dma_buf_begin_cpu_access(buf->dmabuf, DMA_BIDIRECTIONAL);
		break;
	}
	return 0;
}

static int ion_do_dma_op(struct ion_compat_buffer *buf, unsigned int dma_dir)
{
	enum dma_data_direction dir = DMA_BIDIRECTIONAL;

	if (dma_dir == ION_DMA_FROM_DEVICE)
		dir = DMA_FROM_DEVICE;
	else if (dma_dir == ION_DMA_TO_DEVICE)
		dir = DMA_TO_DEVICE;

	dma_buf_end_cpu_access(buf->dmabuf, dir);
	dma_buf_begin_cpu_access(buf->dmabuf, dir);
	return 0;
}

static int ion_handle_sys_cmd(struct ion_compat_client *client,
			      struct ion_sys_data *data)
{
	struct ion_compat_buffer *buf;
	dma_addr_t iova = 0;
	int ret = 0;

	switch (data->sys_cmd) {
	case ION_SYS_CACHE_SYNC:
		buf = ion_client_lookup_buf(client, data->cache_sync_param.handle);
		if (!buf)
			return -EINVAL;
		ret = ion_do_cache_sync(buf, data->cache_sync_param.sync_type);
		ion_buf_put(buf);
		return ret;

	case ION_SYS_GET_PHYS:
		buf = ion_client_lookup_buf(client, data->get_phys_param.handle);
		if (!buf)
			return -EINVAL;
		ret = ion_buf_ensure_iova(buf, &iova);
		if (!ret) {
			data->get_phys_param.phy_addr = (unsigned long)iova;
			data->get_phys_param.len = buf->size;
		}
		ion_buf_put(buf);
		return ret;

	case ION_SYS_GET_CLIENT:
		data->get_client_param.client = client->client_id;
		return 0;

	case ION_SYS_SET_CLIENT_NAME:
		mutex_lock(&client->lock);
		strscpy(client->name, data->client_name_param.name, sizeof(client->name));
		mutex_unlock(&client->lock);
		return 0;

	case ION_SYS_DMA_OP:
		buf = ion_client_lookup_buf(client, data->dma_param.handle);
		if (!buf)
			return -EINVAL;
		ret = ion_do_dma_op(buf, data->dma_param.dma_dir);
		ion_buf_put(buf);
		return ret;

	case ION_SYS_SET_HANDLE_BACKTRACE:
		return 0;

	default:
		return -EINVAL;
	}
}

static int ion_handle_mm_cmd(struct ion_compat_client *client,
			     struct ion_mm_data *data)
{
	struct ion_compat_buffer *buf;
	dma_addr_t iova = 0;
	int ret = 0;

	switch (data->mm_cmd) {
	case ION_MM_CONFIG_BUFFER:
	case ION_MM_CONFIG_BUFFER_EXT:
		buf = ion_client_lookup_buf(client, data->config_buffer_param.handle);
		if (!buf)
			return -EINVAL;
		mutex_lock(&ion_global_lock);
		buf->module_id = data->config_buffer_param.module_id;
		buf->configured = true;
		mutex_unlock(&ion_global_lock);
		/* Eagerly map M4U IOVA so subsequent GET_PHYS is ready */
		ret = ion_buf_ensure_iova(buf, &iova);
		ion_buf_put(buf);
		return ret;

	case ION_MM_GET_IOVA:
	case ION_MM_GET_IOVA_EXT:
		buf = ion_client_lookup_buf(client, data->get_phys_param.handle);
		if (!buf)
			return -EINVAL;
		ret = ion_buf_ensure_iova(buf, &iova);
		if (!ret) {
			data->get_phys_param.phy_addr = (u64)iova;
			data->get_phys_param.len = buf->size;
		}
		ion_buf_put(buf);
		return ret;

	case ION_MM_SET_DEBUG_INFO:
		buf = ion_client_lookup_buf(client, data->buf_debug_info_param.handle);
		if (!buf)
			return -EINVAL;
		mutex_lock(&ion_global_lock);
		strscpy(buf->dbg_name, data->buf_debug_info_param.dbg_name,
			sizeof(buf->dbg_name));
		buf->dbg_val[0] = data->buf_debug_info_param.value1;
		buf->dbg_val[1] = data->buf_debug_info_param.value2;
		buf->dbg_val[2] = data->buf_debug_info_param.value3;
		buf->dbg_val[3] = data->buf_debug_info_param.value4;
		mutex_unlock(&ion_global_lock);
		ion_buf_put(buf);
		return 0;

	case ION_MM_GET_DEBUG_INFO:
		buf = ion_client_lookup_buf(client, data->buf_debug_info_param.handle);
		if (!buf)
			return -EINVAL;
		mutex_lock(&ion_global_lock);
		strscpy(data->buf_debug_info_param.dbg_name, buf->dbg_name,
			sizeof(data->buf_debug_info_param.dbg_name));
		data->buf_debug_info_param.value1 = buf->dbg_val[0];
		data->buf_debug_info_param.value2 = buf->dbg_val[1];
		data->buf_debug_info_param.value3 = buf->dbg_val[2];
		data->buf_debug_info_param.value4 = buf->dbg_val[3];
		mutex_unlock(&ion_global_lock);
		ion_buf_put(buf);
		return 0;

	case ION_MM_SET_SF_BUF_INFO:
		buf = ion_client_lookup_buf(client, data->sf_buf_info_param.handle);
		if (!buf)
			return -EINVAL;
		mutex_lock(&ion_global_lock);
		memcpy(buf->sf_info, data->sf_buf_info_param.info, sizeof(buf->sf_info));
		mutex_unlock(&ion_global_lock);
		ion_buf_put(buf);
		return 0;

	case ION_MM_GET_SF_BUF_INFO:
		buf = ion_client_lookup_buf(client, data->sf_buf_info_param.handle);
		if (!buf)
			return -EINVAL;
		mutex_lock(&ion_global_lock);
		memcpy(data->sf_buf_info_param.info, buf->sf_info, sizeof(buf->sf_info));
		mutex_unlock(&ion_global_lock);
		ion_buf_put(buf);
		return 0;

	case ION_MM_ACQ_CACHE_POOL:
	case ION_MM_QRY_CACHE_POOL:
		data->pool_info_param.ret = 0;
		return 0;

	default:
		return -EINVAL;
	}
}

static int ion_do_heap_query(void __user *uarg)
{
	static const struct ion_heap_data heaps[] = {
		{ .name = "ion_system_heap", .type = ION_HEAP_TYPE_SYSTEM, .heap_id = 0 },
		{ .name = "ion_mm_heap", .type = ION_HEAP_TYPE_CUSTOM, .heap_id = ION_HEAP_TYPE_MULTIMEDIA },
		{ .name = "ion_fb_heap", .type = ION_HEAP_TYPE_CUSTOM, .heap_id = ION_HEAP_TYPE_FB },
		{ .name = "ion_mm_heap_for_camera", .type = ION_HEAP_TYPE_CUSTOM, .heap_id = ION_HEAP_TYPE_MULTIMEDIA_FOR_CAMERA },
	};
	struct ion_heap_query query;
	u32 to_copy;

	if (copy_from_user(&query, uarg, sizeof(query)))
		return -EFAULT;

	if (!query.heaps) {
		query.cnt = ARRAY_SIZE(heaps);
		if (copy_to_user(uarg, &query, sizeof(query)))
			return -EFAULT;
		return 0;
	}

	to_copy = min_t(u32, query.cnt, ARRAY_SIZE(heaps));
	if (copy_to_user(u64_to_user_ptr(query.heaps), heaps,
			 to_copy * sizeof(struct ion_heap_data)))
		return -EFAULT;

	query.cnt = to_copy;
	if (copy_to_user(uarg, &query, sizeof(query)))
		return -EFAULT;
	return 0;
}

static int ion_compat_open(struct inode *inode, struct file *filp)
{
	struct ion_compat_client *client;

	client = kzalloc(sizeof(*client), GFP_KERNEL);
	if (!client)
		return -ENOMEM;

	mutex_init(&client->lock);
	idr_init(&client->handles);
	client->client_id = atomic_inc_return(&ion_client_seq);
	strscpy(client->name, current->comm, sizeof(client->name));
	filp->private_data = client;
	return 0;
}

static int ion_compat_release(struct inode *inode, struct file *filp)
{
	struct ion_compat_client *client = filp->private_data;
	struct ion_compat_handle *h;
	int id;

	idr_for_each_entry(&client->handles, h, id) {
		ion_buf_put(h->buf);
		kfree(h);
	}
	idr_destroy(&client->handles);
	kfree(client);
	return 0;
}

static long ion_compat_unlocked_ioctl(struct file *filp, unsigned int cmd,
				      unsigned long arg)
{
	struct ion_compat_client *client = filp->private_data;
	void __user *uarg = (void __user *)arg;

	switch (cmd) {
	case ION_IOC_ALLOC: {
		struct ion_allocation_data data;
		int ret;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		ret = ion_do_alloc(client, data.len, data.flags, &data.handle);
		if (ret)
			return ret;
		if (copy_to_user(uarg, &data, sizeof(data)))
			return -EFAULT;
		return 0;
	}
	case ION_IOC_FREE: {
		struct ion_handle_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		return ion_client_free_handle(client, data.handle);
	}
	case ION_IOC_MAP:
	case ION_IOC_SHARE: {
		struct ion_fd_data data;
		int ret;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		ret = ion_do_share(client, data.handle, &data.fd);
		if (ret)
			return ret;
		if (copy_to_user(uarg, &data, sizeof(data)))
			return -EFAULT;
		return 0;
	}
	case ION_IOC_IMPORT: {
		struct ion_fd_data data;
		int ret;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		ret = ion_do_import(client, data.fd, &data.handle);
		if (ret)
			return ret;
		if (copy_to_user(uarg, &data, sizeof(data)))
			return -EFAULT;
		return 0;
	}
	case ION_IOC_SYNC: {
		struct ion_fd_data data;
		struct dma_buf *dmabuf;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		dmabuf = dma_buf_get(data.fd);
		if (IS_ERR(dmabuf))
			return PTR_ERR(dmabuf);
		dma_buf_end_cpu_access(dmabuf, DMA_BIDIRECTIONAL);
		dma_buf_begin_cpu_access(dmabuf, DMA_BIDIRECTIONAL);
		dma_buf_put(dmabuf);
		return 0;
	}
	case ION_IOC_HEAP_QUERY:
		return ion_do_heap_query(uarg);

	case ION_IOC_CUSTOM: {
		struct ion_custom_data custom;
		int ret;

		if (copy_from_user(&custom, uarg, sizeof(custom)))
			return -EFAULT;
		if (custom.cmd == ION_CMD_SYSTEM) {
			struct ion_sys_data sys;

			if (copy_from_user(&sys, (void __user *)custom.arg, sizeof(sys)))
				return -EFAULT;
			ret = ion_handle_sys_cmd(client, &sys);
			if (!ret && copy_to_user((void __user *)custom.arg, &sys, sizeof(sys)))
				return -EFAULT;
			return ret;
		}
		if (custom.cmd == ION_CMD_MULTIMEDIA) {
			struct ion_mm_data mm;

			if (copy_from_user(&mm, (void __user *)custom.arg, sizeof(mm)))
				return -EFAULT;
			ret = ion_handle_mm_cmd(client, &mm);
			if (!ret && copy_to_user((void __user *)custom.arg, &mm, sizeof(mm)))
				return -EFAULT;
			return ret;
		}
		return -EINVAL;
	}
	default:
		pr_warn_ratelimited("t402aa-ion-compat: unsupported ioctl 0x%x\n", cmd);
		return -ENOTTY;
	}
}

#ifdef CONFIG_COMPAT
static long ion_compat_ioctl32(struct file *filp, unsigned int cmd,
			       unsigned long arg)
{
	struct ion_compat_client *client = filp->private_data;
	void __user *uarg = compat_ptr(arg);

	switch (cmd) {
	case COMPAT_ION_IOC_ALLOC: {
		struct compat_ion_allocation_data data32;
		int handle = 0;
		int ret;

		if (copy_from_user(&data32, uarg, sizeof(data32)))
			return -EFAULT;
		ret = ion_do_alloc(client, data32.len, data32.flags, &handle);
		if (ret)
			return ret;
		data32.handle = handle;
		if (copy_to_user(uarg, &data32, sizeof(data32)))
			return -EFAULT;
		return 0;
	}
	case COMPAT_ION_IOC_FREE: {
		struct compat_ion_handle_data data32;

		if (copy_from_user(&data32, uarg, sizeof(data32)))
			return -EFAULT;
		return ion_client_free_handle(client, data32.handle);
	}
	case COMPAT_ION_IOC_CUSTOM: {
		struct compat_ion_custom_data custom32;
		void __user *subarg;
		int ret;

		if (copy_from_user(&custom32, uarg, sizeof(custom32)))
			return -EFAULT;
		subarg = compat_ptr(custom32.arg);

		if (custom32.cmd == ION_CMD_SYSTEM) {
			struct compat_ion_sys_data sys32;
			struct ion_sys_data sys;

			memset(&sys, 0, sizeof(sys));
			if (copy_from_user(&sys32, subarg, sizeof(sys32)))
				return -EFAULT;
			sys.sys_cmd = sys32.sys_cmd;
			switch (sys32.sys_cmd) {
			case ION_SYS_CACHE_SYNC:
				sys.cache_sync_param.handle = sys32.cache_sync_param.handle;
				sys.cache_sync_param.va = compat_ptr(sys32.cache_sync_param.va);
				sys.cache_sync_param.size = sys32.cache_sync_param.size;
				sys.cache_sync_param.sync_type = sys32.cache_sync_param.sync_type;
				sys.cache_sync_param.iova = sys32.cache_sync_param.iova;
				break;
			case ION_SYS_GET_PHYS:
				sys.get_phys_param.handle = sys32.get_phys_param.handle;
				sys.get_phys_param.phy_addr = sys32.get_phys_param.phy_addr;
				sys.get_phys_param.len = sys32.get_phys_param.len;
				break;
			case ION_SYS_GET_CLIENT:
				sys.get_client_param.client = sys32.get_client_param.client;
				break;
			case ION_SYS_SET_CLIENT_NAME:
				memcpy(sys.client_name_param.name, sys32.client_name_param.name,
				       sizeof(sys.client_name_param.name));
				break;
			case ION_SYS_DMA_OP:
				sys.dma_param.handle = sys32.dma_param.handle;
				sys.dma_param.va = compat_ptr(sys32.dma_param.va);
				sys.dma_param.size = sys32.dma_param.size;
				sys.dma_param.dma_type = sys32.dma_param.dma_type;
				sys.dma_param.dma_dir = sys32.dma_param.dma_dir;
				break;
			default:
				break;
			}

			ret = ion_handle_sys_cmd(client, &sys);
			if (ret)
				return ret;

			if (sys32.sys_cmd == ION_SYS_GET_PHYS) {
				sys32.get_phys_param.phy_addr = (compat_uint_t)sys.get_phys_param.phy_addr;
				sys32.get_phys_param.len = (compat_size_t)sys.get_phys_param.len;
				if (copy_to_user(subarg, &sys32, sizeof(sys32)))
					return -EFAULT;
			} else if (sys32.sys_cmd == ION_SYS_GET_CLIENT) {
				sys32.get_client_param.client = sys.get_client_param.client;
				if (copy_to_user(subarg, &sys32, sizeof(sys32)))
					return -EFAULT;
			}
			return 0;
		}

		if (custom32.cmd == ION_CMD_MULTIMEDIA) {
			struct compat_ion_mm_data mm32;
			struct ion_mm_data mm;

			memset(&mm, 0, sizeof(mm));
			if (copy_from_user(&mm32, subarg, sizeof(mm32)))
				return -EFAULT;
			mm.mm_cmd = mm32.mm_cmd;
			switch (mm32.mm_cmd) {
			case ION_MM_CONFIG_BUFFER:
			case ION_MM_CONFIG_BUFFER_EXT:
				mm.config_buffer_param.handle = mm32.config_buffer_param.handle;
				mm.config_buffer_param.module_id = mm32.config_buffer_param.module_id;
				mm.config_buffer_param.security = mm32.config_buffer_param.security;
				mm.config_buffer_param.coherent = mm32.config_buffer_param.coherent;
				mm.config_buffer_param.reserve_iova_start = mm32.config_buffer_param.reserve_iova_start;
				mm.config_buffer_param.reserve_iova_end = mm32.config_buffer_param.reserve_iova_end;
				break;
			case ION_MM_GET_IOVA:
			case ION_MM_GET_IOVA_EXT:
				mm.get_phys_param.handle = mm32.get_phys_param.handle;
				mm.get_phys_param.module_id = mm32.get_phys_param.module_id;
				mm.get_phys_param.security = mm32.get_phys_param.security;
				mm.get_phys_param.coherent = mm32.get_phys_param.coherent;
				mm.get_phys_param.reserve_iova_start = mm32.get_phys_param.reserve_iova_start;
				mm.get_phys_param.reserve_iova_end = mm32.get_phys_param.reserve_iova_end;
				break;
			case ION_MM_SET_DEBUG_INFO:
			case ION_MM_GET_DEBUG_INFO:
				mm.buf_debug_info_param.handle = mm32.buf_debug_info_param.handle;
				memcpy(mm.buf_debug_info_param.dbg_name, mm32.buf_debug_info_param.dbg_name,
				       sizeof(mm.buf_debug_info_param.dbg_name));
				mm.buf_debug_info_param.value1 = mm32.buf_debug_info_param.value1;
				mm.buf_debug_info_param.value2 = mm32.buf_debug_info_param.value2;
				mm.buf_debug_info_param.value3 = mm32.buf_debug_info_param.value3;
				mm.buf_debug_info_param.value4 = mm32.buf_debug_info_param.value4;
				break;
			case ION_MM_SET_SF_BUF_INFO:
			case ION_MM_GET_SF_BUF_INFO:
				mm.sf_buf_info_param.handle = mm32.sf_buf_info_param.handle;
				memcpy(mm.sf_buf_info_param.info, mm32.sf_buf_info_param.info,
				       sizeof(mm.sf_buf_info_param.info));
				break;
			default:
				break;
			}

			ret = ion_handle_mm_cmd(client, &mm);
			if (ret)
				return ret;

			if (mm32.mm_cmd == ION_MM_GET_IOVA || mm32.mm_cmd == ION_MM_GET_IOVA_EXT) {
				mm32.get_phys_param.phy_addr = mm.get_phys_param.phy_addr;
				mm32.get_phys_param.len = (compat_size_t)mm.get_phys_param.len;
				if (copy_to_user(subarg, &mm32, sizeof(mm32)))
					return -EFAULT;
			} else if (mm32.mm_cmd == ION_MM_GET_DEBUG_INFO) {
				memcpy(mm32.buf_debug_info_param.dbg_name,
				       mm.buf_debug_info_param.dbg_name,
				       sizeof(mm32.buf_debug_info_param.dbg_name));
				mm32.buf_debug_info_param.value1 = mm.buf_debug_info_param.value1;
				mm32.buf_debug_info_param.value2 = mm.buf_debug_info_param.value2;
				mm32.buf_debug_info_param.value3 = mm.buf_debug_info_param.value3;
				mm32.buf_debug_info_param.value4 = mm.buf_debug_info_param.value4;
				if (copy_to_user(subarg, &mm32, sizeof(mm32)))
					return -EFAULT;
			} else if (mm32.mm_cmd == ION_MM_GET_SF_BUF_INFO) {
				memcpy(mm32.sf_buf_info_param.info, mm.sf_buf_info_param.info,
				       sizeof(mm32.sf_buf_info_param.info));
				if (copy_to_user(subarg, &mm32, sizeof(mm32)))
					return -EFAULT;
			} else if (mm32.mm_cmd == ION_MM_ACQ_CACHE_POOL ||
				   mm32.mm_cmd == ION_MM_QRY_CACHE_POOL) {
				mm32.pool_info_param.ret = mm.pool_info_param.ret;
				if (copy_to_user(subarg, &mm32, sizeof(mm32)))
					return -EFAULT;
			}
			return 0;
		}
		return -EINVAL;
	}
	case ION_IOC_MAP:
	case ION_IOC_SHARE:
	case ION_IOC_IMPORT:
	case ION_IOC_SYNC:
	case ION_IOC_HEAP_QUERY:
		return ion_compat_unlocked_ioctl(filp, cmd, (unsigned long)uarg);
	default:
		pr_warn_ratelimited("t402aa-ion-compat: unsupported compat ioctl 0x%x\n", cmd);
		return -ENOTTY;
	}
}
#endif

static const struct file_operations ion_compat_fops = {
	.owner = THIS_MODULE,
	.open = ion_compat_open,
	.release = ion_compat_release,
	.unlocked_ioctl = ion_compat_unlocked_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl = ion_compat_ioctl32,
#endif
};

static struct miscdevice ion_compat_misc = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "ion",
	.fops = &ion_compat_fops,
	.mode = 0666,
};

static int __init ion_compat_init(void)
{
	int ret = misc_register(&ion_compat_misc);

	if (ret) {
		pr_err("t402aa-ion-compat: misc_register failed: %d\n", ret);
		return ret;
	}
	pr_info("t402aa-ion-compat: registered /dev/ion compatibility bridge\n");
	return 0;
}

static void __exit ion_compat_exit(void)
{
	LIST_HEAD(expired);

	misc_deregister(&ion_compat_misc);
	cancel_delayed_work_sync(&ion_reap_work);

	mutex_lock(&ion_global_lock);
	list_splice_init(&ion_buffers, &expired);
	mutex_unlock(&ion_global_lock);
	ion_destroy_buffer_list(&expired);
	if (ion_m4u_dev)
		put_device(ion_m4u_dev);
}

module_init(ion_compat_init);
module_exit(ion_compat_exit);

MODULE_DESCRIPTION("Legacy MediaTek /dev/ion compatibility bridge over Linux 6.12 DMA-BUF heaps and M4U");
MODULE_LICENSE("GPL");
