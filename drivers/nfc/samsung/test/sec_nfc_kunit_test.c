#include <kunit/test.h>
#include <linux/cdev.h>

#define gpio_request dummy_gpio_request
#define gpiod_set_raw_value dummy_gpiod_set_raw_value
#define msleep dummy_msleep
#define irq_set_irq_wake dummy_irq_set_irq_wake

#include "../sec_nfc.c"

MODULE_IMPORT_NS(EXPORTED_FOR_KUNIT_TESTING);

struct file *mock_file;
static struct sec_nfc_info *mock_nfc_info;
static struct sec_nfc_i2c_info *mock_nfc_i2c_info;
static int gpio_val;
static int irq_state;
struct i2c_client *mock_i2c_dev;

int dummy_gpio_request(unsigned gpio, const char *label)
{
	return 0;
}

void dummy_gpiod_set_raw_value(struct gpio_desc *desc, int value)
{
	gpio_val = value;
	printk("%s is called!! gpio_val is %d", __func__, gpio_val);
}

void dummy_msleep(unsigned int msecs)
{
	printk("%d msec sleep", msecs);
}

int dummy_irq_set_irq_wake(unsigned int irq, unsigned int on)
{
	irq_state = on;
	return 0;
}

static int nfc_test_init(struct kunit *test)
{
    int ret = 0;
	mock_file =kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	mock_nfc_info = kunit_kzalloc(test, sizeof(struct sec_nfc_info), GFP_KERNEL);
	mock_nfc_info->pdata = kunit_kzalloc(test, sizeof(struct sec_nfc_platform_data), GFP_KERNEL);
	mock_nfc_info->dev = kunit_kzalloc(test, sizeof(struct device),GFP_KERNEL);
	mock_nfc_i2c_info = kunit_kzalloc(test, sizeof(struct sec_nfc_i2c_info), GFP_KERNEL);
	mock_i2c_dev = kunit_kzalloc(test,sizeof(struct i2c_client),GFP_KERNEL);
	memcpy(&mock_nfc_info->i2c_info, mock_nfc_i2c_info, sizeof(struct sec_nfc_i2c_info));
	mutex_init(&mock_nfc_info->i2c_info.read_mutex);
	wake_lock_init(&mock_nfc_info->nfc_wake_lock, WAKE_LOCK_SUSPEND, "nfc_wake_lock");

	mock_nfc_info->i2c_info.i2c_dev = kunit_kzalloc(test, sizeof(struct i2c_client), GFP_KERNEL);
	// mock_nfc_info->i2c_info.i2c_dev->irq;
	


    return ret;
}

static void nfc_test_exit(struct kunit *test)
{

}

static void sec_nfc_set_mode_test(struct kunit *test)
{
	printk("%s start!!", __func__);
	mock_nfc_info->pdata->firm = 1;
	mock_nfc_info->pdata->ven = 1;

	sec_nfc_set_mode(mock_nfc_info, SEC_NFC_MODE_COUNT);
	KUNIT_ASSERT_EQ(test, gpio_val, SEC_NFC_PW_ON);
}

// static void sec_nfc_read_test(struct kunit *test)
// {
// 	printk("%s start!!  1", __func__);
// 	mock_file->private_data=mock_nfc_info;
// 	struct device *mock_dev=kunit_kzalloc(test, sizeof(*mock_dev),GFP_KERNEL);
// 	dev_set_name(mock_dev,"sec_nfc_mock_dev");

// 	mock_nfc_info->dev=mock_dev;
// 	mock_nfc_info-> i2c_info.i2c_dev =mock_i2c_dev;
// 	char *mock_kernel_buf;
// 	char __user *mock_user_buf;
// 	ssize_t ret;
// 	loff_t pos =0;
// 	// memset(&mock_nfc_info, 0, sizeof(mock_nfc_info));

//     mock_nfc_info->mode = 3;

// 	mock_nfc_info->i2c_info.buf=kunit_kzalloc(test,128,GFP_KERNEL);
	
// 	mock_nfc_info->i2c_info.buf[0]=0xAB;
// 	mock_nfc_info->i2c_info.buflen=1;
// 	mock_kernel_buf=kunit_kzalloc(test, 16, GFP_KERNEL);
// 	mock_user_buf=(char __user*)mock_kernel_buf;

// 	struct i2c_algorithm *mock_algo;
// 	struct i2c_adapter *mock_adapter;
// 	mock_algo=kunit_kzalloc(test,sizeof(*mock_adapter),GFP_KERNEL);
// 	mock_adapter=kunit_kzalloc(test,sizeof(*mock_adapter),GFP_KERNEL);
// 	mock_adapter->algo=mock_algo;
// 	mock_nfc_info->i2c_info.i2c_dev->adapter=mock_adapter;

