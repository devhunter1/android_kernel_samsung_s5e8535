# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2024 The Android Open Source Project
load("@bazel_skylib//lib:selects.bzl", "selects")
load("//build/kernel/kleaf:kernel.bzl",
    "kernel_module",
    "kernel_module_group",
)

_VENDOR_MODULE_LIST = [
    # No need to sort, but should not be duplicated
    "exynos_mct_v3.ko",
    "exynos_tty.ko",
    "exynos-chipid_v2.ko",
    "pinctrl-samsung-ext.ko",
    "samsung_dma_heap.ko",
    "samsung_iommu_v9.ko",
    "samsung-iommu-group-v9.ko",
    "samsung-secure-iova.ko",
    "xperf.ko",
    "exynos-cpupm.ko",
    "exynos-cpuhp.ko",
    "cmupmucal.ko",
    "clk_exynos.ko",
	"exynos-pm.ko",
	"exynos-s2i.ko",
    "exynos-pmu-if.ko",
    "exynos-pd.ko",
    "exynos-pd_el3.ko",
    "exynos-esca.ko",
    "esca-mfd-bus.ko",
    "exynos-flexpmu-dbg.ko",
    "exynos-cpu-phyid.ko",
    #POWER
    #DVFS
    "exynos-esca-dm.ko",
    "ect_parser.ko",
    "exynos_devfreq.ko",
    "exynos-pm-qos.ko",
    "exynos-wow.ko",
    "lealt-mon.ko",
    "lealt-gov.ko",
    #BUS
    "samsung-pdma.ko",
    "exynos-mifgov.ko",
    "exynosbts.ko",
    #"exynosbdu.ko",
    #DTM
    "exynos_thermal_v2.ko",
    #POWER END
    "s3c2410_wdt_ext.ko",
    "pwm-exynos.ko",
    "i2c-exynos5-ext.ko",
    "ufs-exynos-core.ko",
    "mcDrvModule.ko",
    "exynos-reboot.ko",
    "irq-gic-v3-vh.ko",
    "ems.ko",
    "exynos-afm.ko",
    #DPU
    "exynos_drmdpu.ko",
    "exynos_drmdpu_panel.ko",
    "phy-exynos-mipi-dsim.ko",
    "phy-exynos-mipi.ko",
    #M2M
    "smfc.ko",
    # SoC PMIC
    "s2p_mfd.ko",
    "main_pmic_mfd.ko",
    "sub_pmic_mfd.ko",
    "s2p_regulator.ko",
    "pmic_class.ko",
    "main_pmic_regulator.ko",
    "sub_pmic_regulator.ko",
    "s2mpb03_regulator.ko",
    "s2dos05_regulator.ko",
    "s2p_rtc.ko",
    "main_pmic_rtc.ko",
    "s2p_key.ko",
    "main_pmic_key.ko",
    "s2p_pinctrl.ko",
    "main_pmic_pinctrl.ko",
    "sub_pmic_pinctrl.ko",
    "main_pmic_adc.ko",
    "s2p_adc.ko",
    # SoC PMIC END
    "scsi_srpmb.ko",
    #EL2
    "exynos-s2mpu.ko",
    #CM
    #CM END
    #IFPMIC
    "s2mf301_mfd.ko",
    "notifier_ifconn.ko",
    "pmeter_s2mf301.ko",
    "top_s2mf301.ko",
    "s2mf301_muic.ko",
    "fuelgauge_s2mf301.ko",
    "ifpmic_class.ko",
    "charger_s2mf301.ko",
    "manager_ifconn.ko",
    "s2mf301_usbpd.ko",
    "s2m_chg_manager.ko",
    #IFPMIC END
    #USB
    "exynos-usb-audio-offloading.ko",
    "dwc3-exynos-usb.ko",
    "phy-exynos-usbdrd-super.ko",
    "eusb_repeater.ko",
    "usb_notify_layer.ko",
    "usb_notifier.ko",
    #USB END
    "exynos_mfc.ko",
    "dss.ko",
    "exynos-getcpustate.ko",
    "dss-debug-kinfo.ko",
    "memlogger.ko",
    "exynos-ecc-handler.ko",
    "ssld.ko",
    "hardlockup-watchdog.ko",
    #CP/GNSS IF
    "mcu_ipc.ko",
    "shm_ipc.ko",
    "cpif_memlogger.ko",
    "exynos-hsi-iommu.ko",
    "gnss_mbox.ko",
    #CP/GNSS IF END
    #CPUFreq
    "freq-qos-tracer.ko",
    "exynos-cpufreq.ko",
    "exynos-dsufreq.ko",
    "exynos-ufcc.ko",
    #CPUFreq END
    #MMC
    "dw_mmc-samsung.ko",
    "dw_mmc-exynos-samsung.ko",
    "dw_mmc-pltfm-samsung.ko",
    #SPI
    "spi-s3c64xx-ext.ko",
    #USI
    "exynos-usi_v2.ko",
    "exynos-adv-tracer.ko",
    "exynos-adv-tracer-s2d.ko",
    "ehld.ko",
    # AUDIO
    #"snd-soc-dp_dma.ko",
    "snd-soc-s5m3500x.ko",
    "snd-soc-samsung-abox.ko",
    "snd-soc-samsung-abox-gic.ko",
    "snd-soc-samsung-vts.ko",
    "snd-soc-samsung-vts-mailbox.ko",
    #AUDIO END
    # NPU
    "npu.ko",
    #NPU END
    # CUSTOS
    # CUSTOS END
    "exynos-itmon.ko",
    "exynos-itmon-s.ko",
    # CHUB
    "contexthub.ko",
    # CHUB END
    # NFC
    # NFC END
    # PROFILER START
    "exynos-main-profiler.ko",
    "sgpu-profiler.ko",
    "sgpu-profiler-governor.ko",
    # PROFILER END 
    "exynos-ecu.ko",

]

