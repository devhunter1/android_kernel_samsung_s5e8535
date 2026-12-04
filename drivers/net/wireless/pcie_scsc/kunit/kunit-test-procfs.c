#include <kunit/test.h>
#include "kunit-common.h"

#include "kunit-mock-kernel.h"
#include "kunit-mock-mlme.h"
#include "kunit-mock-traffic_monitor.h"
#include "kunit-mock-ioctl.h"
#include "kunit-mock-nl80211_vendor_nan.h"
#include "kunit-mock-cac.h"
#include "../procfs.c"

/* test */
static void test_slsi_procfs_open_file_generic(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct proc_inode *pinode = kunit_kzalloc(test, sizeof(struct proc_inode), GFP_KERNEL);
	pinode->pde = kunit_kzalloc(test, sizeof(struct proc_dir_entry), GFP_KERNEL);

	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_open_file_generic(&pinode->vfs_inode, fp));
}

static void test_slsi_procfs_throughput_stats_read(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct hip_priv *priv;
	char __user user_buf[100];
	loff_t ppos = 0;
	int iface;

	priv = kunit_kzalloc(test, sizeof(struct hip_priv), GFP_KERNEL);
	priv->hip = &(sdev->hip);
	sdev->hip.hip_priv = priv;
	fp->private_data = (void *)sdev;

	SLSI_MUTEX_INIT(sdev->netdev_add_remove_mutex);
	ndev_vif->activated = true;
	KUNIT_EXPECT_EQ(test, 1, slsi_procfs_throughput_stats_read(fp, user_buf, 10, &ppos));
}

static void test_negative_slsi_procfs_throughput_stats_read_no_mibs(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct hip_priv *priv;
	char __user user_buf[100];
	loff_t ppos = 0;
	int iface;

	priv = kunit_kzalloc(test, sizeof(struct hip_priv), GFP_KERNEL);
	priv->hip = &(sdev->hip);
	sdev->hip.hip_priv = priv;
	fp->private_data = (void *)sdev;
	sdev->recovery_status = 0xFAC;

	SLSI_MUTEX_INIT(sdev->netdev_add_remove_mutex);
	ndev_vif->activated = true;
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_throughput_stats_read(fp, user_buf, 10, &ppos));
}

