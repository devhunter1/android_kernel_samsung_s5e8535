# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2024 The Android Open Source Project
load("@bazel_skylib//lib:selects.bzl", "selects")
load("//build/kernel/kleaf:kernel.bzl",
    "kernel_module",
    "kernel_module_group",
)

_VENDOR_MODULE_LIST = [
    # No need to sort, but should not be duplicated
    "exynos-chipid_v2.ko",
    "s3c2410_wdt_ext.ko",
    "exynos_mct_v3.ko",
    "exynos_tty.ko",
    "irq-gic-vh.ko",
    "exynos-reboot.ko",
    "pinctrl-samsung-ext.ko",
    "samsung_dma_heap.ko",
    "samsung_iommu.ko",
    "samsung-iommu-group.ko",
    "exyswd-rng.ko",
    "pwm-exynos.ko",
    "exynos_boottime.ko",
    # ACPM
    "exynos-acpm.ko",
    "exynos-flexpmu-dbg.ko",
    "plugin_dbg.ko",
    "acpm-mfd-bus.ko",
    # ACPM END
    #DVFS
    "exynos-esca-dm.ko",
    "ect_parser.ko",
    "exynos-pm-qos.ko",
    "exynos-wow.ko",
    "exynos_devfreq.ko",
    #DVFS END
    #BUS
    "samsung-pdma.ko",
    "exynosbts.ko",
    "exynos-bcm.ko",
    #BUS END
    #DTM
    "exynos_thermal_v2.ko",
    "exynos-mcinfo.ko",
    "exynos_amb_control.ko",
    #DTM END
    "samsung-secure-iova.ko",
    "exynos-usi_v2.ko",
    "i2c-exynos5-ext.ko",
    "spi-s3c64xx-ext.ko",
    #DPU
    "exynos_drmdpu.ko",
    #"exynos_drmdpu_panel.ko",
    "phy-exynos-mipi-dsim.ko",
    "phy-exynos-mipi.ko",
    #IFPMIC
#    "s2mf301_mfd.ko",
#    "notifier_ifconn.ko",
#    "pmeter_s2mf301.ko",
#    "top_s2mf301.ko",
#    "s2mf301_muic.ko",
#    "fuelgauge_s2mf301.ko",
#    "leds-s2mf301.ko",
#    "ifpmic_class.ko",
#    "charger_s2mf301.ko",
#    "manager_ifconn.ko",
#    "s2mf301_usbpd.ko",
    "s2m_chg_manager.ko",
    #IFPMIC END
    # S2I
    "exynos-pm.ko",
    "exynos-s2i.ko",
    # S2I END
    #RPMB
    "scsi_srpmb.ko",
    #M2M
    "scaler.ko",
    "smfc.ko",
    "exynos-cpu-phyid.ko",
    "exynos-pmu-if.ko",
    "exynos-cpuhp.ko",
    "exynos-cpupm.ko",
    "cmupmucal.ko",
    "clk_exynos.ko",
    "exynos-pd_el3.ko",
    "exynos-pd.ko",
    "exynos-pd-dbg.ko",
    "ufs-exynos-core.ko",
    "mali_kbase.ko",
    "exynos_mfc.ko",
    #EL2
    "exynos-el2.ko",
    #SDM
    "exynos-sdm.ko",
    #S2MPU
    "exynos-s2mpu.ko",
    #SECURITY
    "secmem.ko",
    "exynos-seclog.ko",
    "exynos-seh.ko",
    "exynos-tzasc.ko",
    "exynos-cm.ko",
    #SECURITY END
    #USB
    "phy-exynos-usbdrd-super.ko",
    "dwc3-exynos-usb.ko",
    "sec_usb_callback.ko",
    "exynos-usb-audio-offloading.ko",
    "usb_f_dm.ko",
    "usb_f_rndis_mp.ko",
#    "usb_notify_layer.ko",
#    "usb_notifier.ko",
    #USB END
    # SoC PMIC
    "s2p_mfd.ko",
    "main_pmic_mfd.ko",
    "pmic_class.ko",
    "s2p_regulator.ko",
    "main_pmic_regulator.ko",
    "s2p_rtc.ko",
    "main_pmic_rtc.ko",
    "s2p_key.ko",
    "main_pmic_key.ko",
    "s2p_pinctrl.ko",
    "main_pmic_pinctrl.ko",
    "s2p_adc.ko",
    "main_pmic_adc.ko",
    "s2mpb03_regulator.ko",
    "s2dos05_regulator.ko",
    # SoC PMIC END
    #DEBUG
    "dss.ko",
    "exynos-getcpustate.ko",
    "dss-debug-kinfo.ko",
    "memlogger.ko",
    "exynos-ecc-handler.ko",
    "ssld.ko",
    "exynos-coresight.ko",
    "hardlockup-watchdog.ko",
    "exynos-adv-tracer.ko",
    "exynos-adv-tracer-s2d.ko",
    "ehld.ko",
    "exynos-itmon.ko",
    "exynos-itmon-s.ko",
    #DEBUG END
    # CPIF
    "mcu_ipc.ko",
    "shm_ipc.ko",
    "cpif.ko",
    "hook.ko",
    "cpif_memlogger.ko",
    # CPIF END
    #GNSS IF
    "gnss_mbox.ko",
    "gnssif.ko",
    #GNSS IF END
    #MMC
    "dw_mmc-samsung.ko",
    "dw_mmc-exynos-samsung.ko",
    "dw_mmc-pltfm-samsung.ko",
    #MMC END
    #CONTEXTHUB
    "contexthub.ko",
    #CONTEXTHUB END
    #CPU
    "freq-qos-tracer.ko",
    "exynos-cpufreq.ko",
    "exynos-dsufreq.ko",
    "exynos-ufcc.ko",
    #Scheduler
    "ems.ko",
    #Scheduler END
    "xperf.ko",
    # AUDIO
    #"snd-soc-s5m3500x.ko",
    "snd-soc-samsung-abox.ko",
    "snd-soc-samsung-abox-gic.ko",
    "sec_audio_exynos.ko",
    "snd_debug_proc.ko",
    # AUDIO END
    # NFC
    # "sec_nfc.ko",
    # NFC END
    "exynos-afm.ko",
    # ADC
    "exynos_adc_ext.ko"
]