_VENDOR_DEV_MODULE_LIST = [
    # modules only for debug/developments.
]

_VENDOR_DEV_DLKM_MODULE_LIST = [
    # modules only for debug/developments.
    # Do NOT add kunit test modules here. Please use _VENDOR_KUNIT_TEST_LIST.
    "exynos-debug-test.ko",
    "exynos-kcfi.ko",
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
    "scsc_bt.ko",
    "scsc_wlan.ko",
    "scsc_wifilogger.ko",
    #WLBT END
    # CAMERA
    "pablo-core.ko",
    "pablo-hws.ko",
    "pablo-icpu.ko",
    "pablo-init.ko",
    "pablo-libs.ko",
    "pablo-smc.ko",
    "pablo-votf.ko",
    "pablo-gdc.ko",
    "pablo-punit.ko",
    # CAMERA END
    "exyswd-rng.ko",
    "usb_f_dm.ko",
    "usb_f_rndis_mp.ko",
    "exynos-seh.ko",
    "exynos-seclog.ko",
    "exynos-smc_logging.ko",
    "exynos_boottime.ko",
    "snd-soc-tfa_sysfs.ko",
    "exynos-sdm.ko",
    "exynos-tzasc.ko",
    "plugin_dbg.ko",
    "leds-s2mf301.ko",
    "exynos-msc-dsu.ko",
    "snd-soc-samsung-slif.ko",
    "snd-soc-samsung-abox-sync.ko",
    "exynos_sound.ko",
    "exynos-cpu-profiler.ko",
    "exynos-mif-profiler.ko",
    "exynos-gpu-profiler.ko",
    "exynos-dsu-profiler.ko",
    "exynos-system-profiler.ko",
    "hts.ko",
    "t-base-tui.ko",
    "exynos-mcinfo.ko",
    "exynos-coresight.ko",
    "exynos-mpam.ko",
    "exynos_mpam_policy.ko",
    "exynos-profiler-fn.ko",
    "snd-soc-tfa986x.ko",
    "secmem.ko",
    "scaler.ko",
    "gnssif.ko",
    "exynos-el2.ko",
    "custos.ko",
    "psp.ko",
    "sec_nfc.ko",
    "exynos-bcm.ko",
    "cpif_page.ko",
    "direct_dm.ko",
    "cpif.ko",
    "cpif_cma_mem.ko",
    "hook.ko",
    "exynos-pd-dbg.ko",
    "exynos_amb_control.ko",

]

