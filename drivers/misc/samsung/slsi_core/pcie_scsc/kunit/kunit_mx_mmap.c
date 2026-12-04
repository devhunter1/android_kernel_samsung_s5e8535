#include <kunit/test.h>
#ifdef CONFIG_SOC_S5E9965
#include "../platform_mif_s6165.h"
#endif
#ifdef CONFIG_SOC_S5E8825
#include "../platform_mif_s5e8825.h"
#endif
#ifdef CONFIG_SOC_S5E8535
#include "../platform_mif_s5e8535.h"
#endif
#ifdef CONFIG_WLBT_REFACTORY
#include "../platform_mif.h"
#endif
#include <linux/platform_device.h>

#define copy_from_user(args...)			(0)
#define remap_pfn_range(args...)		(0)
#define gdb_transport_send(args...)		((void *)0)
#define wake_up_interruptible(args...)	(0)
#define wait_event_interruptible(args...)	(-1)
#define poll_wait(args...)			((void *)0)
#define kfifo_is_empty(args...)			(1)
#define scsc_mx_service_claim(args...)	(0)

struct mx_mmap_dev *test_alloc_mx_dev(struct kunit *test)
{
	struct scsc_mif_abs *scscmif;
	struct mx_mmap_dev *mx_dev;
	struct platform_device pdev;
	struct device dev;
	struct platform_mif *platform;

	pdev.dev = dev;
	set_test_in_platform_mif(test);
	set_property(0x99);
	scscmif = get_mif();

	mx_dev = kunit_kzalloc(test, sizeof(*mx_dev), GFP_KERNEL);
	mx_dev->mif_abs = scscmif;
	mx_dev->gdb_transport = kunit_kzalloc(test, sizeof(struct gdb_transport), GFP_KERNEL);

	platform = container_of(scscmif, struct platform_mif, interface);
	// platform_mif_map(scscmif, 0x00);

	return mx_dev;
}

struct cdev *get_cdev(struct mx_mmap_dev *mmap_dev)
{
	return &mmap_dev->cdev;
}

struct scsc_mif_abs *get_scsc_mif(struct mx_mmap_dev *mmap_dev)
{
	return mmap_dev->mif_abs;
}

static ssize_t mx_gdb_write(struct file *filp, const char __user *ubuf, size_t len, loff_t *offset);
ssize_t (*fp_mx_gdb_write)(struct file *filp, const char __user *ubuf, size_t len, loff_t *offset) = &mx_gdb_write;

static ssize_t mx_gdb_read(struct file *filp, char __user *buf, size_t len, loff_t *offset);
ssize_t (*fp_mx_gdb_read)(struct file *filp, char __user *buf, size_t len, loff_t *offset) = &mx_gdb_read;

static unsigned int mx_gdb_poll(struct file *filp, poll_table *wait);
unsigned int (*fp_mx_gdb_poll)(struct file *filp, poll_table *wait) = &mx_gdb_poll;

static void __exit mx_mmap_cleanup(void);
void (*fp_mx_mmap_cleanup)(void) = &mx_mmap_cleanup;

static int mx_mmap_mmap(struct file *filp, struct vm_area_struct *vma);
int (*fp_mx_mmap_mmap)(struct file *filp, struct vm_area_struct *vma) = &mx_mmap_mmap;

static void scsc_mx_mmap_module_probe(struct scsc_mif_mmap_driver *abs_driver, struct scsc_mif_abs *mif_abs);
void (*fp_scsc_mx_mmap_module_probe)(struct scsc_mif_mmap_driver *abs_driver, struct scsc_mif_abs *mif_abs) = &scsc_mx_mmap_module_probe;

static int mx_mmap_open(struct inode *inode, struct file *filp);
int (*fp_mx_mmap_open)(struct inode *inode, struct file *filp) = &mx_mmap_open;

static int mx_mmap_release(struct inode *inode, struct file *filp);
int (*fp_mx_mmap_release)(struct inode *inode, struct file *filp) = &mx_mmap_release;

static int mx_gdb_open(struct inode *inode, struct file *filp);
int (*fp_mx_gdb_open)(struct inode *inode, struct file *filp) = &mx_gdb_open;

static int gdb_read_callback(const void *message, size_t length, void *data);
int (*fp_gdb_read_callback)(const void *message, size_t length, void *data) = &gdb_read_callback;

static int mx_gdb_release(struct inode *inode, struct file *filp);
int (*fp_mx_gdb_release)(struct inode *inode, struct file *filp) = &mx_gdb_release;

static void client_gdb_probe(struct gdb_transport_client *gdb_client, struct gdb_transport *gdb_transport, char *dev_uid);
void (*fp_client_gdb_probe)(struct gdb_transport_client *gdb_client, struct gdb_transport *gdb_transport, char *dev_uid) = &client_gdb_probe;

static void client_gdb_remove(struct gdb_transport_client *gdb_client, struct gdb_transport *gdb_transport);
void (*fp_client_gdb_remove)(struct gdb_transport_client *gdb_client, struct gdb_transport *gdb_transport) = &client_gdb_remove;

static void scsc_mx_mmap_module_remove(struct scsc_mif_abs *mif_abs);
void (*fp_scsc_mx_mmap_module_remove)(struct scsc_mif_abs *mif_abs) = &scsc_mx_mmap_module_remove;

static int mx_ramrp_open(struct inode *inode, struct file *filp);
int (*fp_mx_ramrp_open)(struct inode *inode, struct file *filp) = &mx_ramrp_open;

static int mx_ramrp_mmap(struct file *filp, struct vm_area_struct *vma);
int (*fp_mx_ramrp_mmap)(struct file *filp, struct vm_area_struct *vma) = &mx_ramrp_mmap;

static ssize_t mx_ramrp_read(struct file *filp, char __user *buff, size_t count, loff_t *f_pos);
ssize_t (*fp_mx_ramrp_read)(struct file *filp, char __user *buff, size_t count, loff_t *f_pos) = &mx_ramrp_read;

static int mx_ramrp_release(struct inode *inode, struct file *filp);
int (*fp_mx_ramrp_release)(struct inode *inode, struct file *filp) = &mx_ramrp_release;

static void scsc_mx_ramrp_module_remove(struct scsc_mif_abs *mif_abs);
void (*fp_scsc_mx_ramrp_module_remove)(struct scsc_mif_abs *mif_abs) = &scsc_mx_ramrp_module_remove;