_VENDOR_DEV_MODULE_LIST = [
    # modules only for debug/developments.
    "exynos-debug-test.ko",
]

_VENDOR_DEV_DLKM_MODULE_LIST = [
    # modules only for debug/developments.
    # Do NOT add kunit test modules here. Please use _VENDOR_KUNIT_TEST_LIST.
    "secgpio_dvs.ko",
]

_VENDOR_DDK_MODULE_LIST = [
]

_VENDOR_DLKM_DDK_MODULE_LIST = [
]

_VENDOR_DLKM_MODULE_LIST = [
     # For vendor_dlkm in order
    #WLBT
    "scsc_platform_mif.ko",
    "scsc_mx.ko",
    "scsc_mmap.ko",
    "mx_client_test.ko",
    "scsc_log_collection.ko",
    "scsc_logring.ko",
    "scsc_wlan.ko",
    "scsc_wifilogger.ko",
    "scsc_bt.ko",
    #WLBT END

    #CAMERA
    "pablo-core.ko",
    "pablo-hws.ko",
    "pablo-icpu.ko",
    "pablo-init.ko",
    "pablo-libs.ko",
    "pablo-smc.ko",
#    "pablo-actuator-ak737x.ko",
    "pablo-flash-sm5714.ko",
    "pablo-cis-jn1.ko",
    "pablo-cis-sc501.ko",
    "pablo-cis-gc05a3.ko",
    "pablo-cis-gc13a0.ko",
    "pablo-cis-gc02m1.ko",
    "pablo-actuator-gt9778.ko",
    "pablo-cis-gc50f0.ko",
    "pablo-vra.ko",
    "pablo-gdc.ko",
    #CAMERA END

    #AUDIO
    #"snd-soc-tfa_sysfs.ko",
    "snd-soc-samsung-slif.ko",
    #"snd-soc-samsung-abox-sync.ko",
    #"exynos_sound.ko",
    #"snd-soc-tfa986x.ko",
    #AUDIO END

    "sec_mm.ko",
    "vendor-zram.ko",
]

