// SPDX-License-Identifier: GPL-2.0
/*
 * xpeng 5.10 bring-up: /dev/ion for the lahaina (5.4-era) vendor blobs.
 *
 * The LOS vendor libraries (libQSEEComAPI, keymaster, gatekeeper, fastrpc,
 * sensors, ...) still allocate through libion with the msm ION heap ids,
 * while 5.10 only has dma-buf heaps. This implements the modern ION ABI
 * (ABI_VERSION, HEAP_QUERY, NEW_ALLOC) on top of the qcom dma-buf heaps:
 * an allocation with heap mask BIT(id) is served by the matching dma-heap
 * and returned as a dma-buf fd, which the 5.10 drivers (qseecom, fastrpc)
 * accept directly. Every other ioctl, including the legacy ION_IOC_FREE,
 * returns -ENOTTY so libion picks the modern path.
 */
#include <linux/dma-buf.h>
#include <linux/dma-heap.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/uaccess.h>

#define ION_IOC_MAGIC		'I'
#define ION_FLAG_CACHED		1

struct ion_new_allocation_data {
	__u64 len;
	__u32 heap_id_mask;
	__u32 flags;
	__u32 fd;
	__u32 unused;
};

struct ion_heap_data {
	char name[32];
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

#define ION_IOC_NEW_ALLOC	_IOWR(ION_IOC_MAGIC, 0, struct ion_new_allocation_data)
#define ION_IOC_HEAP_QUERY	_IOWR(ION_IOC_MAGIC, 8, struct ion_heap_query)
#define ION_IOC_ABI_VERSION	_IOR(ION_IOC_MAGIC, 9, __u32)

#define ION_HEAP_TYPE_SYSTEM	0
#define ION_HEAP_TYPE_DMA	4

/* msm ION heap id (bit number) -> qcom dma-buf heap (5.4 msm_ion_heaps.h) */
static const struct {
	u32 id;
	u32 type;
	const char *cached;
	const char *uncached;
} ion_map[] = {
	{  1, ION_HEAP_TYPE_DMA,    "qcom,qseecom-ta",	NULL },
	{  3, ION_HEAP_TYPE_DMA,    "qcom,display",	NULL },
	{  4, ION_HEAP_TYPE_DMA,    "qcom,adsp",	NULL },
	{  5, ION_HEAP_TYPE_DMA,    "qcom,audio-ml",	NULL },
	{  6, ION_HEAP_TYPE_DMA,    "qcom,user-contig",	NULL },
	{  7, ION_HEAP_TYPE_DMA,    "qcom,qseecom",	NULL },
	{ 14, ION_HEAP_TYPE_DMA,    "qcom,sp-hlos",	NULL },
	{ 25, ION_HEAP_TYPE_SYSTEM, "qcom,system",	"qcom,system-uncached" },
};

static struct dma_heap *ion_compat_heap(u32 mask, u32 flags, u32 *id)
{
	struct dma_heap *heap;
	const char *name;
	int i;

	for (i = 0; i < ARRAY_SIZE(ion_map); i++) {
		if (!(mask & BIT(ion_map[i].id)))
			continue;
		name = ion_map[i].cached;
		if (!(flags & ION_FLAG_CACHED) && ion_map[i].uncached)
			name = ion_map[i].uncached;
		heap = dma_heap_find(name);
		if (!heap && name != ion_map[i].cached)
			heap = dma_heap_find(ion_map[i].cached);
		if (heap) {
			*id = ion_map[i].id;
			return heap;
		}
	}
	return NULL;
}

static long ion_compat_alloc(void __user *arg)
{
	struct ion_new_allocation_data data;
	struct dma_heap *heap;
	struct dma_buf *buf;
	u32 id;
	int fd;

	if (copy_from_user(&data, arg, sizeof(data)))
		return -EFAULT;
	if (!data.len)
		return -EINVAL;

	heap = ion_compat_heap(data.heap_id_mask, data.flags, &id);
	if (!heap) {
		pr_warn_ratelimited("ion_compat: no heap for mask %#x (%s)\n",
				    data.heap_id_mask, current->comm);
		return -ENODEV;
	}

	buf = dma_heap_buffer_alloc(heap, PAGE_ALIGN(data.len),
				    O_RDWR | O_CLOEXEC, 0);
	dma_heap_put(heap);
	if (IS_ERR(buf)) {
		pr_warn_ratelimited("ion_compat: %llu bytes from heap %u failed: %ld (%s)\n",
				    data.len, id, PTR_ERR(buf), current->comm);
		return PTR_ERR(buf);
	}

	fd = dma_buf_fd(buf, O_CLOEXEC);
	if (fd < 0) {
		dma_buf_put(buf);
		return fd;
	}
	data.fd = fd;
	if (copy_to_user(arg, &data, sizeof(data)))
		return -EFAULT;
	return 0;
}

static long ion_compat_query(void __user *arg)
{
	struct ion_heap_data __user *out;
	struct ion_heap_query query;
	struct ion_heap_data hd;
	struct dma_heap *heap;
	u32 n = 0;
	int i;

	if (copy_from_user(&query, arg, sizeof(query)))
		return -EFAULT;
	out = u64_to_user_ptr(query.heaps);

	for (i = 0; i < ARRAY_SIZE(ion_map); i++) {
		heap = dma_heap_find(ion_map[i].cached);
		if (!heap)
			continue;
		dma_heap_put(heap);
		if (out && n < query.cnt) {
			memset(&hd, 0, sizeof(hd));
			strscpy(hd.name, ion_map[i].cached, sizeof(hd.name));
			hd.type = ion_map[i].type;
			hd.heap_id = ion_map[i].id;
			if (copy_to_user(&out[n], &hd, sizeof(hd)))
				return -EFAULT;
		}
		n++;
	}
	query.cnt = out ? min(n, query.cnt) : n;
	if (copy_to_user(arg, &query, sizeof(query)))
		return -EFAULT;
	return 0;
}

static long ion_compat_ioctl(struct file *file, unsigned int cmd,
			     unsigned long arg)
{
	u32 version = 3;

	switch (cmd) {
	case ION_IOC_NEW_ALLOC:
		return ion_compat_alloc((void __user *)arg);
	case ION_IOC_HEAP_QUERY:
		return ion_compat_query((void __user *)arg);
	case ION_IOC_ABI_VERSION:
		return put_user(version, (u32 __user *)arg);
	default:
		return -ENOTTY;
	}
}

static const struct file_operations ion_compat_fops = {
	.owner		= THIS_MODULE,
	.unlocked_ioctl	= ion_compat_ioctl,
	.compat_ioctl	= ion_compat_ioctl,
};

static struct miscdevice ion_compat_dev = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "ion",
	.fops	= &ion_compat_fops,
	.mode	= 0666,
};

module_misc_device(ion_compat_dev);
MODULE_LICENSE("GPL v2");
MODULE_IMPORT_NS(DMA_BUF);
