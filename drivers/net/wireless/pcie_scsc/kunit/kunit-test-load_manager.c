// SPDX-License-Identifier: GPL-2.0+
#include <kunit/test.h>

#include "kunit-common.h"
#include "kunit-mock-misc.h"
#include "kunit-mock-kernel.h"
#include "kunit-mock-slsi_cpuhp_monitor.h"
#include "kunit-mock-traffic_monitor.h"
#include "../load_manager.c"

static int napi_packets;

static int mock_poll(struct napi_struct *napi, int weight)
{
	int ret = napi_packets;

	if (napi_packets > weight) {
		ret = weight;
		napi_packets -= weight;
	} else {
		napi_packets = 0;
	}

	return ret;
}

static int *test_napi_poll(struct napi_struct *napi, int weight)
{
	struct napi_cpu_info *napi_cpu_info = container_of(napi, struct napi_cpu_info, napi_instance);

	printk("%s called.\n", __func__);

	if (napi_cpu_info->priv->bh->cpu_affinity->cpu[TRAFFIC_MON_CLIENT_STATE_LOW] <= smp_processor_id())
		if (weight > 0) return 0;

	return weight;
}

static void free_events_in_list(void)
{
	struct ctrl_event *event, *tmp;

	list_for_each_entry_safe(event, tmp, &load_man.ctrl_event_list, list) {
		list_del(&event->list);
		kfree(event);
	}

	return;
}

/* unit test function definition */
#if defined(CONFIG_SLSI_TRAFFIC_MON_FOR_NAN)
static void test_slsi_set_saturation_trigger_threshold(struct kunit *test)
{
#ifdef CONFIG_SOC_S5E8855 || CONFIG_SOC_S5E8865
	uint val = 15;
#else
	uint val = 50;
#endif
	slsi_set_saturation_trigger_threshold(val);
}

static void test_slsi_get_saturation_trigger_threshold(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, saturation_trigger_threshold, slsi_get_saturation_trigger_threshold());
}
#endif

static void test_negative_slsi_lbm_set_property(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_lbm_set_property(NULL));
}

static void test_negative_slsi_lbm_set_property_2(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);

	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_lbm_set_property(sdev));
}

static void test_slsi_lbm_set_property(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	sdev->service = kunit_kzalloc(test, sizeof(struct scsc_service), GFP_KERNEL);

	slsi_lbm_init(sdev);
	set_property_disable = false;
	sdev->cpu_num = TEST_NR_CPUS;
	slsi_lbm_set_cpu(sdev);
	if (!sdev->cluster_num) {
		cl_info[sdev->cluster_num].cpu_num = TEST_NR_CPUS;
		sdev->cluster_num++;
	}

	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_set_property(sdev));
	slsi_lbm_deinit(sdev);
}

static void test_push_rps_event(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	u32 state = TRAFFIC_MON_CLIENT_STATE_LOW;

	slsi_lbm_init(sdev);
	push_rps_event(dev, state);
	free_events_in_list();
	slsi_lbm_deinit(sdev);
}

static void test_push_cpu_affinity_event(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	struct ctrl_event *event, *tmp;
	u32 state = TRAFFIC_MON_CLIENT_STATE_MID;

	slsi_lbm_init(sdev);
	push_cpu_affinity_event(bh, state);
	free_events_in_list();
	slsi_lbm_deinit(sdev);
}

static void test_negative_lbm_ctrl_work_func(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	u32 state = TRAFFIC_MON_CLIENT_STATE_LOW;
	int err = 0;

	slsi_lbm_init(sdev);
	lbm_ctrl_work_func(NULL);
	slsi_lbm_deinit(sdev);
}

static void test_negative_lbm_ctrl_work_func_2(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct ctrl_event *event =  kunit_kzalloc(test, sizeof(struct ctrl_event), GFP_KERNEL);
	u32 state = TRAFFIC_MON_CLIENT_STATE_LOW;
	int err = 0;

	slsi_lbm_init(sdev);

	event->type = CPU_AFFINITY_T + 2;
	list_add_tail(&event->list, &load_man.ctrl_event_list);
	lbm_ctrl_work_func(NULL);

	slsi_lbm_deinit(sdev);
}

static void test_negative_lbm_ctrl_work_func_3(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct ctrl_event *event =  kunit_kzalloc(test, sizeof(struct ctrl_event), GFP_KERNEL);
	u32 state = TRAFFIC_MON_CLIENT_STATE_LOW;
	int err = 0;

	slsi_lbm_init(sdev);

	push_rps_event(dev, state);
	lbm_ctrl_work_func(NULL);

	slsi_lbm_deinit(sdev);
}

static void test_negative_lbm_ctrl_work_func_4(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct bh_struct *bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	u32 state = TRAFFIC_MON_CLIENT_STATE_LOW;
	int err = 0;

	slsi_lbm_init(sdev);

	push_cpu_affinity_event(bh, state);
	sdev->device_state = SLSI_DEVICE_STATE_STOPPED;
	lbm_ctrl_work_func(NULL);

	slsi_lbm_deinit(sdev);
}

static void test_negative_lbm_ctrl_work_func_5(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct bh_struct *bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	struct ctrl_event *event =  kunit_kzalloc(test, sizeof(struct ctrl_event), GFP_KERNEL);
	u32 state = TRAFFIC_MON_CLIENT_STATE_LOW;
	int err = 0;

	slsi_lbm_init(sdev);

	sdev->device_state = SLSI_DEVICE_STATE_STARTED;
	push_cpu_affinity_event(bh, state);
	lbm_ctrl_work_func(NULL);

	slsi_lbm_deinit(sdev);
}

static void test_negative_lbm_ctrl_work_func_6(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct bh_struct *bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	struct ctrl_event *event =  kunit_kzalloc(test, sizeof(struct ctrl_event), GFP_KERNEL);
	u32 state = TRAFFIC_MON_CLIENT_STATE_LOW;
	int err = 0;

	slsi_lbm_init(sdev);

	list_add_tail(&bh->list, &load_man.bh_list);
	bh->cpu_affinity = kunit_kzalloc(test, sizeof(struct cpu_affinity_ctrl_info), GFP_KERNEL);
	bh->cpu_affinity->idx = NP_TX_0;
	push_cpu_affinity_event(bh, state);
	sdev->service = scsc_mx_service_open(sdev->maxwell_core, SCSC_SERVICE_ID_WLAN, &sdev->mx_wlan_client, &err);
	lbm_ctrl_work_func(NULL);

	list_del(&bh->list);
	slsi_lbm_deinit(sdev);
}