_VENDOR_DLKM_BOOT_COMPLETE_MODULE_LIST = [
    # For vendor_dlkm in order
]

_SYSTEM_DLKM_BLOCKLIST = [
    "kernel/drivers/block/zram.ko",
    "kernel/drivers/ptp/ptp_kvm.ko",
    "drivers/virt/geniezone/gzvm.ko",
]

_VENDOR_DLKM_BLOCKLIST = [
    # For vendor_dlkm blocklist
]

_VENDOR_KUNIT_TEST_LIST = [
    "spi_exynos_test.ko",
    "hsi2c_exynos_test.ko",
    "uart_exynos_test.ko",
    "watchdog_exynos_test.ko",
    "gpio_exynos_test.ko",
    "sysmmu_exynos_test.ko",
    "chub_exynos_test.ko",
    "itmon_exynos_test.ko",
    "dss_exynos_test.ko",
    "memlogger_exynos_test.ko",
    "ifpmic_exynos_test.ko",
    "ifpmic_usbpd_exynos_test.ko",
    "ifpmic_muic_exynos_test.ko",
    "ufs_exynos_test.ko",
    "usb_exynos_test.ko",
    "bt_exynos_test.ko",
    "cpif_exynos_test.ko",
    "gnssif_exynos_test.ko",
    "dvfs_exynos_test.ko",
    "dtm_exynos_test.ko",
    "cpu_exynos_test.ko",
    "fmp_exynos_test.ko",
    "ems_exynos_test.ko",
    #"dpu_exynos_test.ko",
    "gpu_exynos_test.ko",
    "bus_exynos_test.ko",
    "audio_exynos_test.ko",
    "mscl_exynos_test.ko",
    "smfc_exynos_test.ko",
    "mfc_exynos_test.ko",
    "power_exynos_test.ko",
    "wifi_exynos_test.ko",
    "mainpmicmfd_exynos_test.ko",
    #"nfc_exynos_test.ko",
]

def get_soc_vendor_dlkm_blocklist():
    modules_list = []
    modules_list += _VENDOR_DLKM_BLOCKLIST
    return modules_list

def get_soc_system_dlkm_blocklist():
    modules_list = []
    modules_list += _SYSTEM_DLKM_BLOCKLIST
    return modules_list

def get_soc_vendor_kunit_test_list(variant = None):
    modules_list = []
    if variant != "user":
        modules_list += _VENDOR_KUNIT_TEST_LIST
    return modules_list

def get_soc_vendor_boot_modules_list(variant = None):
    modules_list = []
    modules_list += _VENDOR_MODULE_LIST
    if variant != "user":
        modules_list += _VENDOR_DEV_MODULE_LIST
    return modules_list

def get_soc_vendor_dlkm_modules_list(variant = None):
    modules_list = []
    modules_list += _VENDOR_DLKM_MODULE_LIST
    modules_list += _VENDOR_DLKM_BOOT_COMPLETE_MODULE_LIST
    if variant != "user":
        modules_list += _VENDOR_DEV_DLKM_MODULE_LIST
    modules_list += get_soc_vendor_dlkm_blocklist()
    return modules_list

def get_soc_vendor_modules_list(variant = None):
    modules_list = []
    modules_list += get_soc_vendor_boot_modules_list(variant)
    modules_list += get_soc_vendor_dlkm_modules_list(variant)
    modules_list += get_soc_vendor_kunit_test_list(variant)
    return modules_list