// 	kunit_info(test, "mock_kernel_buf = %px\n",mock_nfc_info->i2c_info.buf);
// 	kunit_info(test, "mock_kernel_buf = %px\n",mock_nfc_info->i2c_info.i2c_dev);
// 	kunit_info(test, "mock_kernel_buf = %px\n",mock_nfc_info->i2c_info.i2c_dev->adapter);
// 	kunit_info(test, "mock_kernel_buf = %px\n",mock_nfc_info->i2c_info.i2c_dev->adapter->algo);

// 	KUNIT_ASSERT_NOT_NULL(test, mock_nfc_info->i2c_info.i2c_dev);
// 	printk("%s start!!  6.5", __func__);

// 	ret=sec_nfc_read(mock_file,mock_user_buf,1,&pos);
// 	printk("%s start!!  7", __func__);


// 	KUNIT_ASSERT_EQ(test, ret, 1);
// 	printk("%s start!!  8", __func__);

// 	KUNIT_ASSERT_EQ(test, mock_kernel_buf[0], 0xAB);
// 	printk("%s start!!  9", __func__);
	
// }

static void sec_nfc_open_test(struct kunit *test)
{
	printk("%s start!!", __func__);

    struct inode *mock_inode;
    struct sec_nfc_platform_data *mock_pdata;
    struct device *mock_dev;
    struct cdev *mock_cdev;
    int mock_ret;

    mock_inode=kunit_kzalloc(test, sizeof(struct inode), GFP_KERNEL);
	mock_cdev=kunit_kzalloc(test,sizeof(struct cdev),GFP_KERNEL);
	mock_dev=kunit_kzalloc(test,sizeof(struct device),GFP_KERNEL);
	mock_pdata=kunit_kzalloc(test,sizeof(struct sec_nfc_platform_data),GFP_KERNEL);
	mock_nfc_info->dev=mock_dev;
	mock_nfc_info->pdata=mock_pdata;
	mock_pdata->pvdd_en=1;

	mutex_init(&mock_nfc_info->mutex);

	mock_file->private_data=&mock_nfc_info->miscdev;

	mock_ret=sec_nfc_open(mock_inode, mock_file);
	KUNIT_ASSERT_EQ(test, mock_ret, 0);
}

static void sec_nfc_close_test(struct kunit *test)
{
	printk("%s start!!", __func__);

    struct inode *mock_inode;
    struct sec_nfc_platform_data *mock_pdata;
    struct device *mock_dev;
    struct cdev *mock_cdev;
    int mock_ret;

    mock_inode=kunit_kzalloc(test, sizeof(struct inode), GFP_KERNEL);
	mock_cdev=kunit_kzalloc(test,sizeof(struct cdev),GFP_KERNEL);
	mock_dev=kunit_kzalloc(test,sizeof(struct device),GFP_KERNEL);
	mock_pdata=kunit_kzalloc(test,sizeof(struct sec_nfc_platform_data),GFP_KERNEL);
	mock_nfc_info->dev=mock_dev;
	mock_nfc_info->pdata=mock_pdata;
	mock_pdata->pvdd_en=1;

	mutex_init(&mock_nfc_info->mutex);

	mock_file->private_data=&mock_nfc_info->miscdev;

	mock_ret=sec_nfc_close(mock_inode, mock_file);
	KUNIT_ASSERT_EQ(test, mock_ret, 0);
}

static void sec_nfc_probe_test(struct kunit *test)
{
	printk("%s start!!", __func__);
	int mock_ret;
	struct i2c_adapter *mock_adapter;
	struct device *mock_dev;
	mock_adapter=kunit_kzalloc(test,sizeof(struct i2c_adapter),GFP_KERNEL);
	mock_dev=kunit_kzalloc(test,sizeof(struct device),GFP_KERNEL);
	mock_i2c_dev->adapter=mock_adapter;
	mock_i2c_dev->dev=*mock_dev;
	mock_i2c_dev->irq=123;
	mock_ret=sec_nfc_probe(mock_i2c_dev);

	KUNIT_ASSERT_EQ(test, mock_ret, -12);
}

static struct kunit_case nfc_test_cases[]={
	KUNIT_CASE(sec_nfc_set_mode_test),
	KUNIT_CASE(sec_nfc_open_test),
	KUNIT_CASE(sec_nfc_close_test),
	KUNIT_CASE(sec_nfc_probe_test),
	{}
};



static struct kunit_suite nfc_test_suite = {
	.name = "nfc_exynos",
	.init = nfc_test_init,
	.exit = nfc_test_exit,
	.test_cases = nfc_test_cases,
};

kunit_test_suites(&nfc_test_suite);

MODULE_LICENSE("GPL");