static void test_lbm_ctrl_work_func(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct bh_struct *bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	u32 state = TRAFFIC_MON_CLIENT_STATE_LOW;
	int err = 0;

	dev->_rx = kunit_kzalloc(test, sizeof(*dev->_rx), GFP_KERNEL);
	ndev_vif->rps = kunit_kzalloc(test, sizeof(*ndev_vif->rps), GFP_KERNEL);

	slsi_lbm_init(sdev);

	push_rps_event(dev, state);
	lbm_ctrl_work_func(NULL);

	bh->cpu_affinity = kunit_kzalloc(test, sizeof(struct cpu_affinity_ctrl_info), GFP_KERNEL);
	bh->cpu_affinity->idx = NP_RX_0;
	push_cpu_affinity_event(bh, state);
	lbm_ctrl_work_func(NULL);

	sdev->device_state = SLSI_DEVICE_STATE_STARTED;
	sdev->service = scsc_mx_service_open(sdev->maxwell_core, SCSC_SERVICE_ID_WLAN, &sdev->mx_wlan_client, &err);
	push_cpu_affinity_event(bh, state);
	lbm_ctrl_work_func(NULL);

	kunit_kfree(test, bh);

	slsi_lbm_init(sdev);
	bh = slsi_lbm_register_napi(sdev, NULL, 0, 0);
	push_cpu_affinity_event(bh, state);
	lbm_ctrl_work_func(NULL);

	bh = slsi_lbm_register_napi(sdev, NULL, 0, NP_TX_0);
	push_cpu_affinity_event(bh, state);
	lbm_ctrl_work_func(NULL);

	bh = slsi_lbm_register_threaded_napi(sdev, NULL, 0, NP_RX_0);
	push_cpu_affinity_event(bh, state);
	lbm_ctrl_work_func(NULL);
	slsi_netdev_napi_affinity_set(&bh->bh_priv.napi.napi_instance, threaded_napi_cpus_default);

	slsi_lbm_deinit(sdev);
}

static void test_slsi_lbm_init(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);

	slsi_lbm_init(sdev);
	slsi_lbm_deinit(sdev);
}

static void test_slsi_lbm_deinit(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);

	slsi_lbm_init(sdev);
	slsi_lbm_deinit(sdev);
}

static void test_negative_slsi_lbm_netdev_activate(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);

	ndev_vif->vif_type = FAPI_VIFTYPE_PRECONNECT;

	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_netdev_activate(sdev, dev));
}

static void test_slsi_lbm_netdev_activate(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);

	dev->_rx = kunit_kzalloc(test, sizeof(*dev->_rx), GFP_KERNEL);
	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_netdev_activate(sdev, dev));

	if (dev->_rx->rps_map) {
		kfree(dev->_rx->rps_map);
		dev->_rx->rps_map = NULL;
	}

	sdev->service = kunit_kzalloc(test, sizeof(struct scsc_service), GFP_KERNEL);
	sdev->service->id = SCSC_SERVICE_ID_INVALID;

	slsi_lbm_init(sdev);
	set_property_disable = true;
	slsi_lbm_set_property(sdev);
	ndev_vif->ifnum = SLSI_NET_INDEX_WLAN;

	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_netdev_activate(sdev, dev));

	if (ndev_vif->rps) {
		kfree(ndev_vif->rps);
		ndev_vif->rps = NULL;
	}

	slsi_lbm_deinit(sdev);
}

static void test_slsi_lbm_netdev_deactivate(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct bh_struct *bh;
	struct ctrl_event *event, *tmp;

	slsi_lbm_init(sdev);
	dev->_rx = kunit_kzalloc(test, sizeof(*dev->_rx), GFP_KERNEL);
	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_netdev_deactivate(sdev, dev, ndev_vif));

	ndev_vif->rps = kzalloc(sizeof(*ndev_vif->rps), GFP_KERNEL);
	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_netdev_deactivate(sdev, dev, ndev_vif));

	slsi_lbm_deinit(sdev);
}

static void test_negative_slsi_lbm_register_napi(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	int irq = 0;
	int idx = NP_TX_0;

	sdev->cpu_num = 0;

	KUNIT_EXPECT_EQ(test, NULL, slsi_lbm_register_napi(sdev, NULL, irq, idx));
}

static void test_slsi_lbm_register_napi(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	int irq = 0;
	int idx = NP_TX_0;

	slsi_lbm_init(sdev);

	KUNIT_EXPECT_PTR_NE(test, NULL, slsi_lbm_register_napi(sdev, NULL, irq, idx));

	slsi_lbm_deinit(sdev);
}


static void test_slsi_lbm_register_threaded_napi(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	int irq = 0;
	int idx = NP_TX_0;

	slsi_lbm_init(sdev);
	KUNIT_EXPECT_PTR_NE(test, NULL, slsi_lbm_register_threaded_napi(sdev, NULL, irq, idx));
	slsi_lbm_deinit(sdev);
}

static void test_slsi_lbm_register_tasklet(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	int irq = 0;

	slsi_lbm_init(sdev);
	KUNIT_EXPECT_PTR_NE(test, NULL, slsi_lbm_register_tasklet(sdev, NULL, irq));
	slsi_lbm_deinit(sdev);
}

static void test_slsi_lbm_register_workqueue(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	int irq = 0;

	slsi_lbm_init(sdev);
	KUNIT_EXPECT_PTR_NE(test, NULL, slsi_lbm_register_workqueue(sdev, NULL, irq));
	slsi_lbm_deinit(sdev);
}

static void test_negative_slsi_lbm_register_cpu_affinity_control(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;
	int idx = 0;

	KUNIT_EXPECT_NULL(test, slsi_lbm_register_cpu_affinity_control(bh, idx));
}

static void test_negative_slsi_lbm_register_cpu_affinity_control_2(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;
	int idx = 0;

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->type = TL_T;

	KUNIT_EXPECT_NULL(test, slsi_lbm_register_cpu_affinity_control(bh, idx));
}

static void test_negative_slsi_lbm_register_cpu_affinity_control_3(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;
	int idx = 0;

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->type = WQ_T;

	KUNIT_EXPECT_NULL(test, slsi_lbm_register_cpu_affinity_control(bh, idx));
}