def define_s5e8365_soc_ddk_module(variant):
    kernel_module_group(
        name = "s5e8365_soc_ddk_module.{}".format(variant),
        srcs = [
	    "//exynos/soc-series/common/drivers/clocksources:mct.v3",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/chip-id:chipid.v2",
	    "//exynos/soc-series/common/drivers/watchdog:s3c2410-wdt-ext",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:dss",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:dss-debug-kinfo",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-getcpustate",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:memlogger",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-ecc-handler",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:ssld",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-coresight",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:hardlockup-watchdog",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-debug-test",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-adv-tracer",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-adv-tracer-s2d",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:ehld",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-itmon",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-itmon-s",
            "//exynos/soc-series/common/drivers/tty/serial:exynos_serial",
	    "//exynos/soc-series/common/drivers/irqchip/exynos:gic-vh",
	    "//exynos/soc-series/common/drivers/power/reset/exynos:exynos-reboot",
	    "//exynos/soc-series/common/drivers/pinctrl/samsung:pinctrl-samsung-ext",
	    "//exynos/soc-series/common/drivers/dma-buf/heaps/samsung:dma-buf.heaps",
	    "//exynos/soc-series/common/drivers/iommu/samsung:iommu.v8",
	    "//exynos/soc-series/common/drivers/iommu/samsung:iommu.group.v8",
	    "//exynos/soc-series/common/drivers/iommu/samsung:iommu.secure-iova",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/usi:usi.v2",
	    "//exynos/soc-series/common/drivers/i2c/busses:i2c-exynos5.ext",
	    "//exynos/soc-series/common/drivers/spi:spi_s3c64xx.ext",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exyswd-rng",
	    "//exynos/soc-series/common/drivers/pwm:pwm",
	    "//exynos/soc-series/common/drivers/iio/adc:exynos_adc_ext",
           # ACPM
           "//exynos/soc-series/common/drivers/soc/samsung/exynos/acpm:exynos-acpm",
           "//exynos/soc-series/common/drivers/soc/samsung/exynos/acpm:exynos-flexpmu-dbg",
           "//exynos/soc-series/common/drivers/soc/samsung/exynos/acpm:plugin_dbg",
           "//exynos/soc-series/common/drivers/soc/samsung/boottime:exynos_boottime",
           "//exynos/soc-series/common/drivers/soc/samsung/exynos/acpm:acpm_mfd_bus",
           # ACPM END
           #DVFS
           "//exynos/soc-series/common/drivers/soc/samsung/exynos/dm:exynos-esca-dm",
           "//exynos/soc-series/common/drivers/soc/samsung/exynos/ect_parser:ect_parser",
           "//exynos/soc-series/common/drivers/soc/samsung/exynos/pm_qos:exynos-pm-qos",
           "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-wow:exynos-wow",
           "//exynos/soc-series/common/drivers/devfreq:exynos-acpm-devfreq",
            #DVFS END
            #BUS
	    "//exynos/soc-series/common/drivers/dma/samsung:samsung-pdma",
            "//exynos/soc-series/common/drivers/bts:exynos-bts",
	    "//exynos/soc-series/common/drivers/soc/samsung/bcmdbg:exynos-bcm",
            #BUS END
	    "//exynos/soc-series/common/drivers/scsi:scsi_srpmb",
            #DPU
            "//exynos/soc-series/common/drivers/dpu:dpu",
            #"//exynos/soc-series/common/drivers/dpu/panel:dpu_panel",
            "//exynos/soc-series/common/drivers/phy/samsung/mipi:phy-exynos-mipi-dsim",
            "//exynos/soc-series/common/drivers/phy/samsung/mipi:phy-exynos-mipi",
            #M2M
            "//exynos/soc-series/common/drivers/scaler:scaler",
            "//exynos/soc-series/common/drivers/smfc:smfc",
            "//exynos/soc-series/common/drivers/soc/samsung/cpu-phyid:exynos-cpu-phyid",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/pmu-if:exynos-pmu-if",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exynos-pd_el3",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/cal-if:cmupmucal",
            "//exynos/soc-series/common/drivers/clk/samsung:clk_exynos",
			"//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-pd:exynos-pd-dbg",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-pd:exynos-pd",
            "//exynos/soc-series/common/drivers/soc/samsung/cpuhp:exynos-cpuhp",
            "//exynos/soc-series/common/drivers/soc/samsung/cpupm:exynos-cpupm",
            "//exynos/soc-series/common/drivers/cpufreq:exynos-cpufreq",
            "//exynos/soc-series/common/drivers/cpufreq:freq-qos-tracer",
            "//exynos/soc-series/common/drivers/cpufreq:exynos-dsufreq",
            "//exynos/soc-series/common/drivers/soc/samsung/ufcc:exynos-ufcc",
	    #Scheduler
	    "//exynos/soc-series/common/kernel/sched/ems:ems",
	    "//exynos/soc-series/common/drivers/soc/samsung/xperf:xperf",
	    #Scheduler End
            #S2I
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-pm:exynos-pm",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-pm:exynos-s2i",
            #S2I END
	    #UFS
	    "//exynos/soc-series/common/drivers/ufs/host:ufs-exynos",
            "//exynos/soc-series/common/drivers/mfc:mfc",
	    #EL2
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-el2:exynos-el2",
            #SDM
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exynos-sdm",
	    #S2MPU
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-el2:exynos-s2mpu",
	    #SECURITY
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:secmem",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exynos-seclog",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exynos-seh",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exynos-tzasc",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exynos-cm",
	    #SECURITY END
            #USB
            "//exynos/soc-series/common/drivers/phy/samsung/usb:phy-exynos-usbdrd-super",
            "//exynos/soc-series/common/drivers/usb/dwc3:dwc3-exynos-usb",
            "//exynos/soc-series/common/sound/usb:exynos-usb-audio-offloading",
            "//exynos/soc-series/common/drivers/usb/dwc3:sec_usb_callback",
            "//exynos/soc-series/common/drivers/usb/gadget/function:usb_f_dm",
            "//exynos/soc-series/common/drivers/usb/gadget/function:usb_f_rndis_mp",
#            "//exynos/soc-series/common/drivers/usb/notify_lsi:usb_notify_layer",
#            "//exynos/soc-series/common/drivers/usb/notify_lsi:usb_notifier",
            #USB END
            #DTM
            "//exynos/soc-series/common/drivers/thermal:exynos_thermal_v2_acpm",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/mcinfo:exynos-mcinfo",
            #DTM END
            # SoC PMIC
            "//exynos/soc-series/common/drivers/mfd:s2p_mfd",
            "//exynos/soc-series/common/drivers/mfd:main_pmic_mfd.acpm",
            "//exynos/soc-series/common/drivers/regulator:pmic_class",
            "//exynos/soc-series/common/drivers/regulator:s2p_regulator",
            "//exynos/soc-series/common/drivers/regulator:main_pmic_regulator",
	    "//exynos/soc-series/common/drivers/rtc:s2p_rtc",
            "//exynos/soc-series/common/drivers/rtc:main_pmic_rtc",
            "//exynos/soc-series/common/drivers/input/keyboard:s2p_key",
            "//exynos/soc-series/common/drivers/input/keyboard:main_pmic_key",
            "//exynos/soc-series/common/drivers/pinctrl:s2p_pinctrl",
            "//exynos/soc-series/common/drivers/pinctrl:main_pmic_pinctrl",
	    "//exynos/soc-series/common/drivers/iio/adc:s2p_adc",
            "//exynos/soc-series/common/drivers/iio/adc:main_pmic_adc.acpm",
            "//exynos/soc-series/common/drivers/regulator:s2mpb03_regulator",
            "//exynos/soc-series/common/drivers/regulator:s2dos05_regulator",
            # SoC PMIC END
	    #IFPMIC
#	    "//exynos/soc-series/common/drivers/mfd/samsung:s2mf301_mfd",
#            "//exynos/soc-series/common/drivers/misc/samsung/ifconn:notifier_ifconn",
#            "//exynos/soc-series/common/drivers/power/supply/samsung:pmeter_s2mf301",
#            "//exynos/soc-series/common/drivers/power/supply/samsung:top_s2mf301",
#            "//exynos/soc-series/common/drivers/misc/samsung/muic:s2mf301_muic",
#            "//exynos/soc-series/common/drivers/power/supply/samsung:fuelgauge_s2mf301",
#            "//exynos/soc-series/common/drivers/leds/samsung:leds-s2mf301",
#            "//exynos/soc-series/common/drivers/power/supply/samsung:ifpmic_class",
#            "//exynos/soc-series/common/drivers/power/supply/samsung:charger_s2mf301",
#            "//exynos/soc-series/common/drivers/misc/samsung/ifconn:manager_ifconn",
#            "//exynos/soc-series/common/drivers/usb/typec/samsung:s2mf301_usbpd",
#            "//exynos/soc-series/common/drivers/power/supply/samsung:s2m_chg_manager",
	    #IFPMIC END
	    "//exynos/soc-series/common/drivers/thermal:exynos_amb_control",
		# WLBT
            "//exynos/soc-series/common/drivers/misc/samsung/slsi_core:mx_client_test_hm",
            "//exynos/soc-series/common/drivers/misc/samsung/slsi_core:scsc_mmap_hm",
            "//exynos/soc-series/common/drivers/misc/samsung/slsi_core:scsc_mx_hm",
            "//exynos/soc-series/common/drivers/misc/samsung/slsi_core:scsc_platform_mif_hm",
            "//exynos/soc-series/common/drivers/misc/samsung/slsi_core:scsc_logring_hm",
            "//exynos/soc-series/common/drivers/misc/samsung/slsi_core:scsc_log_collection_hm",
            "//exynos/soc-series/common/drivers/net/wireless:scsc_wlan_hm",
            "//exynos/soc-series/common/drivers/net/wireless:scsc_wifilogger_hm",
            "//exynos/soc-series/common/drivers/misc/samsung/hm_scsc_bt:scsc_bt_hm",
	    # WLBT END

	    # CPIF
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/cpif:mcu_ipc",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/cpif:shm_ipc",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/cpif:hook",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/cpif:cpif",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/cpif:cpif_memlogger",
	    # CPIF END
            #GNSS IF
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/gnssif:gnssif-mods",
	    #GNSS IF END

            #MMC
            "//exynos/soc-series/common/drivers/mmc/host:dw_mmc-samsung",
            "//exynos/soc-series/common/drivers/mmc/host:dw_mmc-pltfm-samsung",
            "//exynos/soc-series/common/drivers/mmc/host:dw_mmc-exynos-samsung",
            #GPU
	    "//exynos/soc-series/common/drivers/gpu/arm:mali.gpu",
            "//exynos/soc-series/common/drivers/soc/samsung/afm:exynos-afm",

            #AUDIO
            #"//exynos/soc-series/common/sound/soc/samsung/exynos:dp_dma",
            #"//exynos/soc-series/common/sound/soc/codecs/tfa986x:tfa986x",
            #"//exynos/soc-series/common/sound/soc/codecs/tfa986x:tfa_sysfs",
            #"//exynos/soc-series/common/sound/soc/samsung/exynos/codecs/s5m3500x:s5m3500x",
            "//exynos/soc-series/common/sound/soc/samsung/exynos/abox:abox",
            "//exynos/soc-series/common/sound/soc/samsung/exynos/abox:abox_gic",
            #"//exynos/soc-series/common/sound/soc/samsung/exynos/abox:abox_sync",
	    "//exynos/soc-series/common/sound/soc/samsung/exynos/slif:slif",
            "//exynos/soc-series/common/sound/soc/samsung/exynos/abox/test:audio_exynos_test",
            #"//exynos/soc-series/common/sound/soc/samsung/exynos:exynos_sound",
            "//exynos/soc-series/common/sound/soc/samsung/exynos:sec_audio_exynos",
            "//exynos/soc-series/common/sound/soc/samsung/exynos:snd_debug_proc",
            #AUDIO END

            #CONTEXTHUB
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/contexthub:contexthub",
            #CONTEXTHUB END
            #NFC
            # "//exynos/soc-series/common/drivers/nfc/samsung:sec_nfc",
            #NFC END
            #CAMERA
            "//exynos/external-modules/camera:camera.pablo-core",
            "//exynos/external-modules/camera:camera.pablo-hws",
            "//exynos/external-modules/camera:camera.pablo-icpu",
            "//exynos/external-modules/camera:camera.pablo-init",
            "//exynos/external-modules/camera:camera.pablo-libs",
            "//exynos/external-modules/camera:camera.pablo-smc",
#            "//exynos/external-modules/camera:camera.pablo-actuator-ak737x",
            "//exynos/external-modules/camera:camera.pablo-flash-sm5714",
            "//exynos/external-modules/camera:camera.pablo-cis-jn1",
            "//exynos/external-modules/camera:camera.pablo-cis-sc501",
            "//exynos/external-modules/camera:camera.pablo-cis-gc05a3",
            "//exynos/external-modules/camera:camera.pablo-cis-gc13a0",
            "//exynos/external-modules/camera:camera.pablo-cis-gc02m1",
            "//exynos/external-modules/camera:camera.pablo-actuator-gt9778",
            "//exynos/external-modules/camera:camera.pablo-cis-gc50f0",
            "//exynos/external-modules/camera:camera.pablo-vra",
            "//exynos/external-modules/camera:camera.pablo-gdc",
            #CAMERA END

        "//exynos/soc-series/common/mm/sec_mm:sec_mm",
        "//exynos/soc-series/common/drivers/block/zram:vendor-zram",
        ] + selects.with_or({
            ("//exynos/soc-series/common:userdebug_build","//exynos/soc-series/common:eng_build"):[
		"//exynos/soc-series/common/drivers/spi:spi_s3c64xx.ext-test",
		"//exynos/soc-series/common/drivers/i2c/busses:i2c-exynos5.ext-test",
		"//exynos/soc-series/common/drivers/tty/serial:exynos_serial.test",
		"//exynos/soc-series/common/drivers/watchdog:s3c2410-wdt-ext.test",
		"//exynos/soc-series/common/drivers/pinctrl/samsung:gpio.test",
		"//exynos/soc-series/common/drivers/iommu/samsung:sysmmu-exynos.v8.test",
                "//exynos/soc-series/common/drivers/soc/samsung/exynos/contexthub:chub_exynos.test",
		"//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-itmon.test",
		"//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:dss.test",
		"//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:memlogger.test",
#		"//exynos/soc-series/common/drivers/mfd/samsung:if_pmic_exynos.test",
#		"//exynos/soc-series/common/drivers/usb/typec/samsung:ifpmic_usbpd_exynos.test",
#		"//exynos/soc-series/common/drivers/misc/samsung/muic:ifpmic_muic_exynos.test",
		"//exynos/soc-series/common/drivers/devfreq:exynos-devfreq.test",
		"//exynos/soc-series/common/drivers/thermal:dtm_exynos.test",
		"//exynos/soc-series/common/drivers/cpufreq:cpu_exynos.test",
		"//exynos/soc-series/common/kernel/sched/ems:ems_exynos.test",
		#"//exynos/soc-series/common/drivers/dpu/tests:dpu.test",
		"//exynos/soc-series/common/drivers/gpu/arm/exynos/test:gpu.test",
                # For modules for development(eng/userdebug) only
		"//exynos/soc-series/common/drivers/ufs/host:ufs-exynos.test",
		"//exynos/soc-series/common/drivers/usb/dwc3:dwc3-exynos-usb.test",
		"//exynos/soc-series/common/drivers/net/wireless:scsc_wlan.test_hm",
		"//exynos/soc-series/common/drivers/misc/samsung/hm_scsc_bt:hm_scsc_bt.test",
		"//exynos/soc-series/common/drivers/soc/samsung/exynos/cpif:cpif_exynos.test",
		"//exynos/soc-series/common/drivers/soc/samsung/exynos/gnssif:gnssif_exynos.test",
		"//exynos/soc-series/common/drivers/ufs/host:fmp_exynos.test",
   		"//exynos/soc-series/common/drivers/soc/samsung/test:bus.test",
                "//exynos/soc-series/common/drivers/scaler:scaler.test",
                "//exynos/soc-series/common/drivers/smfc:smfc.test",
		"//exynos/soc-series/common/drivers/mfc:mfc.test",
		"//exynos/soc-series/common/drivers/soc/samsung/exynos/cal-if:power_exynos.test",
		"//exynos/soc-series/common/drivers/mfd:main_pmic_mfd_exynos.test",
		"//exynos/soc-series/common/drivers/pinctrl/samsung:secgpio_dvs",
            ],
            "//conditions:default": [],
        }),
        visibility = [
            "//exynos/device:__subpackages__",
            "//exynos/soc-series:__subpackages__",
            "//exynos/external-modules:__subpackages__",
        ],
    )

def register_s5e8365_soc_ddk_module():
    define_s5e8365_soc_ddk_module("eng")
    define_s5e8365_soc_ddk_module("userdebug")
    define_s5e8365_soc_ddk_module("user")