static void test_negative_slsi_procfs_throughput_stats_read_not_activated(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct hip_priv *priv;
	char __user user_buf[100];
	loff_t ppos = 0;
	int iface;

	priv = kunit_kzalloc(test, sizeof(struct hip_priv), GFP_KERNEL);
	priv->hip = &(sdev->hip);
	sdev->hip.hip_priv = priv;
	fp->private_data = (void *)sdev;

	SLSI_MUTEX_INIT(sdev->netdev_add_remove_mutex);
	ndev_vif->activated = false;
	KUNIT_EXPECT_EQ(test, 1, slsi_procfs_throughput_stats_read(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_sta_bss_read(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct hip_priv *priv;
	struct cfg80211_bss sta_bss;
	char __user user_buf[100];
	loff_t ppos = 0;
	int iface;

	priv = kunit_kzalloc(test, sizeof(struct hip_priv), GFP_KERNEL);
	priv->hip = &(sdev->hip);
	sdev->hip.hip_priv = priv;
	fp->private_data = (void *)sdev;
	SLSI_MUTEX_INIT(ndev_vif->vif_mutex);
	ndev_vif->sta.sta_bss = kunit_kzalloc(test, sizeof(struct cfg80211_bss), GFP_KERNEL);
	ndev_vif->sta.sta_bss->ies = kunit_kzalloc(test, sizeof(struct cfg80211_bss_ies __rcu), GFP_KERNEL);
	ndev_vif->sta.sta_bss->channel = kunit_kzalloc(test, sizeof(struct ieee80211_channel), GFP_KERNEL);
	ndev_vif->sta.sta_bss->channel->hw_value = 36;
	ndev_vif->sta.sta_bss->channel->center_freq = 5180;
	ndev_vif->vif_type = FAPI_VIFTYPE_STATION;
	ndev_vif->sta.vif_status = SLSI_VIF_STATUS_CONNECTED;

	KUNIT_EXPECT_NE(test, 0, slsi_procfs_sta_bss_read(fp, user_buf, 10, &ppos));
}

static void test_negative_slsi_procfs_sta_bss_read_no_dev(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = kunit_kzalloc(test, sizeof(struct slsi_dev), GFP_KERNEL);
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct hip_priv *priv;
	struct cfg80211_bss sta_bss;
	char __user user_buf[100];
	loff_t ppos = 0;
	int iface;

	sdev->netdev[SLSI_NET_INDEX_WLAN] = NULL;
	priv = kunit_kzalloc(test, sizeof(struct hip_priv), GFP_KERNEL);
	priv->hip = &(sdev->hip);
	sdev->hip.hip_priv = priv;
	fp->private_data = (void *)sdev;
	SLSI_MUTEX_INIT(ndev_vif->vif_mutex);
	ndev_vif->sta.sta_bss = kunit_kzalloc(test, sizeof(struct cfg80211_bss), GFP_KERNEL);
	ndev_vif->sta.sta_bss->ies = kunit_kzalloc(test, sizeof(struct cfg80211_bss_ies __rcu), GFP_KERNEL);
	ndev_vif->vif_type = FAPI_VIFTYPE_STATION;
	ndev_vif->sta.vif_status = SLSI_VIF_STATUS_CONNECTED;

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_sta_bss_read(fp, user_buf, 10, &ppos));
}

#ifdef CONFIG_SCSC_WLAN_MUTEX_DEBUG
static void test_slsi_printf_mutex_stats(struct kunit *test)
{
	static const char str[100] = "kunit/test";
	static const char printf_padding[10] = "kunit";
	char buf[100];
	const size_t bufsz = 80;
	struct slsi_mutex *mutex_p = kunit_kzalloc(test, sizeof(struct slsi_mutex), GFP_KERNEL);

	mutex_p->owner = kunit_kzalloc(test, sizeof(struct task_struct), GFP_KERNEL);
	mutex_p->valid = true;
	mutex_p->file_name_before = str;
	mutex_p->file_name_after = str;
	strcpy(mutex_p->owner->comm, "1");
	mutex_init(&mutex_p->mutex);
	mutex_lock(&mutex_p->mutex);

	KUNIT_EXPECT_EQ(test, 0x4F, slsi_printf_mutex_stats(buf, bufsz, printf_padding, mutex_p));
}

static void test_negative_slsi_printf_mutex_stats_no_lock(struct kunit *test)
{
	static const char str[100] = "kunit/test";
	static const char printf_padding[10] = "kunit";
	char buf[100];
	const size_t bufsz = 80;
	struct slsi_mutex *mutex_p = kunit_kzalloc(test, sizeof(struct slsi_mutex), GFP_KERNEL);

	mutex_p->owner = kunit_kzalloc(test, sizeof(struct task_struct), GFP_KERNEL);
	mutex_p->valid = true;
	mutex_p->file_name_before = str;
	mutex_p->file_name_after = str;
	strcpy(mutex_p->owner->comm, "1");

	KUNIT_EXPECT_EQ(test, 0xD, slsi_printf_mutex_stats(buf, bufsz, printf_padding, mutex_p));
}

static void test_negative_slsi_printf_mutex_stats_mutex_invalid(struct kunit *test)
{
	static const char str[100] = "kunit/test";
	static const char printf_padding[10] = "kunit";
	char buf[100];
	const size_t bufsz = 80;
	struct slsi_mutex *mutex_p = kunit_kzalloc(test, sizeof(struct slsi_mutex), GFP_KERNEL);

	mutex_p->owner = kunit_kzalloc(test, sizeof(struct task_struct), GFP_KERNEL);
	mutex_p->valid = false;
	mutex_p->file_name_before = str;
	mutex_p->file_name_after = str;
	strcpy(mutex_p->owner->comm, "1");

	KUNIT_EXPECT_NE(test, 0, slsi_printf_mutex_stats(buf, bufsz, printf_padding, mutex_p));
}

static void test_slsi_procfs_mutex_stats_read(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct hip_priv *priv = kunit_kzalloc(test, sizeof(struct hip_priv), GFP_KERNEL);
	char __user user_buf[100];
	loff_t ppos = 0;
	int iface;

	priv->hip = &(sdev->hip);
	sdev->hip.hip_priv = priv;
	fp->private_data = (void *)sdev;

	SLSI_MUTEX_INIT(sdev->netdev_add_remove_mutex);
	ndev_vif->is_available = true;

	KUNIT_EXPECT_NE(test, 0, slsi_procfs_mutex_stats_read(fp, user_buf, 10, &ppos));
}

static void test_negative_slsi_procfs_mutex_stats_read_not_available(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct hip_priv *priv = kunit_kzalloc(test, sizeof(struct hip_priv), GFP_KERNEL);
	char __user user_buf[100];
	loff_t ppos = 0;
	int iface;

	priv->hip = &(sdev->hip);
	sdev->hip.hip_priv = priv;
	fp->private_data = (void *)sdev;

	SLSI_MUTEX_INIT(sdev->netdev_add_remove_mutex);
	ndev_vif->is_available = false;

	KUNIT_EXPECT_NE(test, 0, slsi_procfs_mutex_stats_read(fp, user_buf, 10, &ppos));
}
#endif

#ifdef CONFIG_SCSC_WLAN_LOG_2_USER_SP
static void test_slsi_procfs_conn_log_event_burst_to_us_write(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int count = 10;
	int iface;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "10");
	ppos = 0;
	KUNIT_EXPECT_EQ(test, count, slsi_procfs_conn_log_event_burst_to_us_write(fp, user_buf, count, &ppos));
}

static void test_negative_slsi_procfs_conn_log_event_burst_to_us_write_invalid_size(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_conn_log_event_burst_to_us_write(fp, user_buf, 0, &ppos));
}

static void test_negative_slsi_procfs_conn_log_event_burst_to_us_write_not_numeric_value(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "kunit_abc");

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_conn_log_event_burst_to_us_write(fp, user_buf, 10, &ppos));
}
#endif

static void test_slsi_procfs_big_data_read(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	char __user user_buf[10] = "kunit";
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	SLSI_MUTEX_INIT(ndev_vif->vif_mutex);
	ndev_vif->ap.last_disconnected_sta.address[0] = 0xaa;
	ndev_vif->vif_type = FAPI_VIFTYPE_AP;
	ndev_vif->activated = true;
	ndev_vif->report_time = 0x11FA5412;
	KUNIT_EXPECT_EQ(test, 1, slsi_procfs_big_data_read(fp, user_buf, 10, &ppos));
}