static void test_negative_slsi_lbm_register_cpu_affinity_control_4(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;
	int idx = NP_TX_0;

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->type = NP_T;

	KUNIT_EXPECT_NULL(test, slsi_lbm_register_cpu_affinity_control(bh, idx));
}

static void test_slsi_lbm_register_cpu_affinity_control(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;
	int idx = 0;

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->sdev = sdev;
	slsi_lbm_init(bh->sdev);
	KUNIT_EXPECT_NOT_NULL(test, slsi_lbm_register_cpu_affinity_control(bh, idx));
	slsi_lbm_unregister_cpu_affinity_control(bh->sdev, bh);

	slsi_lbm_deinit(bh->sdev);
}

static void test_negative_slsi_lbm_register_io_saturation_control(struct kunit *test)
{
	struct bh_struct *bh = NULL;

	KUNIT_EXPECT_EQ(test, NULL, slsi_lbm_register_io_saturation_control(bh));
}

static void test_slsi_lbm_register_io_saturation_control(struct kunit *test)
{
	struct bh_struct *bh = NULL;

	KUNIT_EXPECT_PTR_EQ(test, NULL, slsi_lbm_register_io_saturation_control(bh));

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	KUNIT_EXPECT_PTR_NE(test, NULL, slsi_lbm_register_io_saturation_control(bh));

	if (bh->io_saturation) {
		slsi_lbm_unregister_io_saturation_control(bh);
	}
}

static void test_negative_slsi_lbm_register_rps_control(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	const int mid = 50;
	const int high = 100;

	ndev_vif->rps = kunit_kzalloc(test, sizeof(*ndev_vif->rps), GFP_KERNEL);

	KUNIT_EXPECT_NOT_NULL(test, slsi_lbm_register_rps_control(dev, mid, high));
}

static void test_negative_slsi_lbm_register_rps_control_2(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	const int mid = 50;
	const int high = 100;

	ndev_vif->sdev = NULL;

	KUNIT_EXPECT_NULL(test, slsi_lbm_register_rps_control(dev, mid, high));
}

static void test_slsi_lbm_register_rps_control(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	const int mid = 50;
	const int high = 100;

	ndev_vif->sdev = sdev;
	KUNIT_EXPECT_NOT_NULL(test, slsi_lbm_register_rps_control(dev, mid, high));

	if (ndev_vif->rps) {
		kfree(ndev_vif->rps);
		ndev_vif->rps = NULL;
	}
}

static void test_negative_slsi_lbm_unregister_bh(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;

	slsi_lbm_init(sdev);

	KUNIT_EXPECT_EQ(test, -ENOENT, slsi_lbm_unregister_bh(bh));

	slsi_lbm_deinit(sdev);
}

static void test_negative_slsi_lbm_unregister_bh_2(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;

	slsi_lbm_init(sdev);

	bh = kunit_kzalloc(test, sizeof(*bh), GFP_KERNEL);
	bh->type = -1;
	list_add(&bh->list, &load_man.bh_list);
	KUNIT_EXPECT_EQ(test, -ENOENT, slsi_lbm_unregister_bh(bh));

	slsi_lbm_deinit(sdev);
}

static void test_slsi_lbm_unregister_bh(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;

	slsi_lbm_init(sdev);

	bh = slsi_lbm_register_napi(sdev, NULL, 0, 0);
	test_and_set_bit(SLSI_HIP_NAPI_STATE_ENABLED, &bh->bh_priv.napi.napi_state);
	push_cpu_affinity_event(bh, TRAFFIC_MON_CLIENT_STATE_LOW);
	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_unregister_bh(bh));

	bh = slsi_lbm_register_workqueue(sdev, NULL, 0);
	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_unregister_bh(bh));

#ifndef CONFIG_SLSI_RFB_THREADED_NAPI
	bh = slsi_lbm_register_tasklet(sdev, NULL, 0);
	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_unregister_bh(bh));
#endif

	bh = slsi_lbm_register_threaded_napi(sdev, NULL, 0, 0);
	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_unregister_bh(bh));

	slsi_lbm_deinit(sdev);
}

static void test_negative_slsi_lbm_unregister_cpu_affinity_control(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;

	slsi_lbm_unregister_cpu_affinity_control(sdev, bh);
}

static void test_negative_slsi_lbm_unregister_cpu_affinity_control_2(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;


	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->cpu_affinity = NULL;
	slsi_lbm_unregister_cpu_affinity_control(sdev, bh);
}

static void test_slsi_lbm_unregister_cpu_affinity_control(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;

	slsi_lbm_unregister_cpu_affinity_control(sdev, bh);

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->cpu_affinity = kzalloc(sizeof(struct cpu_affinity_ctrl_info), GFP_KERNEL);
	slsi_lbm_unregister_cpu_affinity_control(sdev, bh);

	KUNIT_EXPECT_EQ(test, NULL, bh->cpu_affinity);
}

static void test_negative_slsi_lbm_unregister_io_saturation_control(struct kunit *test)
{
	struct bh_struct *bh = NULL;

	slsi_lbm_unregister_io_saturation_control(bh);
}

static void test_negative_slsi_lbm_unregister_io_saturation_control_2(struct kunit *test)
{
	struct bh_struct *bh = NULL;

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->io_saturation = NULL;
	slsi_lbm_unregister_io_saturation_control(bh);
}

static void test_slsi_lbm_unregister_io_saturation_control(struct kunit *test)
{
	struct bh_struct *bh = NULL;

	slsi_lbm_unregister_io_saturation_control(bh);

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->io_saturation = kzalloc(sizeof(struct io_saturatioin_ctrl_info), GFP_KERNEL);
	slsi_lbm_unregister_io_saturation_control(bh);

	KUNIT_EXPECT_EQ(test, NULL, bh->io_saturation);
}

static void test_negative_slsi_lbm_unregister_rps_control(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);

	slsi_lbm_unregister_rps_control(dev);
}

static void test_slsi_lbm_unregister_rps_control(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);

	ndev_vif->rps = kzalloc(sizeof(*ndev_vif->rps), GFP_KERNEL);

	slsi_lbm_init(sdev);
	push_rps_event(dev, TRAFFIC_MON_CLIENT_STATE_LOW);
	slsi_lbm_unregister_rps_control(dev);
	KUNIT_EXPECT_EQ(test, NULL, ndev_vif->rps);
	slsi_lbm_deinit(sdev);
}

