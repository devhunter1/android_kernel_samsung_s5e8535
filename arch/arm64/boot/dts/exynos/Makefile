# SPDX-License-Identifier: GPL-2.0
subdir-y += google

dtb-$(CONFIG_ARCH_EXYNOS) += \
	exynos5433-tm2.dtb		\
	exynos5433-tm2e.dtb		\
	exynos7-espresso.dtb		\
	exynos7885-jackpotlte.dtb	\
	exynos850-e850-96.dtb		\
	exynosautov9-sadk.dtb		\
	exynosautov920-sadk.dtb

dtb-$(CONFIG_SOC_S5E9945) += s5e9945.dtb
dtb-$(CONFIG_SOC_S5E9965) += s5e9965.dtb
dtb-$(CONFIG_SOC_S5E8865) += s5e8865.dtb
dtb-$(CONFIG_SOC_S5E8535) += s5e8535.dtb
dtb-$(CONFIG_SOC_S5E8365) += s5e8365.dtb

ifdef CONFIG_EXYNOS_EMULATOR
dtb-$(CONFIG_SOC_S5E8855) += s5e8855_emul.dtb
dtb-$(CONFIG_SOC_S5E9955) += s5e9955_emul.dtb
else
dtb-$(CONFIG_SOC_S5E9955) += s5e9955.dtb
dtb-$(CONFIG_SOC_S5E8855) += s5e8855.dtb
endif

dtbo-$(CONFIG_SOC_S5E9965) += \
        s5e9965_evt0.dtbo \
        s5e9965_evt1.dtbo