_VENDOR_DLKM_BOOT_COMPLETE_MODULE_LIST = [
    # For vendor_dlkm in order
]

_SYSTEM_DLKM_BLOCKLIST = [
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
    "itmon_exynos_test.ko",
    "dss_exynos_test.ko",
    "memlogger_exynos_test.ko",
    "sysmmu_exynos_test.ko",
    "chub_exynos_test.ko",
    "power_exynos_test.ko",
    "dvfs_exynos_test.ko",
    "dtm_exynos_test.ko",
    "cpu_exynos_test.ko",
    "fmp_exynos_test.ko",
    "ems_exynos_test.ko",
    "vts_exynos_test.ko",
    #"wifi_exynos_test.ko",
    "bus_exynos_test.ko",
    "audio_exynos_test.ko",
    "dpu_exynos_test.ko",
    "bt_exynos_test.ko",
    "mscl_exynos_test.ko",
    "smfc_exynos_test.ko",
    "mfc_exynos_test.ko",
    "usb_exynos_test.ko",
    "ufs_exynos_test.ko",
    "cpif_exynos_test.ko",
    "gnssif_exynos_test.ko",
    "subpmicmfd_exynos_test.ko",
    "custos_exynos_test.ko",
    "nfc_exynos_test.ko",
    "ifpmic_exynos_test.ko",
    "hts_exynos_test.ko",
    "ifpmic_usbpd_exynos_test.ko",
    "ifpmic_muic_exynos_test.ko",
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

def define_s5e8865_soc_ddk_module(variant):
    kernel_module_group(
        name = "s5e8865_soc_ddk_module.{}".format(variant),
        srcs = [
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:dss",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:dss-debug-kinfo",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-getcpustate",
            "//exynos/soc-series/common/drivers/clk/samsung:clk_exynos",
            "//exynos/soc-series/common/drivers/clocksources:mct.v3",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:memlogger",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-ecc-handler",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:ssld",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-coresight",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:hardlockup-watchdog",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-debug-test",
            "//exynos/soc-series/common/drivers/tty/serial:exynos_serial",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-adv-tracer",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-adv-tracer-s2d",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:ehld",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-itmon",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-itmon-s",
            "//exynos/soc-series/common/drivers/dma-buf/heaps/samsung:dma-buf.heaps",
            "//exynos/soc-series/common/drivers/iommu/samsung:iommu.v9",
            "//exynos/soc-series/common/drivers/iommu/samsung:iommu.group.v9",
            "//exynos/soc-series/common/drivers/iommu/samsung:iommu.secure-iova",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exynos-seclog",
        "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exynos-tzasc",
        "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exynos-seh",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/chip-id:chipid.v2",
            "//exynos/soc-series/common/drivers/pinctrl/samsung:pinctrl-samsung-ext",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/cal-if:cmupmucal",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/pmu-if:exynos-pmu-if",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-pd:exynos-pd",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-pd:exynos-pd-dbg",
			"//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-pm:exynos-pm",
			"//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-pm:exynos-s2i",
            "//exynos/soc-series/common/drivers/soc/samsung/cpu-phyid:exynos-cpu-phyid",
	    "//exynos/soc-series/common/drivers/cpufreq:exynos-cpufreq",
	    "//exynos/soc-series/common/drivers/cpufreq:exynos-dsufreq",
	    "//exynos/soc-series/common/drivers/soc/samsung/cpuhp:exynos-cpuhp",
            "//exynos/soc-series/common/drivers/soc/samsung/cpupm:exynos-cpupm",
	    "//exynos/soc-series/common/kernel/sched/ems:ems",
	    "//exynos/soc-series/common/kernel/sched:exynos_mpam_policy",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/hts:hts",
	    "//exynos/soc-series/common/drivers/soc/samsung/xperf:xperf",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/esca:exynos-esca",
	    "//exynos/soc-series/common/drivers/soc/samsung/afm:exynos-afm",
            "//exynos/soc-series/common/drivers/i2c/busses:esca_mfd_bus",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/esca/plugins:exynos-flexpmu-dbg",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/esca/plugins:plugin_dbg",
	    "//exynos/soc-series/common/drivers/soc/samsung/boottime:exynos_boottime",
	    #POWER
	    #DVFS
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/dm:exynos-esca-dm",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/ect_parser:ect_parser",
            "//exynos/soc-series/common/drivers/devfreq:exynos-devfreq",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/pm_qos:exynos-pm-qos",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-wow:exynos-wow",
	    "//exynos/soc-series/common/drivers/devfreq:lealt-mon",
	    "//exynos/soc-series/common/drivers/devfreq:lealt-gov",
	    #BUS
	    "//exynos/soc-series/common/drivers/dma/samsung:samsung-pdma",
	    "//exynos/soc-series/common/drivers/soc/samsung/bcmdbg:exynos-bcm",
	    "//exynos/soc-series/common/drivers/soc/samsung/mifgov:exynos-mifgov",
        "//exynos/soc-series/common/drivers/bts:exynos-bts",
	    #"//exynos/soc-series/common/drivers/soc/samsung/bdu:exynos-bdu",
	    #DTM
	    "//exynos/soc-series/common/drivers/thermal:exynos_thermal_v2",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/mcinfo:exynos-mcinfo",
	    #POWER END
            "//exynos/soc-series/common/drivers/watchdog:s3c2410-wdt-ext",
            "//exynos/soc-series/common/drivers/pwm:pwm",
            "//exynos/soc-series/common/drivers/i2c/busses:i2c-exynos5.ext",
	    "//exynos/soc-series/common/drivers/ufs/host:ufs-exynos",
            "//exynos/soc-series/common/drivers/power/reset/exynos:exynos-reboot",
            "//exynos/soc-series/common/drivers/irqchip/exynos:gic-vh.v3",
	   #DPU
            "//exynos/soc-series/common/drivers/dpu:dpu",
            "//exynos/soc-series/common/drivers/dpu/panel:dpu_panel",
	    "//exynos/soc-series/common/drivers/gud/gud-s5e8865/TlcTui:t-base-tui",
	    "//exynos/soc-series/common/drivers/phy/samsung/mipi:phy-exynos-mipi-dsim",
	    "//exynos/soc-series/common/drivers/phy/samsung/mipi:phy-exynos-mipi",
	   #M2M
	    "//exynos/soc-series/common/drivers/scaler:scaler",
	    "//exynos/soc-series/common/drivers/smfc:smfc",
	   #Gud
	    "//exynos/soc-series/common/drivers/gud:mcDrvModule",
          # SoC PMIC
           "//exynos/soc-series/common/drivers/mfd:s2p_mfd",
           "//exynos/soc-series/common/drivers/mfd:main_pmic_mfd",
           "//exynos/soc-series/common/drivers/mfd:sub_pmic_mfd",
           "//exynos/soc-series/common/drivers/regulator:s2p_regulator",
           "//exynos/soc-series/common/drivers/regulator:pmic_class",
           "//exynos/soc-series/common/drivers/regulator:main_pmic_regulator",
           "//exynos/soc-series/common/drivers/regulator:sub_pmic_regulator",
           "//exynos/soc-series/common/drivers/regulator:s2mpb03_regulator",
           "//exynos/soc-series/common/drivers/regulator:s2dos05_regulator",
	    "//exynos/soc-series/common/drivers/rtc:s2p_rtc",
           "//exynos/soc-series/common/drivers/rtc:main_pmic_rtc",
           "//exynos/soc-series/common/drivers/input/keyboard:s2p_key",
           "//exynos/soc-series/common/drivers/input/keyboard:main_pmic_key",
           "//exynos/soc-series/common/drivers/iio/adc:s2p_adc",
           "//exynos/soc-series/common/drivers/iio/adc:main_pmic_adc",
           "//exynos/soc-series/common/drivers/pinctrl:s2p_pinctrl",
           "//exynos/soc-series/common/drivers/pinctrl:main_pmic_pinctrl",
           "//exynos/soc-series/common/drivers/pinctrl:sub_pmic_pinctrl",
	    # SoC PMIC END
	    "//exynos/soc-series/common/drivers/scsi:scsi_srpmb",
	   #EL2
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-el2:exynos-el2",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-el2:exynos-s2mpu",
	    #CM
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exynos-smc_logging",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exynos-sdm",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exyswd-rng",
	    #CM END
	   #IFPMIC
	    "//exynos/soc-series/common/drivers/mfd/samsung:s2mf301_mfd",
            "//exynos/soc-series/common/drivers/misc/samsung/ifconn:notifier_ifconn",
            "//exynos/soc-series/common/drivers/power/supply/samsung:pmeter_s2mf301",
            "//exynos/soc-series/common/drivers/power/supply/samsung:top_s2mf301",
            "//exynos/soc-series/common/drivers/misc/samsung/muic:s2mf301_muic",
            "//exynos/soc-series/common/drivers/power/supply/samsung:fuelgauge_s2mf301",
            "//exynos/soc-series/common/drivers/leds/samsung:leds-s2mf301",
            "//exynos/soc-series/common/drivers/power/supply/samsung:ifpmic_class",
            "//exynos/soc-series/common/drivers/power/supply/samsung:charger_s2mf301",
            "//exynos/soc-series/common/drivers/misc/samsung/ifconn:manager_ifconn",
            "//exynos/soc-series/common/drivers/usb/typec/samsung:s2mf301_usbpd",
            "//exynos/soc-series/common/drivers/power/supply/samsung:s2m_chg_manager",
	   #IFPMIC END
	    "//exynos/soc-series/common/drivers/thermal:exynos_amb_control",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exynos-pd_el3",
	    # USB
            "//exynos/soc-series/common/drivers/usb/dwc3:dwc3-exynos-usb",
            "//exynos/soc-series/common/drivers/phy/samsung/usb:phy-exynos-usbdrd-super",
	    "//exynos/soc-series/common/drivers/phy/samsung/usb:eusb_repeater",
            "//exynos/soc-series/common/drivers/usb/notify_lsi:usb_notify_layer",
            "//exynos/soc-series/common/drivers/usb/notify_lsi:usb_notifier",
	    "//exynos/soc-series/common/drivers/usb/gadget/function:usb_f_dm",
            "//exynos/soc-series/common/drivers/usb/gadget/function:usb_f_rndis_mp",
	    # USB END
	    #CP/GNSS IF
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/cpif:cpif-mods",
            "//exynos/soc-series/common/drivers/iommu/samsung:iommu.hsi",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/gnssif:gnssif-mods",
	    #CP/GNSS IF END

        "//exynos/soc-series/common/drivers/mfc:mfc",
	    # WLBT
	    "//exynos/soc-series/common/drivers/misc/samsung/slsi_core:mx_client_test_modap",
            "//exynos/soc-series/common/drivers/misc/samsung/slsi_core:scsc_mmap_modap",
            "//exynos/soc-series/common/drivers/misc/samsung/slsi_core:scsc_mx_modap",
            "//exynos/soc-series/common/drivers/misc/samsung/slsi_core:scsc_platform_mif_modap",
            "//exynos/soc-series/common/drivers/misc/samsung/slsi_core:scsc_logring_modap",
            "//exynos/soc-series/common/drivers/misc/samsung/slsi_core:scsc_log_collection_modap",
	    "//exynos/soc-series/common/drivers/net/wireless:scsc_wlan_modap",
	    "//exynos/soc-series/common/drivers/net/wireless:scsc_wifilogger_modap",
	    "//exynos/soc-series/common/drivers/misc/samsung/scsc_bt:scsc_bt_modap",
	    # WLBT END
	    # CPUFreq
	    "//exynos/soc-series/common/drivers/cpufreq:freq-qos-tracer",
	    "//exynos/soc-series/common/drivers/soc/samsung/ufcc:exynos-ufcc",
	    "//exynos/soc-series/common/drivers/soc/samsung/mpam:exynos-mpam",
	    "//exynos/soc-series/common/drivers/soc/samsung/mpam:exynos-msc-dsu",
	    # CPUFreq End
	    #MMC
            "//exynos/soc-series/common/drivers/mmc/host:dw_mmc-samsung",
            "//exynos/soc-series/common/drivers/mmc/host:dw_mmc-pltfm-samsung",
            "//exynos/soc-series/common/drivers/mmc/host:dw_mmc-exynos-samsung",
	   #MMC END
	    #SPI
	    "//exynos/soc-series/common/drivers/spi:spi_s3c64xx.ext",
	    #USI
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/usi:usi.v2",
        #AUDIO
        #"//exynos/soc-series/common/sound/soc/samsung/exynos:dp_dma",
        "//exynos/soc-series/common/sound/soc/codecs/tfa986x:tfa986x",
        "//exynos/soc-series/common/sound/soc/codecs/tfa986x:tfa_sysfs",
        "//exynos/soc-series/common/sound/soc/samsung/exynos/codecs/s5m3500x:s5m3500x",
        "//exynos/soc-series/common/sound/soc/samsung/exynos/abox:abox",
        "//exynos/soc-series/common/sound/soc/samsung/exynos/abox:abox_gic",
        "//exynos/soc-series/common/sound/soc/samsung/exynos/abox:abox_sync",
        "//exynos/soc-series/common/sound/soc/samsung/exynos/slif:slif",
        "//exynos/soc-series/common/sound/soc/samsung/exynos/vts:vts",
        "//exynos/soc-series/common/sound/soc/samsung/exynos/vts:vts_mailbox",
        "//exynos/soc-series/common/sound/soc/samsung/exynos:exynos_sound",
	"//exynos/soc-series/common/sound/usb:exynos-usb-audio-offloading",
        #AUDIO END
	# PROFILER START
        "//exynos/soc-series/common/drivers/soc/samsung/exynos/profiler:exynos-profiler-fn",
        "//exynos/soc-series/common/drivers/soc/samsung/exynos/profiler:exynos-main-profiler",
        "//exynos/soc-series/common/drivers/soc/samsung/exynos/profiler:exynos-cpu-profiler",
        "//exynos/soc-series/common/drivers/soc/samsung/exynos/profiler:exynos-mif-profiler",
        "//exynos/soc-series/common/drivers/soc/samsung/exynos/profiler:exynos-gpu-profiler",
        "//exynos/soc-series/common/drivers/soc/samsung/exynos/profiler:sgpu-profiler",
        "//exynos/soc-series/common/drivers/soc/samsung/exynos/profiler:sgpu-profiler-governor",
	"//exynos/soc-series/common/drivers/soc/samsung/exynos/profiler:exynos-dsu-profiler",
	"//exynos/soc-series/common/drivers/soc/samsung/exynos/profiler:exynos-system-profiler",
     "//exynos/soc-series/common/drivers/soc/samsung/exynos/ecu:exynos-ecu",
        # PROFILER END

	   # NPU
	    "//exynos/soc-series/common/drivers/vision:npu",
	   # NPU END
	    # CUSTOS
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/psp:psp",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/custos:custos",
	    # CUSTOS END
	    #CHUB
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/contexthub:contexthub",
	    #CHUB END
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:secmem",
        #NFC
        "//exynos/soc-series/common/drivers/nfc/samsung:sec_nfc",
        #NFC END
            #CAMERA
            "//exynos/external-modules/camera:camera.s5e8865_build_modules"
            #CAMERA END
        ] + selects.with_or({
            ("//exynos/soc-series/common:userdebug_build","//exynos/soc-series/common:eng_build"):[
                # For modules for development(eng/userdebug) only
                "//exynos/soc-series/common/drivers/spi:spi_s3c64xx.ext-test",
		"//exynos/soc-series/common/drivers/i2c/busses:i2c-exynos5.ext-test",
                "//exynos/soc-series/common/drivers/tty/serial:exynos_serial.test",
                "//exynos/soc-series/common/drivers/watchdog:s3c2410-wdt-ext.test",
                "//exynos/soc-series/common/drivers/pinctrl/samsung:gpio.test",
                "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:exynos-itmon.test",
                "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:dss.test",
                "//exynos/soc-series/common/drivers/soc/samsung/exynos/debug:memlogger.test",
                "//exynos/soc-series/common/drivers/misc/samsung/hardening:exynos-kcfi",
                "//exynos/soc-series/common/drivers/iommu/samsung:sysmmu-exynos.test",
                "//exynos/soc-series/common/drivers/soc/samsung/exynos/contexthub:chub_exynos.test",
                "//exynos/soc-series/common/drivers/soc/samsung/exynos/cal-if:power_exynos.test",
                "//exynos/soc-series/common/drivers/devfreq:exynos-devfreq.test",
				"//exynos/soc-series/common/drivers/soc/samsung/test:bus.test",
				"//exynos/soc-series/common/drivers/ufs/host:fmp_exynos.test",
                "//exynos/soc-series/common/drivers/thermal:dtm_exynos.test",
		"//exynos/soc-series/common/drivers/cpufreq:cpu_exynos.test",
		"//exynos/soc-series/common/kernel/sched/ems:ems_exynos.test",
                "//exynos/soc-series/common/sound/soc/samsung/exynos/vts/test:vts_exynos_test",
                "//exynos/soc-series/common/drivers/net/wireless:scsc_wlan.test_modap",
                "//exynos/soc-series/common/sound/soc/samsung/exynos/abox/test:audio_exynos_test",
                "//exynos/soc-series/common/drivers/dpu/tests:dpu.test",
                "//exynos/soc-series/common/drivers/misc/samsung/scsc_bt:scsc_bt.test",
                "//exynos/soc-series/common/drivers/scaler:scaler.test",
                "//exynos/soc-series/common/drivers/smfc:smfc.test",
                "//exynos/soc-series/common/drivers/mfc:mfc.test",
		"//exynos/soc-series/common/drivers/usb/dwc3:dwc3-exynos-usb.test",
		"//exynos/soc-series/common/drivers/ufs/host:ufs-exynos.test",
		"//exynos/soc-series/common/drivers/soc/samsung/exynos/cpif:cpif_exynos.test",
		"//exynos/soc-series/common/drivers/soc/samsung/exynos/gnssif:gnssif_exynos.test",
		"//exynos/soc-series/common/drivers/mfd:sub_pmic_mfd_exynos.test",
		"//exynos/soc-series/common/drivers/soc/samsung/exynos/custos:custos_exynos.test",
        	"//exynos/soc-series/common/drivers/nfc/samsung:sec_nfc_exynos.test",
		"//exynos/soc-series/common/drivers/mfd/samsung:if_pmic_exynos.test",
                "//exynos/soc-series/common/drivers/soc/samsung/exynos/hts:hts.test" ,
		"//exynos/soc-series/common/drivers/usb/typec/samsung:ifpmic_usbpd_exynos.test",
		"//exynos/soc-series/common/drivers/misc/samsung/muic:ifpmic_muic_exynos.test",
            ],
            "//conditions:default": [],
        }),
        visibility = [
            "//exynos/device:__subpackages__",
            "//exynos/soc-series:__subpackages__",
            "//exynos/external-modules:__subpackages__",
        ],
    )

def register_s5e8865_soc_ddk_module():
    define_s5e8865_soc_ddk_module("eng")
    define_s5e8865_soc_ddk_module("userdebug")
    define_s5e8865_soc_ddk_module("user")