static void test_slsi_napi_add(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct napi_struct napi_inst;

	slsi_lbm_init(sdev);
	slsi_napi_add(dev, &napi_inst, mock_poll, NP_RX_0);
	slsi_napi_add(dev, &napi_inst, mock_poll, NP_TX_0);
	slsi_lbm_deinit(sdev);
}

static void test_slsi_napi_del(struct kunit *test) {
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh;

	slsi_lbm_init(sdev);
	sdev->cpu_num = TEST_NR_CPUS;
	slsi_lbm_set_cpu(sdev);
	if (!sdev->cluster_num) {
		cl_info[sdev->cluster_num].cpu_num = TEST_NR_CPUS;
		sdev->cluster_num++;
	}

	bh = slsi_lbm_register_threaded_napi(sdev, mock_poll, 0, NP_TX_0);
	slsi_napi_del(bh);
	slsi_lbm_unregister_bh(bh);
	slsi_lbm_deinit(sdev);
}

static void test_slsi_napi_enable(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh;

	slsi_lbm_init(sdev);
	sdev->cpu_num = TEST_NR_CPUS;
	slsi_lbm_set_cpu(sdev);
	if (!sdev->cluster_num) {
		cl_info[sdev->cluster_num].cpu_num = TEST_NR_CPUS;
		sdev->cluster_num++;
	}

	bh = slsi_lbm_register_napi(sdev, mock_poll, 0, NP_RX_0);
	slsi_napi_enable(bh);
	slsi_lbm_unregister_bh(bh);
	slsi_lbm_deinit(sdev);
}

static void test_slsi_napi_disable(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh;

	slsi_lbm_init(sdev);
	sdev->cpu_num = TEST_NR_CPUS;
	slsi_lbm_set_cpu(sdev);
	if (!sdev->cluster_num) {
		cl_info[sdev->cluster_num].cpu_num = TEST_NR_CPUS;
		sdev->cluster_num++;
	}

	bh = slsi_lbm_register_napi(sdev, mock_poll, 0, NP_RX_0);
	slsi_napi_disable(bh);
	slsi_lbm_unregister_bh(bh);
	slsi_lbm_deinit(sdev);
}

static void test_trigger_napi(struct kunit *test)
{
	struct napi_cpu_info *napi_cpu_info = kunit_kzalloc(test, sizeof(struct napi_cpu_info), GFP_KERNEL);


	trigger_napi((void *)napi_cpu_info);
}

static void test_slsi_lbm_threaded_napi_poll_basic(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh;
	struct napi_struct *napi_inst;
	int budget = NAPI_POLL_WEIGHT;

	slsi_lbm_init(sdev);
	bh = slsi_lbm_register_threaded_napi(sdev, mock_poll, 0, NP_RX_0);
	napi_inst = &bh->bh_priv.napi.napi_instance;

	napi_packets = NAPI_POLL_WEIGHT % 10;
	KUNIT_EXPECT_EQ(test, budget, slsi_lbm_threaded_napi_poll(napi_inst, budget));

	napi_packets += budget;
	KUNIT_EXPECT_EQ(test, budget, slsi_lbm_threaded_napi_poll(napi_inst, budget));

	napi_packets = 0;
	KUNIT_EXPECT_EQ(test, napi_packets, slsi_lbm_threaded_napi_poll(napi_inst, budget));

	slsi_lbm_unregister_bh(bh);
	slsi_lbm_deinit(sdev);
}

static void test_slsi_lbm_napi_poll_basic(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh;
	struct napi_struct *napi_inst;
	int budget = NAPI_POLL_WEIGHT;

	slsi_lbm_init(sdev);
	sdev->cpu_num = TEST_NR_CPUS;
	slsi_lbm_set_cpu(sdev);
	if (!sdev->cluster_num) {
		cl_info[sdev->cluster_num].cpu_num = TEST_NR_CPUS;
		sdev->cluster_num++;
	}

	bh = slsi_lbm_register_napi(sdev, mock_poll, 0, NP_RX_0);
	napi_inst = &bh->bh_priv.napi.cpu_info[smp_processor_id()].napi_instance;

	napi_packets = NAPI_POLL_WEIGHT % 10;
	KUNIT_EXPECT_EQ(test, budget, slsi_lbm_napi_poll(napi_inst, budget));

	napi_packets += budget;
	KUNIT_EXPECT_EQ(test, budget, slsi_lbm_napi_poll(napi_inst, budget));

	napi_packets = 0;
	KUNIT_EXPECT_EQ(test, napi_packets, slsi_lbm_napi_poll(napi_inst, budget));

	slsi_lbm_unregister_bh(bh);
	slsi_lbm_deinit(sdev);
}

static void test_negative_slsi_lbm_napi_poll(struct kunit *test)
{
	struct bh_struct *bh_tmp;
	struct napi_struct *p_napi;
	int budget = 0;
	int work_done = budget;

	bh_tmp = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh_tmp->bh_priv.napi.bh = bh_tmp;
	bh_tmp->bh_priv.napi.poll = test_napi_poll;
	bh_tmp->bh_priv.napi.cpu_info = kunit_kzalloc(test,
						      (sizeof(struct napi_cpu_info) * (smp_processor_id() + 1)),
						      GFP_KERNEL);
	if (!bh_tmp->bh_priv.napi.cpu_info) {
		kunit_log(KERN_INFO, test, "failed to alloc cpu_info %s\n", __func__);
		return;
	}
	bh_tmp->bh_priv.napi.cpu_info[smp_processor_id()].priv = &bh_tmp->bh_priv.napi;
	bh_tmp->bh_priv.napi.cpu_info[smp_processor_id() + 1].priv = &bh_tmp->bh_priv.napi;
	bh_tmp->cpu_affinity = kunit_kzalloc(test, sizeof(struct cpu_affinity_ctrl_info), GFP_KERNEL);
	bh_tmp->cpu_affinity->state = TRAFFIC_MON_CLIENT_STATE_LOW;
	bh_tmp->cpu_affinity->cpu[TRAFFIC_MON_CLIENT_STATE_LOW] = smp_processor_id() + 1;
	p_napi = &bh_tmp->bh_priv.napi.cpu_info[smp_processor_id()].napi_instance;

	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_napi_poll(p_napi, budget));

}

