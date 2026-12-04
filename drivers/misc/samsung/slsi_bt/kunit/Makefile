# SPDX-License-Identifier: GPL-2.0
#
# Kbuild for SLSI BT KUnit tests
# Builds all tests into a single bt_exynos_test.ko module

ccflags-y += -I $(srctree)/$(src)/../

# QoS configs
ccflags-$(CONFIG_BT_EXYNOS_KUNIT_TEST) += -DCONFIG_SCSC_QOS

# Build the composite module
obj-$(CONFIG_BT_EXYNOS_KUNIT_TEST) += bt_exynos_test.o

# Always included when KUNIT_TEST is enabled
bt_exynos_test-$(CONFIG_BT_EXYNOS_KUNIT_TEST) += slsi_bt_controller_unittest.o
bt_exynos_test-$(CONFIG_BT_EXYNOS_KUNIT_TEST) += slsi_bt_io_unittest.o
bt_exynos_test-$(CONFIG_BT_EXYNOS_KUNIT_TEST) += hci_trans_unittest.o
bt_exynos_test-$(CONFIG_BT_EXYNOS_KUNIT_TEST) += hci_pkt_unittest.o
bt_exynos_test-$(CONFIG_BT_EXYNOS_KUNIT_TEST) += slsi_bt_log_unittest.o
bt_exynos_test-$(CONFIG_BT_EXYNOS_KUNIT_TEST) += slsi_bt_err_unittest.o
bt_exynos_test-$(CONFIG_BT_EXYNOS_KUNIT_TEST) += slsi_bt_property_unittest.o
bt_exynos_test-$(CONFIG_BT_EXYNOS_KUNIT_TEST) += fake.o
bt_exynos_test-$(CONFIG_BT_EXYNOS_KUNIT_TEST) += mock_scsc_service.o

# HCI layer tests - conditionally included based on CONFIG
bt_exynos_test-$(CONFIG_SLSI_BT_H4) += hci_h4_unittest.o
bt_exynos_test-$(CONFIG_SLSI_BT_BCSP) += hci_bcsp_unittest.o
bt_exynos_test-$(CONFIG_SLSI_BT_USE_HCI_INTERFACE) += hci_slsi_unittest.o
bt_exynos_test-$(CONFIG_SLSI_BT_FASTPATH) += slsi_bt_fastpath_unittest.o
bt_exynos_test-$(CONFIG_SLSI_BT_LR_WPAN) += hci_lr_wpan_unittest.o
bt_exynos_test-$(CONFIG_SCSC_QOS) += slsi_bt_qos_unittest.o

# Mock objects for testing
# bt_exynos_test-$(CONFIG_BT_EXYNOS_KUNIT_TEST) += mock_slsi_bt_controller.o