static void test_negative_slsi_procfs_big_data_read_not_activated(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	char __user user_buf[10] = "kunit";
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	SLSI_MUTEX_INIT(ndev_vif->vif_mutex);
	ndev_vif->ap.last_disconnected_sta.address[0] = 0xaa;
	ndev_vif->vif_type = FAPI_VIFTYPE_AP;
	ndev_vif->activated = false;
	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_big_data_read(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_status_show(struct kunit *test)
{
	struct seq_file m = {0};
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	int v = 10;
#ifdef CONFIG_SCSC_WLAN_HIP5
	struct hip5_hip_control *control = kunit_kzalloc(test, sizeof(struct hip5_hip_control), GFP_KERNEL);
#else
	struct hip4_hip_control *control = kunit_kzalloc(test, sizeof(struct hip4_hip_control), GFP_KERNEL);
#endif
	struct hip_priv *priv = kunit_kzalloc(test, sizeof(struct hip_priv), GFP_KERNEL);

	priv->hip = &(sdev->hip);
	sdev->hip.hip_priv = priv;
	sdev->hip.hip_control = control;
#ifdef CONFIG_SCSC_WLAN_HIP5
	control->init.conf_hip5_ver = 4;
#else
	control->init.conf_hip4_ver = 4;
#endif
	atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_STARTED);
	m.private = sdev;
	sdev->device_state = SLSI_DEVICE_STATE_STARTED;
	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_status_show(&m, v));
#ifdef CONFIG_SCSC_WLAN_HIP5
	control->init.conf_hip5_ver = 5;
#else
	control->init.conf_hip4_ver = 5;
#endif
	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_status_show(&m, v));
	sdev->device_state = SLSI_DEVICE_STATE_ATTACHING;
	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_status_show(&m, &v));
	sdev->device_state = SLSI_DEVICE_STATE_STOPPED;
	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_status_show(&m, v));
	sdev->device_state = SLSI_DEVICE_STATE_STARTING;
	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_status_show(&m, v));
	sdev->device_state = SLSI_DEVICE_STATE_STOPPING;
	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_status_show(&m, v));
}

static void test_negative_slsi_procfs_status_show_unknown(struct kunit *test)
{
	struct seq_file m = {0};
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	int v = 10;
#ifdef CONFIG_SCSC_WLAN_HIP5
	struct hip5_hip_control *control = kunit_kzalloc(test, sizeof(struct hip5_hip_control), GFP_KERNEL);
#else
	struct hip4_hip_control *control = kunit_kzalloc(test, sizeof(struct hip4_hip_control), GFP_KERNEL);
#endif
	struct hip_priv *priv = kunit_kzalloc(test, sizeof(struct hip_priv), GFP_KERNEL);

	priv->hip = &(sdev->hip);
	sdev->hip.hip_priv = priv;
	sdev->hip.hip_control = control;
#ifdef CONFIG_SCSC_WLAN_HIP5
	control->init.conf_hip5_ver = 4;
#else
	control->init.conf_hip4_ver = 4;
#endif
	atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_STARTED);
	m.private = sdev;
	sdev->device_state = SLSI_DEVICE_STATE_STARTED;
	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_status_show(&m, v));
#ifdef CONFIG_SCSC_WLAN_HIP5
	control->init.conf_hip5_ver = 5;
#else
	control->init.conf_hip4_ver = 5;
#endif

	sdev->device_state = SLSI_DEVICE_STATE_STOPPING + 3;
	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_status_show(&m, v));
}

static void test_slsi_procfs_build_show(struct kunit *test)
{
	struct seq_file m = {0};
	int v = 10;

	m.buf = kunit_kzalloc(test, sizeof(char) * 80, GFP_KERNEL);
	m.count = 0;
	m.size = 10;
	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_build_show(&m, &v));
}

static void test_slsi_procfs_vif_type_to_str(struct kunit *test)
{
	KUNIT_EXPECT_STREQ(test, "STATION", slsi_procfs_vif_type_to_str(FAPI_VIFTYPE_STATION));
	KUNIT_EXPECT_STREQ(test, "AP", slsi_procfs_vif_type_to_str(FAPI_VIFTYPE_AP));
	KUNIT_EXPECT_STREQ(test, "DISCOVERY", slsi_procfs_vif_type_to_str(FAPI_VIFTYPE_DISCOVERY));
	KUNIT_EXPECT_STREQ(test, "PRECONNECT", slsi_procfs_vif_type_to_str(FAPI_VIFTYPE_PRECONNECT));
	KUNIT_EXPECT_STREQ(test, "?", slsi_procfs_vif_type_to_str(FAPI_VIFTYPE_DETECT));
}

static void test_negative_slsi_procfs_vif_type_to_str_unknown(struct kunit *test)
{
	KUNIT_EXPECT_STREQ(test, "?", slsi_procfs_vif_type_to_str(FAPI_VIFTYPE_DETECT));
}

static void test_slsi_procfs_vifs_show(struct kunit *test)
{
	struct seq_file m = {0};
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct netdev_vif *vif;
	int i, v = 0;
	int iface;

	m.private = sdev;
	m.buf = kunit_kzalloc(test, sizeof(char) * 80, GFP_KERNEL);
	m.count = 0;
	m.size = 10;
	SLSI_MUTEX_INIT(sdev->netdev_add_remove_mutex);
	sdev->netdev[SLSI_NET_INDEX_WLAN]->dev_addr = kunit_kzalloc(test, sizeof(char) * 10, GFP_KERNEL);
	vif = netdev_priv(sdev->netdev[SLSI_NET_INDEX_WLAN]);
	vif->activated = true;
	vif->vif_type = FAPI_VIFTYPE_STATION;

	for (i = 0; i < SLSI_ADHOC_PEER_CONNECTIONS_MAX; i++) {
		vif->peer_sta_record[i] = kunit_kzalloc(test, sizeof(struct slsi_peer), GFP_KERNEL);
		vif->peer_sta_record[i]->valid = true;
	}

	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_vifs_show(&m, &v));
}