static void test_slsi_lbm_napi_poll(struct kunit *test)
{
	struct bh_struct *bh_tmp;
	struct napi_struct *p_napi;
	int budget = 0;
	int work_done = budget;

	bh_tmp = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh_tmp->bh_priv.napi.bh = bh_tmp;
	bh_tmp->bh_priv.napi.poll = test_napi_poll;
	bh_tmp->bh_priv.napi.cpu_info = kunit_kzalloc(test,
						      (sizeof(struct napi_cpu_info) * (smp_processor_id() + 1)),
						      GFP_KERNEL);
	if (!bh_tmp->bh_priv.napi.cpu_info) {
		kunit_log(KERN_INFO, test, "failed to alloc cpu_info %s\n", __func__);
		return;
	}
	bh_tmp->bh_priv.napi.cpu_info[smp_processor_id()].priv = &bh_tmp->bh_priv.napi;
	bh_tmp->cpu_affinity = kunit_kzalloc(test, sizeof(struct cpu_affinity_ctrl_info), GFP_KERNEL);
	bh_tmp->cpu_affinity->state = TRAFFIC_MON_CLIENT_STATE_LOW;
	p_napi = &bh_tmp->bh_priv.napi.cpu_info[smp_processor_id()].napi_instance;

	bh_tmp->io_saturation = kunit_kzalloc(test, sizeof(struct io_saturatioin_ctrl_info), GFP_KERNEL);
	bh_tmp->cpu_affinity->curr_cpu = smp_processor_id();
	bh_tmp->cpu_affinity->cpu[TRAFFIC_MON_CLIENT_STATE_HIGH] = 8;
	bh_tmp->cpu_affinity->cpu[TRAFFIC_MON_CLIENT_STATE_LOW] = smp_processor_id();

	KUNIT_EXPECT_EQ(test, work_done, slsi_lbm_napi_poll(p_napi, budget));

	budget = 1;
	KUNIT_EXPECT_EQ(test, work_done, slsi_lbm_napi_poll(p_napi, budget));
}

static void test_negative_slsi_lbm_run_bh(struct kunit *test)
{
	struct bh_struct *bh;

	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_run_bh(bh));
}

static void test_negative_slsi_lbm_run_bh_2(struct kunit *test)
{
	struct bh_struct *bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);

	bh->type = -1;
	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_run_bh(bh));
}

static void test_slsi_lbm_run_bh(struct kunit *test)
{
	struct bh_struct *bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);

	bh->type = NP_T;
	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_run_bh(bh));

	bh->type = THNP_T;
	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_run_bh(bh));

	bh->type = WQ_T;
	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_run_bh(bh));

	bh->type = TL_T;
	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_run_bh(bh));
}

static void test_negative_slsi_lbm_traffic_mon_irq_affinity_cb(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	struct ctrl_event *event, *tmp;
	u32 state = TRAFFIC_MON_CLIENT_STATE_MID;
	u32 tput_tx = 100000000;
	u32 tput_rx = 200000000;

	bh->sdev = sdev;
	sdev->agg_dev_throughput_tx = 50;
	slsi_lbm_traffic_mon_irq_affinity_cb((void *)bh, state, tput_tx, tput_rx);

	KUNIT_EXPECT_EQ(test, 50, sdev->agg_dev_throughput_tx);
}

static void test_negative_slsi_lbm_traffic_mon_irq_affinity_cb_2(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	struct ctrl_event *event, *tmp;
	u32 state = TRAFFIC_MON_CLIENT_STATE_LOW;
	u32 tput_tx = 100000000;
	u32 tput_rx = 200000000;

	bh->sdev = sdev;
	sdev->agg_dev_throughput_tx = 50;
	bh->cpu_affinity = kunit_kzalloc(test, sizeof(struct cpu_affinity_ctrl_info), GFP_KERNEL);
	bh->cpu_affinity->state = TRAFFIC_MON_CLIENT_STATE_LOW;

	slsi_lbm_traffic_mon_irq_affinity_cb((void *)bh, state, tput_tx, tput_rx);
	KUNIT_EXPECT_EQ(test, tput_tx, sdev->agg_dev_throughput_tx);
}

static void test_negative_slsi_lbm_traffic_mon_irq_affinity_cb_3(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	struct ctrl_event *event, *tmp;
	u32 state = TRAFFIC_MON_CLIENT_STATE_HIGH;
	u32 tput_tx = 100000000;
	u32 tput_rx = 200000000;

	bh->sdev = sdev;
	sdev->agg_dev_throughput_tx = 50;
	bh->cpu_affinity = kunit_kzalloc(test, sizeof(struct cpu_affinity_ctrl_info), GFP_KERNEL);
	bh->cpu_affinity->state = TRAFFIC_MON_CLIENT_STATE_OVERRIDE;

	slsi_lbm_traffic_mon_irq_affinity_cb((void *)bh, state, tput_tx, tput_rx);
	KUNIT_EXPECT_NE(test, state, bh->cpu_affinity->state);
}

static void test_slsi_lbm_traffic_mon_irq_affinity_cb(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	struct ctrl_event *event, *tmp;
	u32 state = TRAFFIC_MON_CLIENT_STATE_LOW;
	u32 tput_tx = 100000000;
	u32 tput_rx = 200000000;

	slsi_lbm_init(sdev);
	bh = slsi_lbm_register_napi(sdev, mock_poll, 0, NP_RX_0);
	bh->cpu_affinity = kunit_kzalloc(test, sizeof(struct cpu_affinity_ctrl_info), GFP_KERNEL);
	bh->cpu_affinity->state = TRAFFIC_MON_CLIENT_STATE_MID;

	slsi_lbm_traffic_mon_irq_affinity_cb((void *)bh, state, tput_tx, tput_rx);
	KUNIT_EXPECT_EQ(test, state, bh->cpu_affinity->state);

	slsi_lbm_deinit(sdev);
}

static void test_negative_slsi_lbm_traffic_mon_rps_affinity_cb(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	u32 state = TRAFFIC_MON_CLIENT_STATE_MID;
	u32 tput_tx = 100000000;
	u32 tput_rx = 200000000;

	ndev_vif->rps = kunit_kzalloc(test, sizeof(*ndev_vif->rps), GFP_KERNEL);
	ndev_vif->rps->state = TRAFFIC_MON_CLIENT_STATE_MID;

	slsi_lbm_traffic_mon_rps_affinity_cb((void *)dev, state, tput_tx, tput_rx);
	KUNIT_EXPECT_EQ(test, tput_tx, sdev->agg_dev_throughput_tx);
}

