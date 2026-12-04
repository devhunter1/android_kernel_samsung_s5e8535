#
# Makefile for nanohub
#

ifneq ($(TARGET_SOC),"")
EXTRA_CFLAGS := -DTARGET_SOC=$(TARGET_SOC)
endif

ifneq ($(EXYNOS_SOC),"")
EXTRA_CFLAGS := -DTARGET_SOC=$(EXYNOS_SOC)
endif

obj-$(CONFIG_CONTEXTHUB) += contexthub.o
nanohub-y := mailbox.o mailbox_chub.o chub.o chub_boot.o ipc.o ipc_ap.o log.o debug.o chre.o
nanohub-$(CONFIG_SENSOR_DRV) += main.o comms.o