static void test_slsi_procfs_read_int(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[100];
	loff_t ppos = 0;
	char extra[10] = "kunit";

	fp->private_data = (void *)sdev;
	KUNIT_EXPECT_NE(test, 0, slsi_procfs_read_int(fp, user_buf, 10, &ppos, 10, extra));
}

static void test_slsi_procfs_uapsd_write(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int count = 10;
	int iface;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "10");
	ppos = 0;
	KUNIT_EXPECT_EQ(test, count, slsi_procfs_uapsd_write(fp, user_buf, 10, &ppos));
}

static void test_negative_slsi_procfs_uapsd_write_no_device(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = kunit_kzalloc(test, sizeof(struct slsi_dev), GFP_KERNEL);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "10");
	ppos = 0;
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_uapsd_write(fp, user_buf, 10, &ppos));
}

static void test_negative_slsi_procfs_uapsd_write_invalid_size(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_uapsd_write(fp, user_buf, NULL, &ppos));
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_uapsd_write(fp, user_buf, 128, &ppos));
}

static void test_negative_slsi_procfs_uapsd_write_not_numeric_value(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "kunit");

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_uapsd_write(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_ap_cert_disable_ht_vht_write(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int count = 2;
	int iface;

	fp->private_data = (void *)sdev;
	sdev->allow_switch_160_mhz = true;
	sdev->allow_switch_80_mhz = true;
	sdev->allow_switch_40_mhz = true;

	strcpy(user_buf, "80");
	ppos = 0;
	KUNIT_EXPECT_EQ(test, count, slsi_procfs_ap_cert_disable_ht_vht_write(fp, user_buf, count, &ppos));
	KUNIT_EXPECT_FALSE(test, sdev->allow_switch_80_mhz);

	strcpy(user_buf, "40");
	ppos = 0;
	KUNIT_EXPECT_EQ(test, count, slsi_procfs_ap_cert_disable_ht_vht_write(fp, user_buf, count, &ppos));
	KUNIT_EXPECT_FALSE(test, sdev->allow_switch_40_mhz);

	strcpy(user_buf, "160");
	ppos = 0;
	KUNIT_EXPECT_EQ(test, count, slsi_procfs_ap_cert_disable_ht_vht_write(fp, user_buf, count, &ppos));
	KUNIT_EXPECT_FALSE(test, sdev->allow_switch_40_mhz);
}

static void test_negative_slsi_procfs_ap_cert_disable_ht_vht_write_invalid_size(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_ap_cert_disable_ht_vht_write(fp, user_buf, NULL, &ppos));
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_ap_cert_disable_ht_vht_write(fp, user_buf, 128, &ppos));
}

static void test_negative_slsi_procfs_ap_cert_disable_ht_vht_write_not_numeric_valud(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "kunit");

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_ap_cert_disable_ht_vht_write(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_p2p_certif_write(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int count = 10;
	int iface;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "10");
	ppos = 0;
	KUNIT_EXPECT_EQ(test, count, slsi_procfs_p2p_certif_write(fp, user_buf, count, &ppos));
}

static void test_negative_slsi_procfs_p2p_certif_write_invalid_size(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_p2p_certif_write(fp, user_buf, NULL, &ppos));
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_p2p_certif_write(fp, user_buf, 128, &ppos));
}

static void test_negative_slsi_procfs_p2p_certif_write_not_numeric_value(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "kunit");

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_p2p_certif_write(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_p2p_certif_read(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10] = "kunit";
	loff_t ppos = 0;

	fp->private_data = (void *)sdev;
	sdev->p2p_certif = true;
	KUNIT_EXPECT_NE(test, 0, slsi_procfs_p2p_certif_read(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_ap_certif_11ax_mode_write(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10] = "1234567";
	loff_t ppos = 0;
	int count = 10;

	fp->private_data = (void *)sdev;
	KUNIT_EXPECT_EQ(test, count, slsi_procfs_ap_certif_11ax_mode_write(fp, user_buf, count, &ppos));
}

static void test_negative_slsi_procfs_ap_certif_11ax_mode_write_invalid_size(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10] = "kunit";
	loff_t ppos = 0;

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_ap_certif_11ax_mode_write(fp, user_buf, NULL, &ppos));
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_ap_certif_11ax_mode_write(fp, user_buf, 128, &ppos));
}

static void test_negative_slsi_procfs_ap_certif_11ax_mode_write_not_numeric_value(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10] = "kunit";
	loff_t ppos = 0;

	fp->private_data = (void *)sdev;
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_ap_certif_11ax_mode_write(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_mac_addr_show(struct kunit *test)
{
	struct seq_file m = {0};
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	int v = 10;

	m.private = sdev;
	m.buf = kunit_kzalloc(test, sizeof(char) * 80, GFP_KERNEL);
	m.count = 0;
	m.size = 10;
	memset(sdev->hw_addr, 0, ETH_ALEN);
	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_mac_addr_show(&m, &v));
}

static void test_slsi_procfs_create_tspec_read(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	sdev->current_tspec_id = 0;

	KUNIT_EXPECT_NE(test, 0, slsi_procfs_create_tspec_read(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_create_tspec_write(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;
	int count = 10;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "10");
	ppos = 0;

	KUNIT_EXPECT_EQ(test, count, slsi_procfs_create_tspec_write(fp, user_buf, count, &ppos));
}

static void test_negative_slsi_procfs_create_tspec_write_invalid_size(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_create_tspec_write(fp, user_buf, NULL, &ppos));
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_create_tspec_write(fp, user_buf, 128, &ppos));
}