static void test_negative_slsi_lbm_traffic_mon_rps_affinity_cb_2(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	u32 state = TRAFFIC_MON_CLIENT_STATE_HIGH;
	u32 tput_tx = 100000000;
	u32 tput_rx = 200000000;

	ndev_vif->rps = kunit_kzalloc(test, sizeof(*ndev_vif->rps), GFP_KERNEL);
	ndev_vif->rps->state = TRAFFIC_MON_CLIENT_STATE_OVERRIDE;

	slsi_lbm_traffic_mon_rps_affinity_cb((void *)dev, state, tput_tx, tput_rx);
	KUNIT_EXPECT_NE(test, state, ndev_vif->rps->state);
}

static void test_slsi_lbm_traffic_mon_rps_affinity_cb(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	u32 state = TRAFFIC_MON_CLIENT_STATE_MID;
	u32 tput_tx = 100000000;
	u32 tput_rx = 200000000;

	ndev_vif->rps = kunit_kzalloc(test, sizeof(*ndev_vif->rps), GFP_KERNEL);
	ndev_vif->rps->state = TRAFFIC_MON_CLIENT_STATE_OVERRIDE;

	slsi_lbm_init(sdev);
	slsi_lbm_traffic_mon_rps_affinity_cb((void *)dev, state, tput_tx, tput_rx);
	KUNIT_EXPECT_EQ(test, state, ndev_vif->rps->state);
	free_events_in_list();

	slsi_lbm_deinit(sdev);
}

#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
static void test_cpu_status_change_for_affinity(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	struct ctrl_event *event, *tmp;
	u32 state = TRAFFIC_MON_CLIENT_STATE_LOW;
	int cpu = 0;
	bool is_online = true;

#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	bh->sdev = sdev;
#endif
	slsi_lbm_init(sdev);
	sdev->cpu_num = TEST_NR_CPUS;
	slsi_lbm_set_cpu(sdev);
	if (!sdev->cluster_num) {
		cl_info[sdev->cluster_num].cpu_num = TEST_NR_CPUS;
		sdev->cluster_num++;
	}
	sdev->service = kunit_kzalloc(test, sizeof(struct scsc_service), GFP_KERNEL);
	slsi_lbm_set_property(sdev);

	bh->cpu_affinity = kunit_kzalloc(test, sizeof(struct cpu_affinity_ctrl_info), GFP_KERNEL);
	bh->cpu_affinity->idx = 0;
	bh->cpu_affinity->state = state;
	cpu_status_change_for_affinity(bh, state, cpu, is_online);
	free_events_in_list();

	is_online = false;
	bh->cpu_affinity->cpu[state] = cpu;
	cpu_status_change_for_affinity(bh, state, cpu, is_online);
	free_events_in_list();

	load_man.cpu_avail[napi_cpu[bh->cpu_affinity->idx][state]] = true;
	cpu_status_change_for_affinity(bh, state, cpu, is_online);
	free_events_in_list();

	load_man.cpu_avail = NULL;
	cpu_status_change_for_affinity(bh, state, cpu, is_online);

	slsi_lbm_deinit(sdev);
}

static void test_cpu_status_change_for_rps(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	u32 state = 0;
	int cpu = 1;

	slsi_lbm_init(sdev);
	ndev_vif->rps = kunit_kzalloc(test, sizeof(*ndev_vif->rps), GFP_KERNEL);
	ndev_vif->rps->state = state;
	ndev_vif->rps->rps[state][0] = '5';
	ndev_vif->rps->rps[state][1] = '0';
	KUNIT_EXPECT_EQ(test, 0, cpu_status_change_for_rps(dev, state, cpu, false));

	ndev_vif->rps->rps[state][0] = '6';
	ndev_vif->rps->rps[state][1] = '0';
	test_and_set_bit(cpu, ndev_vif->rps->rps[state]);
	KUNIT_EXPECT_EQ(test, 0, cpu_status_change_for_rps(dev, state, cpu, true));

	slsi_lbm_unregister_rps_control(dev);
	slsi_lbm_deinit(sdev);
}

static void test_slsi_lbm_cpuhp_online_cb(struct kunit *test)
{
	int cpu = 0;
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	int ifnum;

	ndev_vif->rps = kunit_kzalloc(test, sizeof(*ndev_vif->rps), GFP_KERNEL);

	for (ifnum = SLSI_NET_INDEX_P2P; ifnum < CONFIG_SCSC_WLAN_MAX_INTERFACES; ifnum++) {
		dev = kunit_kzalloc(test, sizeof(struct net_device) + sizeof(struct netdev_vif), GFP_KERNEL);
		sdev->netdev[ifnum] = dev;
	}

	slsi_lbm_init(sdev);

	slsi_lbm_register_napi(sdev, NULL, 0, 0);
	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_cpuhp_online_cb(cpu, (void *)sdev));
	slsi_lbm_deinit(sdev);
}

static void test_slsi_lbm_cpuhp_offline_cb(struct kunit *test)
{
	int cpu = 0;
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	int ifnum;

	ndev_vif->rps = kunit_kzalloc(test, sizeof(*ndev_vif->rps), GFP_KERNEL);

	for (ifnum = SLSI_NET_INDEX_P2P; ifnum < CONFIG_SCSC_WLAN_MAX_INTERFACES; ifnum++) {
		dev = kunit_kzalloc(test, sizeof(struct net_device) + sizeof(struct netdev_vif), GFP_KERNEL);
		sdev->netdev[ifnum] = dev;
	}

	slsi_lbm_init(sdev);

	slsi_lbm_register_napi(sdev, NULL, 0, 0);
	KUNIT_EXPECT_EQ(test, 0, slsi_lbm_cpuhp_offline_cb(cpu, (void *)sdev));
	slsi_lbm_deinit(sdev);
}
#endif

static void test_slsi_lbm_state_change_for_affinity(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	struct ctrl_event *event, *tmp;
	u32 state = TRAFFIC_MON_CLIENT_STATE_LOW;
	int target_cpu;

#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	bh->sdev = sdev;
#endif
	bh->cpu_affinity = kunit_kzalloc(test, sizeof(struct cpu_affinity_ctrl_info), GFP_KERNEL);
	bh->cpu_affinity->idx = 0;

	slsi_lbm_init(sdev);
	slsi_lbm_state_change_for_affinity(bh, state, -1);
	free_events_in_list();

	state = TRAFFIC_MON_CLIENT_STATE_MID;
	slsi_lbm_state_change_for_affinity(bh, state, -1);
	free_events_in_list();

	target_cpu = napi_cpu[bh->cpu_affinity->idx][state];
	load_man.cpu_avail[target_cpu] = false;
	bh->cpu_affinity->curr_cpu = target_cpu;
	slsi_lbm_state_change_for_affinity(bh, state, -1);
	free_events_in_list();

	bh->cpu_affinity->curr_cpu = target_cpu + 1;
	slsi_lbm_state_change_for_affinity(bh, state, -1);

	slsi_lbm_deinit(sdev);
}

