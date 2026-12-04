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
    "pinctrl-samsung-ext.ko",
    "irq-gic-vh.ko",
    "i2c-exynos5-ext.ko",
    "exynos-chipid_v2.ko",
    "samsung_dma_heap.ko",
    "samsung_iommu.ko",
    "samsung-iommu-group.ko",
    "samsung-secure-iova.ko",
    "exynos-cpu-phyid.ko",
    "exynos-cpupm.ko",
    "exynos-pmu-if.ko",
    "exynos-cpuhp.ko",
    "cmupmucal.ko",
    "exynos-pd_el3.ko",
    "exyswd-rng.ko",
    "clk_exynos.ko",
    "exynos-usi_v2.ko",
    "exynos-pd.ko",
    "exynos-pm.ko",
    "exynos-s2i.ko",
    "spi-s3c64xx-ext.ko",
    "exynos-pd-dbg.ko",
    # ACPM
    "exynos-acpm.ko",
    "exynos-flexpmu-dbg.ko",
    "plugin_dbg.ko",
    "acpm-mfd-bus.ko",
    # ACPM END
    #DVFS
    "ect_parser.ko",
    "exynos_devfreq.ko",
    "exynos-pm-qos.ko",
    "exynos-esca-dm.ko",
    "exynos-wow.ko",
    #DVFS END
    #BUS
    "samsung-pdma.ko",
    "exynosbts.ko",
    "exynos-bcm.ko",
    #BUS END
    #DTM
    "exynos_thermal_v2.ko",
    "exynos-mcinfo.ko",
    #DTM END
    #SoC PMIC
    "s2p_mfd.ko",
    "main_pmic_mfd.ko",
    "sub_pmic_mfd.ko",
    "pmic_class.ko",
    "s2p_regulator.ko",
    "main_pmic_regulator.ko",
    "sub_pmic_regulator.ko",
    "s2mpb06_mfd.ko",
    "s2mpb06_regulator.ko",
    "s2dos05_regulator.ko",
    "s2p_rtc.ko",
    "main_pmic_rtc.ko",
    "s2p_key.ko",
    "main_pmic_key.ko",
    "s2p_pinctrl.ko",
    "main_pmic_pinctrl.ko",
    "sub_pmic_pinctrl.ko",
    "s2p_adc.ko",
    "main_pmic_adc.ko",
    #SoC PMIC END
    "ufs-exynos-core.ko",
    "mali_kbase.ko",
    "s3c2410_wdt_ext.ko",
    "exynos-reboot.ko",
    "pwm-exynos.ko",
    #DPU
    "exynos_drmdpu.ko",
    "exynos_drmdpu_panel.ko",
    "t-base-tui.ko",
    "phy-exynos-mipi-dsim.ko",
    "phy-exynos-mipi.ko",
    #DEBUG
    "dss.ko",
    "dss-debug-kinfo.ko",
    "exynos-getcpustate.ko",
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
    #M2M
    "scaler.ko",
    "smfc.ko",
    #GUD
    "mcDrvModule.ko",
    #IFPMIC
    "s2mf301_mfd.ko",
    "notifier_ifconn.ko",
    "pmeter_s2mf301.ko",
    "top_s2mf301.ko",
    "s2mf301_muic.ko",
    "fuelgauge_s2mf301.ko",
    "leds-s2mf301.ko",
    "ifpmic_class.ko",
    "charger_s2mf301.ko",
    "manager_ifconn.ko",
    "s2mf301_usbpd.ko",
    "s2m_chg_manager.ko",
    #IFPMIC END
    #USB
    "phy-exynos-usbdrd-super.ko",
    "dwc3-exynos-usb.ko",
    "exynos-usb-audio-offloading.ko",
    "usb_notify_layer.ko",
    "usb_notifier.ko",
    "usb_f_dm.ko",
    "usb_f_rndis_mp.ko",
    #USB END
    "scsi_srpmb.ko",
    #EL2
    "exynos-el2.ko",
    "exynos-s2mpu.ko",
    #EL2 END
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
    #MMC END
    "exynos_mfc.ko",
    #Scheduler
    "ems.ko",
    #Scheduler END
    "xperf.ko",
    "exynos-afm.ko",
    #CHUB
    "contexthub.ko",
    #CHUB END
    "secmem.ko"
]

_VENDOR_DEV_MODULE_LIST = [
    # modules only for debug/developments.
    "exynos-debug-test.ko",
    "exynos-kcfi.ko"
]

_VENDOR_DEV_DLKM_MODULE_LIST = [
    # modules only for debug/developments.
    # Do NOT add kunit test modules here. Please use _VENDOR_KUNIT_TEST_LIST.
    "itmon_exynos_test.ko",
]