static void test_negative_slsi_procfs_create_tspec_write_not_numeric_value(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "kunit");
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_create_tspec_write(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_confg_tspec_read(struct kunit *test)
{

	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	sdev->current_tspec_id = 0;

	KUNIT_EXPECT_NE(test, 0, slsi_procfs_confg_tspec_read(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_confg_tspec_write(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;
	int count = 10;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "10");
	ppos = 0;

	KUNIT_EXPECT_EQ(test, count, slsi_procfs_confg_tspec_write(fp, user_buf, count, &ppos));
}

static void test_negative_slsi_procfs_confg_tspec_write_invalid_size(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_confg_tspec_write(fp, user_buf, NULL, &ppos));
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_confg_tspec_write(fp, user_buf, 128, &ppos));
}

static void test_negative_slsi_procfs_confg_tspec_write_not_numeric_value(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "kunit");

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_confg_tspec_write(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_send_addts_read(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	sdev->current_tspec_id = 0;

	KUNIT_EXPECT_NE(test, 0, slsi_procfs_send_addts_read(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_send_addts_write(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;
	int count = 10;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "10");
	ppos = 0;

	KUNIT_EXPECT_EQ(test, count, slsi_procfs_send_addts_write(fp, user_buf, count, &ppos));
}

static void test_negative_slsi_procfs_send_addts_write_invalid_size(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_send_addts_write(fp, user_buf, NULL, &ppos));
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_send_addts_write(fp, user_buf, 128, &ppos));
}

static void test_negative_slsi_procfs_send_addts_write_not_numeric_value(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "kunit");

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_send_addts_write(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_send_delts_read(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	sdev->current_tspec_id = 0;

	KUNIT_EXPECT_NE(test, 0, slsi_procfs_send_delts_read(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_send_delts_write(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;
	int count = 10;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "10");
	ppos = 0;

	KUNIT_EXPECT_EQ(test, count, slsi_procfs_send_delts_write(fp, user_buf, count, &ppos));
}

static void test_negative_slsi_procfs_send_delts_write_invalid_size(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_send_delts_write(fp, user_buf, NULL, &ppos));
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_send_delts_write(fp, user_buf, 128, &ppos));
}

static void test_negative_slsi_procfs_send_delts_write_not_numeric_value(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	strcpy(user_buf, "kunit");

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_send_delts_write(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_tput_read(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	struct netdev_vif *ndev_vif;
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	sdev->current_tspec_id = 0;
	ndev_vif = netdev_priv(sdev->netdev[SLSI_NET_INDEX_WLAN]);

	ndev_vif->tput_tx_bytes_per_sec = 500;
	ndev_vif->tput_rx_bytes_per_sec = 500;
	KUNIT_EXPECT_NE(test, 0, slsi_procfs_tput_read(fp, user_buf, 10, &ppos));

	ndev_vif->tput_tx_bytes_per_sec = 1000;
	ndev_vif->tput_rx_bytes_per_sec = 1000;
	KUNIT_EXPECT_NE(test, 0, slsi_procfs_tput_read(fp, user_buf, 10, &ppos));

	ndev_vif->tput_tx_bytes_per_sec = 1000 * 1000;
	ndev_vif->tput_rx_bytes_per_sec = 1000 * 1000;
	KUNIT_EXPECT_NE(test, 0, slsi_procfs_tput_read(fp, user_buf, 10, &ppos));
}

static void test_negative_slsi_procfs_tput_read_no_dev(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = kunit_kzalloc(test, sizeof(struct slsi_dev), GFP_KERNEL);
	char __user user_buf[10] = {0};
	struct netdev_vif *ndev_vif;
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	sdev->current_tspec_id = 0;
	for (int i = 1; i < CONFIG_SCSC_WLAN_MAX_INTERFACES; i++)
		sdev->netdev[i] = NULL;
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_tput_read(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_tput_write(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;

	strcpy(user_buf, "0");
	KUNIT_EXPECT_NE(test, 0, slsi_procfs_tput_write(fp, user_buf, 1, &ppos));
	strcpy(user_buf, "1");
	ppos = 0;
	KUNIT_EXPECT_NE(test, 0, slsi_procfs_tput_write(fp, user_buf, 1, &ppos));
}

static void test_negative_slsi_procfs_tput_write_no_sdev(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = NULL;

	KUNIT_EXPECT_EQ(test, -ENOMEM, slsi_procfs_tput_write(fp, user_buf, 1, &ppos));
}

static void test_negative_slsi_procfs_tput_write_invalid_len(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;

	strcpy(user_buf, "0");

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_tput_write(fp, user_buf, 0, &ppos));
}

static void test_negative_slsi_procfs_tput_write_invalid_value(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;

	strcpy(user_buf, "2");
	ppos = 0;

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_tput_write(fp, user_buf, 1, &ppos));
}

static void test_slsi_procfs_inc_node(struct kunit *test)
{
	slsi_procfs_inc_node();
}

static void test_slsi_procfs_dec_node(struct kunit *test)
{
	slsi_procfs_dec_node();
}

static void test_slsi_procfs_fd_opened_read(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	sdev->current_tspec_id = 0;

	KUNIT_EXPECT_NE(test, 0, slsi_procfs_fd_opened_read(fp, user_buf, 10, &ppos));
}

#ifdef CONFIG_SCSC_WLAN_TX_API
static void test_slsi_procfs_txbp_cod_show(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct seq_file *m = kunit_kzalloc(test, sizeof(struct seq_file), GFP_KERNEL);
	struct netdev_vif *vif;
	int i;
	void *v;

	m->private = sdev;
	SLSI_MUTEX_INIT(sdev->netdev_add_remove_mutex);
	vif = netdev_priv(sdev->netdev[SLSI_NET_INDEX_WLAN]);
	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_txbp_cod_show(m, v));

	vif->activated = true;
	vif->tx_netdev_data = kunit_kzalloc(test, sizeof(void *), GFP_KERNEL);
	SLSI_MUTEX_INIT(vif->vif_mutex);
	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_txbp_cod_show(m, v));
}
#endif

static void test_slsi_procfs_ba_stats_show(struct kunit *test)
{
	struct seq_file *m = kunit_kzalloc(test, sizeof(struct seq_file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct netdev_vif *vif;
	struct slsi_peer *peer = kunit_kzalloc(test, sizeof(struct slsi_peer), GFP_KERNEL);
	int i, j, k = 0;
	int iface;
	void *v;

	m->private = sdev;
	m->buf = kunit_kzalloc(test, sizeof(char) * 80, GFP_KERNEL);
	m->count = 0;
	m->size = 10;

	SLSI_MUTEX_INIT(sdev->netdev_add_remove_mutex);
	vif = netdev_priv(sdev->netdev[SLSI_NET_INDEX_WLAN]);
	vif->activated = true;
	vif->vif_type = FAPI_VIFTYPE_STATION;

	for (j = 0; j < SLSI_ADHOC_PEER_CONNECTIONS_MAX; j++) {
		vif->peer_sta_record[j] = kunit_kzalloc(test, sizeof(struct slsi_peer), GFP_KERNEL);
		vif->peer_sta_record[j]->valid = true;
	}
	peer->ba_session_rx[0] = kunit_kzalloc(test, sizeof(struct slsi_ba_session_rx), GFP_KERNEL);
	peer->ba_session_rx[0]->active = true;
	peer->ba_session_rx[0]->tid = 3;
	peer->ba_session_rx[0]->ba_timeouts = 0x123;
	peer->ba_session_rx[0]->ba_drops_old = 0xab;
	peer->ba_session_rx[0]->ba_drops_replay = 1;

	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_ba_stats_show(m, v));
}

static void test_slsi_procfs_tcp_ack_suppression_show(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct seq_file *m = kunit_kzalloc(test, sizeof(struct seq_file), GFP_KERNEL);

	SLSI_MUTEX_INIT(sdev->netdev_add_remove_mutex);
	m->private = sdev;

	KUNIT_EXPECT_EQ(test, 0, slsi_procfs_tcp_ack_suppression_show(m, NULL));
}

static void test_slsi_procfs_nan_mac_addr_read(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	sdev->current_tspec_id = 0;

	KUNIT_EXPECT_NE(test, 0, slsi_procfs_nan_mac_addr_read(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_nan_info_read(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = kunit_kzalloc(test, sizeof(struct slsi_dev), GFP_KERNEL);
	struct net_device *dev;
	struct netdev_vif *ndev_vif;
#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
	struct slsi_vif_nan *nan_data;
#endif
	char __user user_buf[10];
	loff_t ppos = 0;

	fp->private_data = (void *)sdev;
	SLSI_MUTEX_INIT(sdev->netdev_add_remove_mutex);
	sdev->netdev[SLSI_NET_INDEX_NAN] = kunit_kzalloc(test, sizeof(struct net_device), GFP_KERNEL);
	dev = slsi_nan_get_netdev(sdev);
	ndev_vif = netdev_priv(dev);
	SLSI_MUTEX_INIT(ndev_vif->vif_mutex);
#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
	nan_data = &ndev_vif->nan;
	nan_data->operating_channel[0] = 0;
	nan_data->operating_channel[1] = 0;
#endif
	KUNIT_EXPECT_NE(test, 0, slsi_procfs_nan_info_read(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_nan_disable_cluster_merge_write(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = kunit_kzalloc(test, sizeof(struct slsi_dev), GFP_KERNEL);
	struct net_device *dev;
	struct netdev_vif *ndev_vif;
	char __user user_buf[10];
	loff_t ppos = 0;

	fp->private_data = (void *)sdev;
	SLSI_MUTEX_INIT(sdev->netdev_add_remove_mutex);
	sdev->netdev[SLSI_NET_INDEX_NAN] = kunit_kzalloc(test, sizeof(struct net_device), GFP_KERNEL);
	dev = slsi_nan_get_netdev(sdev);
	ndev_vif = netdev_priv(dev);
	strcpy(user_buf, "12");

	KUNIT_EXPECT_EQ(test, 2, slsi_procfs_nan_disable_cluster_merge_write(fp, user_buf, 10, &ppos));
}

static void test_negative_slsi_procfs_nan_disable_cluster_merge_write_invalid_input(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = kunit_kzalloc(test, sizeof(struct slsi_dev), GFP_KERNEL);
	struct net_device *dev;
	struct netdev_vif *ndev_vif;
	char __user user_buf[10];
	loff_t ppos = 0;

	fp->private_data = (void *)sdev;
	SLSI_MUTEX_INIT(sdev->netdev_add_remove_mutex);
	sdev->netdev[SLSI_NET_INDEX_NAN] = kunit_kzalloc(test, sizeof(struct net_device), GFP_KERNEL);
	dev = slsi_nan_get_netdev(sdev);
	ndev_vif = netdev_priv(dev);
	strcpy(user_buf, "kunittest");

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_nan_disable_cluster_merge_write(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_nan_discovery_data_read(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = kunit_kzalloc(test, sizeof(struct slsi_dev), GFP_KERNEL);
	struct net_device *dev;
	struct netdev_vif *ndev_vif;
#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
	struct slsi_vif_nan *nan_data;
#endif
	char __user user_buf[10];
	loff_t ppos = 0;

	fp->private_data = (void *)sdev;
	SLSI_MUTEX_INIT(sdev->netdev_add_remove_mutex);
	sdev->netdev[SLSI_NET_INDEX_NAN] = kunit_kzalloc(test, sizeof(struct net_device), GFP_KERNEL);
	dev = slsi_nan_get_netdev(sdev);
	ndev_vif = netdev_priv(dev);
	SLSI_MUTEX_INIT(ndev_vif->vif_mutex);
#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
	nan_data = &ndev_vif->nan;
	nan_data->disc_info = kunit_kzalloc(test, sizeof(struct slsi_nan_discovery_info), GFP_KERNEL);
#endif
	KUNIT_EXPECT_NE(test, 0, slsi_procfs_nan_discovery_data_read(fp, user_buf, 10, &ppos));
}

static void test_negative_slsi_procfs_nan_discovery_data_read(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = kunit_kzalloc(test, sizeof(struct slsi_dev), GFP_KERNEL);
	struct net_device *dev;
	struct netdev_vif *ndev_vif;
#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
	struct slsi_vif_nan *nan_data;
#endif
	char __user user_buf[10];
	loff_t ppos = 0;

	fp->private_data = (void *)sdev;
	SLSI_MUTEX_INIT(sdev->netdev_add_remove_mutex);
	sdev->netdev[SLSI_NET_INDEX_NAN] = kunit_kzalloc(test, sizeof(struct net_device), GFP_KERNEL);
	dev = slsi_nan_get_netdev(sdev);
	ndev_vif = netdev_priv(dev);
	SLSI_MUTEX_INIT(ndev_vif->vif_mutex);

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_procfs_nan_discovery_data_read(fp, user_buf, 10, &ppos));
}

static void test_slsi_procfs_dscp_mapping_read(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[10];
	loff_t ppos = 0;
	int iface;

	fp->private_data = (void *)sdev;
	sdev->current_tspec_id = 0;

	KUNIT_EXPECT_NE(test, 0, slsi_procfs_dscp_mapping_read(fp, user_buf, 10, &ppos));
}

static void test_slsi_create_proc_dir(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[100];
	loff_t ppos = 0;

	sdev->procfs_instance = 10;
	KUNIT_EXPECT_EQ(test, 0, slsi_create_proc_dir(sdev));
	slsi_remove_proc_dir(sdev);
}

static void test_negative_slsi_create_proc_dir_already_exists(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	char __user user_buf[100];
	loff_t ppos = 0;

	sdev->procfs_instance = 123;
	KUNIT_EXPECT_EQ(test, 0, slsi_create_proc_dir(sdev));
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_create_proc_dir(sdev));
	slsi_remove_proc_dir(sdev);
}

static void test_slsi_remove_proc_dir(struct kunit *test)
{
	struct file *fp = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct proc_dir_entry *pde;
	char __user user_buf[100];
	char dir[16];
	loff_t ppos = 0;

	sdev->procfs_instance = 10;
	pde = kunit_kzalloc(test, sizeof(*pde), GFP_KERNEL);

	slsi_create_proc_dir(sdev);
	slsi_remove_proc_dir(sdev);
}

/* Test fictures*/
static int procfs_test_init(struct kunit *test)
{
	test_dev_init(test);

	kunit_log(KERN_INFO, test, "%s: initialized.", __func__);
	return 0;
}

static void procfs_test_exit(struct kunit *test)
{
	kunit_log(KERN_INFO, test, "%s: completed.", __func__);
}

/* KUnit testcase definitions */
static struct kunit_case procfs_test_cases[] = {
	/* procfs.c */
	KUNIT_CASE(test_slsi_procfs_open_file_generic),
#ifdef CONFIG_SCSC_WLAN_MUTEX_DEBUG
	KUNIT_CASE(test_slsi_printf_mutex_stats),
	KUNIT_CASE(test_negative_slsi_printf_mutex_stats_no_lock),
	KUNIT_CASE(test_negative_slsi_printf_mutex_stats_mutex_invalid),
	KUNIT_CASE(test_slsi_procfs_mutex_stats_read),
	KUNIT_CASE(test_negative_slsi_procfs_mutex_stats_read_not_available),
#endif
	KUNIT_CASE(test_slsi_procfs_throughput_stats_read),
	KUNIT_CASE(test_negative_slsi_procfs_throughput_stats_read_no_mibs),
	KUNIT_CASE(test_negative_slsi_procfs_throughput_stats_read_not_activated),
	KUNIT_CASE(test_slsi_procfs_sta_bss_read),
	KUNIT_CASE(test_negative_slsi_procfs_sta_bss_read_no_dev),
#ifdef CONFIG_SCSC_WLAN_LOG_2_USER_SP
	KUNIT_CASE(test_slsi_procfs_conn_log_event_burst_to_us_write),
	KUNIT_CASE(test_negative_slsi_procfs_conn_log_event_burst_to_us_write_invalid_size),
	KUNIT_CASE(test_negative_slsi_procfs_conn_log_event_burst_to_us_write_not_numeric_value),
#endif
	KUNIT_CASE(test_slsi_procfs_big_data_read),
	KUNIT_CASE(test_negative_slsi_procfs_big_data_read_not_activated),
	KUNIT_CASE(test_slsi_procfs_status_show),
	KUNIT_CASE(test_negative_slsi_procfs_status_show_unknown),
	KUNIT_CASE(test_slsi_procfs_build_show),
	KUNIT_CASE(test_slsi_procfs_vif_type_to_str),
	KUNIT_CASE(test_negative_slsi_procfs_vif_type_to_str_unknown),
	KUNIT_CASE(test_slsi_procfs_vifs_show),
	KUNIT_CASE(test_slsi_procfs_read_int),
	KUNIT_CASE(test_slsi_procfs_uapsd_write),
	KUNIT_CASE(test_negative_slsi_procfs_uapsd_write_no_device),
	KUNIT_CASE(test_negative_slsi_procfs_uapsd_write_invalid_size),
	KUNIT_CASE(test_negative_slsi_procfs_uapsd_write_not_numeric_value),
	KUNIT_CASE(test_slsi_procfs_ap_cert_disable_ht_vht_write),
	KUNIT_CASE(test_negative_slsi_procfs_ap_cert_disable_ht_vht_write_invalid_size),
	KUNIT_CASE(test_negative_slsi_procfs_ap_cert_disable_ht_vht_write_not_numeric_valud),
	KUNIT_CASE(test_slsi_procfs_p2p_certif_write),
	KUNIT_CASE(test_negative_slsi_procfs_p2p_certif_write_invalid_size),
	KUNIT_CASE(test_negative_slsi_procfs_p2p_certif_write_not_numeric_value),
	KUNIT_CASE(test_slsi_procfs_p2p_certif_read),
	KUNIT_CASE(test_slsi_procfs_ap_certif_11ax_mode_write),
	KUNIT_CASE(test_negative_slsi_procfs_ap_certif_11ax_mode_write_invalid_size),
	KUNIT_CASE(test_negative_slsi_procfs_ap_certif_11ax_mode_write_not_numeric_value),
	KUNIT_CASE(test_slsi_procfs_mac_addr_show),
	KUNIT_CASE(test_slsi_procfs_create_tspec_read),
	KUNIT_CASE(test_slsi_procfs_create_tspec_write),
	KUNIT_CASE(test_negative_slsi_procfs_create_tspec_write_invalid_size),
	KUNIT_CASE(test_negative_slsi_procfs_create_tspec_write_not_numeric_value),
	KUNIT_CASE(test_slsi_procfs_confg_tspec_read),
	KUNIT_CASE(test_slsi_procfs_confg_tspec_write),
	KUNIT_CASE(test_negative_slsi_procfs_confg_tspec_write_invalid_size),
	KUNIT_CASE(test_negative_slsi_procfs_confg_tspec_write_not_numeric_value),
	KUNIT_CASE(test_slsi_procfs_send_addts_read),
	KUNIT_CASE(test_slsi_procfs_send_addts_write),
	KUNIT_CASE(test_negative_slsi_procfs_send_addts_write_invalid_size),
	KUNIT_CASE(test_negative_slsi_procfs_send_addts_write_not_numeric_value),
	KUNIT_CASE(test_slsi_procfs_send_delts_read),
	KUNIT_CASE(test_slsi_procfs_send_delts_write),
	KUNIT_CASE(test_negative_slsi_procfs_send_delts_write_invalid_size),
	KUNIT_CASE(test_negative_slsi_procfs_send_delts_write_not_numeric_value),
	KUNIT_CASE(test_slsi_procfs_tput_read),
	KUNIT_CASE(test_negative_slsi_procfs_tput_read_no_dev),
	KUNIT_CASE(test_slsi_procfs_tput_write),
	KUNIT_CASE(test_negative_slsi_procfs_tput_write_no_sdev),
	KUNIT_CASE(test_negative_slsi_procfs_tput_write_invalid_len),
	KUNIT_CASE(test_negative_slsi_procfs_tput_write_invalid_value),
	KUNIT_CASE(test_slsi_procfs_inc_node),
	KUNIT_CASE(test_slsi_procfs_dec_node),
	KUNIT_CASE(test_slsi_procfs_fd_opened_read),
#ifdef CONFIG_SCSC_WLAN_TX_API
	KUNIT_CASE(test_slsi_procfs_txbp_cod_show),
#endif
	KUNIT_CASE(test_slsi_procfs_ba_stats_show),
	KUNIT_CASE(test_slsi_procfs_tcp_ack_suppression_show),
	KUNIT_CASE(test_slsi_procfs_nan_mac_addr_read),
#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
	KUNIT_CASE(test_slsi_procfs_nan_info_read),
	KUNIT_CASE(test_slsi_procfs_nan_discovery_data_read),
	KUNIT_CASE(test_negative_slsi_procfs_nan_discovery_data_read),
	KUNIT_CASE(test_slsi_procfs_nan_disable_cluster_merge_write),
	KUNIT_CASE(test_negative_slsi_procfs_nan_disable_cluster_merge_write_invalid_input),
#endif
	KUNIT_CASE(test_slsi_procfs_dscp_mapping_read),
	KUNIT_CASE(test_slsi_create_proc_dir),
	KUNIT_CASE(test_negative_slsi_create_proc_dir_already_exists),
	KUNIT_CASE(test_slsi_remove_proc_dir),
	{}
};

static struct kunit_suite procfs_test_suite[] = {
	{
		.name = "kunit-procfs-test",
		.test_cases = procfs_test_cases,
		.init = procfs_test_init,
		.exit = procfs_test_exit,
	}
};

kunit_test_suites(procfs_test_suite);