static void test_slsi_lbm_rps_map_set(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	char *buf = "1a";
	size_t len = 3;

	slsi_lbm_rps_map_set(dev, buf, len);
}

static void test_negative_slsi_lbm_freeze(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh;

	slsi_lbm_init(sdev);

	bh = slsi_lbm_register_napi(sdev, NULL, 0, 0);
	bh->type = -1;
	slsi_lbm_freeze();
	slsi_lbm_deinit(sdev);
}
static void test_slsi_lbm_freeze(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh;

	slsi_lbm_init(sdev);

	bh = slsi_lbm_register_napi(sdev, NULL, 0, 0);
	test_and_set_bit(SLSI_HIP_NAPI_STATE_ENABLED, &bh->bh_priv.napi.napi_state);

	bh->type = NP_T;
	slsi_lbm_freeze();

	bh->type = THNP_T;
	slsi_lbm_freeze();

	bh->type = WQ_T;
	slsi_lbm_freeze();

	bh->type = TL_T;
	slsi_lbm_freeze();

	bh->type = -1;
	slsi_lbm_freeze();
	slsi_lbm_deinit(sdev);
}

static void test_negative_slsi_lbm_setup(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;
	int budget = 0;
	int work_done = budget;

	slsi_lbm_setup(bh);
}

static void test_negative_slsi_lbm_setup_2(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;
	int budget = 0;
	int work_done = budget;

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->sdev = NULL;

	slsi_lbm_setup(bh);
}

static void test_negative_slsi_lbm_setup_3(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;
	int budget = 0;
	int work_done = budget;

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->sdev = sdev;
	bh->sdev->service = NULL;

	slsi_lbm_setup(bh);

}

static void test_negative_slsi_lbm_setup_4(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;
	int budget = 0;
	int work_done = budget;

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->sdev = sdev;
	bh->sdev->service = kunit_kzalloc(test, sizeof(struct scsc_service), GFP_KERNEL);
	atomic_set(&bh->sdev->hip.hip_state, SLSI_HIP_STATE_STOPPED);

	slsi_lbm_setup(bh);
}

static void test_negative_slsi_lbm_setup_5(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;
	int budget = 0;
	int work_done = budget;

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->sdev = sdev;
	bh->sdev->service = kunit_kzalloc(test, sizeof(struct scsc_service), GFP_KERNEL);

	atomic_set(&bh->sdev->hip.hip_state, SLSI_HIP_STATE_STARTED);

	bh->type = TL_T;
	slsi_lbm_setup(bh);
}

static void test_slsi_lbm_setup(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;
	int budget = 0;
	int work_done = budget;

	slsi_lbm_setup(bh);

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->sdev = sdev;
	bh->sdev->service = kunit_kzalloc(test, sizeof(struct scsc_service), GFP_KERNEL);

	atomic_set(&bh->sdev->hip.hip_state, SLSI_HIP_STATE_STARTED);
	test_and_clear_bit(SLSI_HIP_NAPI_STATE_ENABLED, &bh->bh_priv.napi.napi_state);

	bh->type = NP_T;
	slsi_lbm_setup(bh);

	bh->type = THNP_T;
	slsi_lbm_setup(bh);
}

#ifndef CONFIG_SCSC_WLAN_TX_API_V2
static void test_negative_slsi_lbm_disable_tx_napi(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;

	slsi_lbm_init(sdev);

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->type = TL_T;
	list_add_tail(&bh->list, &load_man.bh_list);

	slsi_lbm_disable_tx_napi();

	list_del(&bh->list);
	slsi_lbm_deinit(sdev);
}

static void test_slsi_lbm_disable_tx_napi(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);

	slsi_lbm_init(sdev);
	slsi_lbm_disable_tx_napi();
	slsi_lbm_deinit(sdev);
}

static void test_negative_slsi_lbm_enable_tx_napi(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct bh_struct *bh = NULL;

	slsi_lbm_init(sdev);

	bh = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	bh->type = TL_T;
	list_add_tail(&bh->list, &load_man.bh_list);

	slsi_lbm_enable_tx_napi();

	list_del(&bh->list);
	slsi_lbm_deinit(sdev);
}
static void test_slsi_lbm_enable_tx_napi(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);

	slsi_lbm_init(sdev);
	slsi_lbm_enable_tx_napi();
	slsi_lbm_deinit(sdev);
}
#endif

static void test_slsi_lbm_get_napi_cpu(struct kunit *test)
{
	int idx = 0;
	u32 state = 0;

	napi_cpu[idx][state] = 5;
	KUNIT_EXPECT_EQ(test, napi_cpu[idx][state], slsi_lbm_get_napi_cpu(idx, state));
}

/* Test fictures */
static int load_manager_test_init(struct kunit *test)
{
	test_dev_init(test);

	set_property_disable = false;
	kunit_log(KERN_INFO, test, "%s: completed.", __func__);
	return 0;
}

static void load_manager_test_exit(struct kunit *test)
{
	kunit_log(KERN_INFO, test, "%s: completed.", __func__);
}