_VENDOR_DDK_MODULE_LIST = [
]

_VENDOR_DLKM_DDK_MODULE_LIST = [
]

_VENDOR_DLKM_MODULE_LIST = [
     # For vendor_dlkm in order
]

_VENDOR_DLKM_BOOT_COMPLETE_MODULE_LIST = [
    # For vendor_dlkm in order
]

_SYSTEM_DLKM_BLOCKLIST = [
]

_VENDOR_DLKM_BLOCKLIST = [
    # For vendor_dlkm blocklist
]

_VENDOR_KUNIT_TEST_LIST = [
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

def define_s5e8535_soc_ddk_module(variant):
    kernel_module_group(
        name = "s5e8535_soc_ddk_module.{}".format(variant),
        srcs = [
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/chip-id:chipid.v2",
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
            "//exynos/soc-series/common/drivers/watchdog:s3c2410-wdt-ext",
            "//exynos/soc-series/common/drivers/power/reset/exynos:exynos-reboot",
            "//exynos/soc-series/common/drivers/clocksources:mct.v3",
            "//exynos/soc-series/common/drivers/tty/serial:exynos_serial",
            "//exynos/soc-series/common/drivers/pinctrl/samsung:pinctrl-samsung-ext",
            "//exynos/soc-series/common/drivers/irqchip/exynos:gic-vh",
            "//exynos/soc-series/common/drivers/i2c/busses:i2c-exynos5.ext",
            "//exynos/soc-series/common/drivers/iommu/samsung:iommu.v8",
            "//exynos/soc-series/common/drivers/iommu/samsung:iommu.group.v8",
            "//exynos/soc-series/common/drivers/iommu/samsung:iommu.secure-iova",
            "//exynos/soc-series/common/drivers/dma-buf/heaps/samsung:dma-buf.heaps",
	    "//exynos/soc-series/common/drivers/soc/samsung/cpu-phyid:exynos-cpu-phyid",
            "//exynos/soc-series/common/drivers/soc/samsung/cpupm:exynos-cpupm",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/pmu-if:exynos-pmu-if",
	    "//exynos/soc-series/common/drivers/soc/samsung/cpuhp:exynos-cpuhp",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exynos-pd_el3",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:exyswd-rng",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/cal-if:cmupmucal",
            "//exynos/soc-series/common/drivers/clk/samsung:clk_exynos",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/usi:usi.v2",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-pd:exynos-pd",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-pm:exynos-pm",
	    "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-pm:exynos-s2i",
	    "//exynos/soc-series/common/drivers/spi:spi_s3c64xx.ext",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-pd:exynos-pd-dbg",
            # ACPM
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/acpm:exynos-acpm",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/acpm:exynos-flexpmu-dbg",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/acpm:plugin_dbg",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/acpm:acpm_mfd_bus",
            # ACPM END
            #DVFS
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/ect_parser:ect_parser",
	    "//exynos/soc-series/common/drivers/devfreq:exynos-acpm-devfreq",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/pm_qos:exynos-pm-qos",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/dm:exynos-esca-dm",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-wow:exynos-wow",
            #DVFS END
            #BUS
            "//exynos/soc-series/common/drivers/dma/samsung:samsung-pdma",
            "//exynos/soc-series/common/drivers/bts:exynos-bts",
	    "//exynos/soc-series/common/drivers/soc/samsung/bcmdbg:exynos-bcm",
            #BUS END
            #CPU freq
            "//exynos/soc-series/common/drivers/cpufreq:exynos-cpufreq",
            "//exynos/soc-series/common/drivers/cpufreq:freq-qos-tracer",
            "//exynos/soc-series/common/drivers/cpufreq:exynos-dsufreq",
            "//exynos/soc-series/common/drivers/soc/samsung/ufcc:exynos-ufcc",
            #CPU freq end
	    #Scheduler
	    "//exynos/soc-series/common/kernel/sched/ems:ems",
	    #Scheduler End
	    "//exynos/soc-series/common/drivers/soc/samsung/xperf:xperf",
	    "//exynos/soc-series/common/drivers/ufs/host:ufs-exynos",
	    "//exynos/soc-series/common/drivers/pwm:pwm",
            #SoC PMIC
	    "//exynos/soc-series/common/drivers/mfd:s2p_mfd",
            "//exynos/soc-series/common/drivers/mfd:main_pmic_mfd.acpm",
            "//exynos/soc-series/common/drivers/mfd:sub_pmic_mfd.acpm",
	    "//exynos/soc-series/common/drivers/mfd:s2mpb06_mfd",
	    "//exynos/soc-series/common/drivers/regulator:pmic_class",
            "//exynos/soc-series/common/drivers/regulator:s2p_regulator",
	    "//exynos/soc-series/common/drivers/regulator:main_pmic_regulator",
	    "//exynos/soc-series/common/drivers/regulator:sub_pmic_regulator",
	    "//exynos/soc-series/common/drivers/regulator:s2dos05_regulator",
	    "//exynos/soc-series/common/drivers/regulator:s2mpb06_regulator",
	    "//exynos/soc-series/common/drivers/rtc:s2p_rtc",
	    "//exynos/soc-series/common/drivers/rtc:main_pmic_rtc",
	    "//exynos/soc-series/common/drivers/input/keyboard:s2p_key",
            "//exynos/soc-series/common/drivers/input/keyboard:main_pmic_key",
	    "//exynos/soc-series/common/drivers/iio/adc:s2p_adc",
	    "//exynos/soc-series/common/drivers/iio/adc:main_pmic_adc.acpm",
            "//exynos/soc-series/common/drivers/pinctrl:s2p_pinctrl",
            "//exynos/soc-series/common/drivers/pinctrl:main_pmic_pinctrl",
            "//exynos/soc-series/common/drivers/pinctrl:sub_pmic_pinctrl",
            #SoC PMIC END
	    #DPU
            "//exynos/soc-series/common/drivers/dpu:dpu",
            "//exynos/soc-series/common/drivers/dpu/panel:dpu_panel",
	    "//exynos/soc-series/common/drivers/gud/gud-s5e8535/TlcTui:t-base-tui",
            "//exynos/soc-series/common/drivers/phy/samsung/mipi:phy-exynos-mipi-dsim",
            "//exynos/soc-series/common/drivers/phy/samsung/mipi:phy-exynos-mipi",
            #M2M
            "//exynos/soc-series/common/drivers/scaler:scaler",
            "//exynos/soc-series/common/drivers/smfc:smfc",
            #GUD
	    "//exynos/soc-series/common/drivers/gud:mcDrvModule",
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
            #DTM
            "//exynos/soc-series/common/drivers/thermal:exynos_thermal_v2_acpm",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/mcinfo:exynos-mcinfo",
            #DTM END
            #USB
            "//exynos/soc-series/common/drivers/usb/dwc3:dwc3-exynos-usb",
            "//exynos/soc-series/common/drivers/phy/samsung/usb:phy-exynos-usbdrd-super",
            "//exynos/soc-series/common/sound/usb:exynos-usb-audio-offloading",
            "//exynos/soc-series/common/drivers/usb/notify_lsi:usb_notify_layer",
            "//exynos/soc-series/common/drivers/usb/notify_lsi:usb_notifier",
            "//exynos/soc-series/common/drivers/usb/gadget/function:usb_f_dm",
	    "//exynos/soc-series/common/drivers/usb/gadget/function:usb_f_rndis_mp",
            #USB END
	    "//exynos/soc-series/common/drivers/scsi:scsi_srpmb",
	    #EL2
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-el2:exynos-el2",
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/exynos-el2:exynos-s2mpu",
	    #EL2 END
            #MMC
            "//exynos/soc-series/common/drivers/mmc/host:dw_mmc-samsung",
            "//exynos/soc-series/common/drivers/mmc/host:dw_mmc-pltfm-samsung",
            "//exynos/soc-series/common/drivers/mmc/host:dw_mmc-exynos-samsung",
            #MMC END
            "//exynos/soc-series/common/drivers/mfc:mfc",
            "//exynos/soc-series/common/drivers/soc/samsung/afm:exynos-afm",
            "//exynos/soc-series/common/drivers/gpu/arm:mali.gpu",
            #CHUB
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/contexthub:contexthub",
            #CHUB END
            "//exynos/soc-series/common/drivers/soc/samsung/exynos/security:secmem",
        ] + selects.with_or({
            ("//exynos/soc-series/common:userdebug_build","//exynos/soc-series/common:eng_build"):[
                # For modules for development(eng/userdebug) only
	    "//exynos/soc-series/common/drivers/misc/samsung/hardening:exynos-kcfi"
            ],
            "//conditions:default": [],
        }),
        visibility = [
            "//exynos/device:__subpackages__",
            "//exynos/soc-series:__subpackages__",
            "//exynos/external-modules:__subpackages__",
        ],
    )

def register_s5e8535_soc_ddk_module():
    define_s5e8535_soc_ddk_module("eng")
    define_s5e8535_soc_ddk_module("userdebug")
    define_s5e8535_soc_ddk_module("user")