/* KUnit testcase definitions */
static struct kunit_case load_manager_test_cases[] = {
#if defined(CONFIG_SLSI_TRAFFIC_MON_FOR_NAN)
	KUNIT_CASE(test_slsi_set_saturation_trigger_threshold),
	KUNIT_CASE(test_slsi_get_saturation_trigger_threshold),
#endif
	KUNIT_CASE(test_negative_slsi_lbm_set_property),
	KUNIT_CASE(test_negative_slsi_lbm_set_property_2),
	KUNIT_CASE(test_slsi_lbm_set_property),
	KUNIT_CASE(test_push_rps_event),
	KUNIT_CASE(test_push_cpu_affinity_event),
	KUNIT_CASE(test_negative_lbm_ctrl_work_func),
	KUNIT_CASE(test_negative_lbm_ctrl_work_func_2),
	KUNIT_CASE(test_negative_lbm_ctrl_work_func_3),
	KUNIT_CASE(test_negative_lbm_ctrl_work_func_4),
	KUNIT_CASE(test_negative_lbm_ctrl_work_func_5),
	KUNIT_CASE(test_negative_lbm_ctrl_work_func_6),
	KUNIT_CASE(test_lbm_ctrl_work_func),
	KUNIT_CASE(test_slsi_lbm_init),
	KUNIT_CASE(test_slsi_lbm_deinit),
	KUNIT_CASE(test_negative_slsi_lbm_netdev_activate),
	KUNIT_CASE(test_slsi_lbm_netdev_activate),
	KUNIT_CASE(test_slsi_lbm_netdev_deactivate),
	KUNIT_CASE(test_negative_slsi_lbm_register_napi),
	KUNIT_CASE(test_slsi_lbm_register_napi),
	KUNIT_CASE(test_slsi_lbm_register_threaded_napi),
#ifndef CONFIG_SLSI_RFB_THREADED_NAPI
	KUNIT_CASE(test_slsi_lbm_register_tasklet),
#endif
	KUNIT_CASE(test_slsi_lbm_register_workqueue),
	KUNIT_CASE(test_negative_slsi_lbm_register_cpu_affinity_control),
	KUNIT_CASE(test_negative_slsi_lbm_register_cpu_affinity_control_2),
	KUNIT_CASE(test_negative_slsi_lbm_register_cpu_affinity_control_3),
	KUNIT_CASE(test_negative_slsi_lbm_register_cpu_affinity_control_4),
	KUNIT_CASE(test_slsi_lbm_register_cpu_affinity_control),
	KUNIT_CASE(test_negative_slsi_lbm_register_io_saturation_control),
	KUNIT_CASE(test_slsi_lbm_register_io_saturation_control),
	KUNIT_CASE(test_negative_slsi_lbm_register_rps_control),
	KUNIT_CASE(test_negative_slsi_lbm_register_rps_control_2),
	KUNIT_CASE(test_slsi_lbm_register_rps_control),
	KUNIT_CASE(test_negative_slsi_lbm_unregister_bh),
	KUNIT_CASE(test_negative_slsi_lbm_unregister_bh_2),
	KUNIT_CASE(test_slsi_lbm_unregister_bh),
	KUNIT_CASE(test_negative_slsi_lbm_unregister_cpu_affinity_control),
	KUNIT_CASE(test_negative_slsi_lbm_unregister_cpu_affinity_control_2),
	KUNIT_CASE(test_slsi_lbm_unregister_cpu_affinity_control),
	KUNIT_CASE(test_negative_slsi_lbm_unregister_io_saturation_control),
	KUNIT_CASE(test_negative_slsi_lbm_unregister_io_saturation_control_2),
	KUNIT_CASE(test_slsi_lbm_unregister_io_saturation_control),
	KUNIT_CASE(test_negative_slsi_lbm_unregister_rps_control),
	KUNIT_CASE(test_slsi_lbm_unregister_rps_control),
	KUNIT_CASE(test_slsi_napi_add),
	KUNIT_CASE(test_slsi_napi_del),
	KUNIT_CASE(test_slsi_napi_enable),
	KUNIT_CASE(test_slsi_napi_disable),
	KUNIT_CASE(test_trigger_napi),
	KUNIT_CASE(test_negative_slsi_lbm_napi_poll),
	KUNIT_CASE(test_slsi_lbm_napi_poll),
	KUNIT_CASE(test_negative_slsi_lbm_run_bh),
	KUNIT_CASE(test_negative_slsi_lbm_run_bh_2),
	KUNIT_CASE(test_slsi_lbm_run_bh),
	KUNIT_CASE(test_negative_slsi_lbm_traffic_mon_irq_affinity_cb),
	KUNIT_CASE(test_negative_slsi_lbm_traffic_mon_irq_affinity_cb_2),
	KUNIT_CASE(test_negative_slsi_lbm_traffic_mon_irq_affinity_cb_3),
	KUNIT_CASE(test_slsi_lbm_traffic_mon_irq_affinity_cb),
	KUNIT_CASE(test_negative_slsi_lbm_traffic_mon_rps_affinity_cb),
	KUNIT_CASE(test_negative_slsi_lbm_traffic_mon_rps_affinity_cb_2),
	KUNIT_CASE(test_slsi_lbm_traffic_mon_rps_affinity_cb),
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	KUNIT_CASE(test_cpu_status_change_for_affinity),
	KUNIT_CASE(test_cpu_status_change_for_rps),
	KUNIT_CASE(test_slsi_lbm_cpuhp_online_cb),
	KUNIT_CASE(test_slsi_lbm_cpuhp_offline_cb),
#endif
	KUNIT_CASE(test_slsi_lbm_state_change_for_affinity),
	KUNIT_CASE(test_slsi_lbm_rps_map_set),
	KUNIT_CASE(test_negative_slsi_lbm_freeze),
	KUNIT_CASE(test_slsi_lbm_freeze),
	KUNIT_CASE(test_negative_slsi_lbm_setup),
	KUNIT_CASE(test_negative_slsi_lbm_setup_2),
	KUNIT_CASE(test_negative_slsi_lbm_setup_3),
	KUNIT_CASE(test_negative_slsi_lbm_setup_4),
	KUNIT_CASE(test_negative_slsi_lbm_setup_5),
	KUNIT_CASE(test_slsi_lbm_setup),
	KUNIT_CASE(test_slsi_lbm_get_napi_cpu),
	KUNIT_CASE(test_slsi_lbm_threaded_napi_poll_basic),
	KUNIT_CASE(test_slsi_lbm_napi_poll_basic),
#ifndef CONFIG_SCSC_WLAN_TX_API_V2
	KUNIT_CASE(test_negative_slsi_lbm_disable_tx_napi),
	KUNIT_CASE(test_slsi_lbm_disable_tx_napi),
	KUNIT_CASE(test_negative_slsi_lbm_enable_tx_napi),
	KUNIT_CASE(test_slsi_lbm_enable_tx_napi),
#endif
	{}
};

static struct kunit_suite load_manager_test_suite[] = {
	{
		.name = "load_manager-test",
		.test_cases = load_manager_test_cases,
		.init = load_manager_test_init,
		.exit = load_manager_test_exit,
	}
};

kunit_test_suites(load_manager_test_suite);
