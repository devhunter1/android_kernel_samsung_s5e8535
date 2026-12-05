fimc-is-objs	:= is-core.o \
		is-groupmgr.o \
		is-resourcemgr.o \
		is-devicemgr.o \
		is-video-sensor.o \
		is-subdev-ctrl.o \
		is-device-ischain.o \
		is-interface-wrap.o \
		is-device-sensor_v2.o \
		is-time.o \
		is-dt.o \
		is-dt-sysfs.o \
		is-ixc-config.o \
		is-device-camif-dma.o \
		pablo-nfi.o \
		pablo-device-camif-subblks.o \
		pablo-video.o \
		pablo-video-leader.o

fimc-is-$(CONFIG_EXYNOS_DEVICE_MIPI_CSIS_VER4) += is-device-csi_v4.o
fimc-is-$(CONFIG_VIDEO_EXYNOS_PABLO_LIB_VOTF) += is-votfmgr.o
# TODO: deprecate CONFIG_VIDEO_EXYNOS_CAMERA_POSTPROCESS_VOTF
fimc-is-$(CONFIG_VIDEO_EXYNOS_CAMERA_POSTPROCESS_VOTF) += is-votfmgr.o

# debug
fimc-is-objs += debug/pablo-stream-info.o
fimc-is-objs += debug/pablo-stream-sysfs.o
fimc-is-$(CONFIG_PABLO_EIST_SERVER) += debug/pablo-eist.o
fimc-is-$(CONFIG_PABLO_EIST_SERVER) += debug/pablo-eist-mbox.o

# SPI
pablo-spis-objs := is-spi.o
obj-$(CONFIG_PABLO_SPI) += pablo-spis.o

# testing
fimc-is-objs += testing/pablo-self-test-result.o
fimc-is-objs += testing/pablo-sensor-self-test.o
fimc-is-objs += testing/pablo-phy-tune.o
fimc-is-$(CONFIG_PABLO_KUNIT_TEST) += testing/pablo-device-test.o

obj-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += fimc-is.o
obj-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += post/
obj-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += sensor/
obj-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += ischain/
obj-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += hardware/
obj-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += lib/
obj-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += icpu/
obj-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += testing/self/
obj-$(CONFIG_PABLO_KUNIT_TEST) += testing/kunit/

# v4l2
fimc-is-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += v4l2/file.o
fimc-is-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += v4l2/format.o
fimc-is-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += v4l2/ioctl.o
fimc-is-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += v4l2/vb2.o
fimc-is-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += v4l2/video.o
fimc-is-$(CONFIG_PABLO_UNIT_TEST) += v4l2/test.o

pablo-smc-objs := lib/pablo-smc.o
obj-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += pablo-smc.o

pablo-init-objs := lib/pablo-init.o
obj-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += pablo-init.o

# hardware
fimc-is-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += hardware/is-hw-control.o \
					hardware/is-hw-control-m2m.o \
					hardware/is-hw-dm.o

fimc-is-$(CONFIG_PABLO_HW_HELPER_V1) += hardware/pablo-hw-helper-v1.o \
					interface/is-interface-library.o \
					interface/pablo-interface-ddk-mock.o
fimc-is-$(CONFIG_PABLO_ICPU) += interface/pablo-interface-irta.o

fimc-is-$(CONFIG_PABLO_V8_1_0) += hardware/is-hw-3aa.o \
		hardware/is-hw-isp.o \
		hardware/is-hw-vra.o
fimc-is-$(CONFIG_PABLO_V8_10_0) += hardware/is-hw-3aa.o \
		hardware/is-hw-isp.o \
		hardware/is-hw-vra.o
fimc-is-$(CONFIG_PABLO_V8_20_0) += hardware/is-hw-3aa.o \
		hardware/is-hw-isp.o \
		hardware/is-hw-vra-v2.o
fimc-is-$(CONFIG_PABLO_V9_1_0) += hardware/is-hw-3aa.o \
		hardware/is-hw-isp.o \
		hardware/is-hw-lme.o \
		hardware/is-hw-yuvpp.o
fimc-is-$(CONFIG_PABLO_V9_10_0) += hardware/is-hw-3aa.o \
		hardware/is-hw-isp.o \
		hardware/is-hw-lme.o \
		hardware/is-hw-yuvpp.o
fimc-is-$(CONFIG_PABLO_V10_1_0) += hardware/is-hw-cstat.o \
		hardware/is-hw-byrp.o \
		hardware/is-hw-rgbp.o \
		hardware/is-hw-lme-v2.o \
		hardware/is-hw-yuvp-v1_1.o \
		hardware/is-hw-mcfp.o
fimc-is-$(CONFIG_PABLO_V10_20_0) += hardware/is-hw-3aa-v2.o \
		hardware/is-hw-isp-v2.o \
		hardware/is-hw-orbmch.o
fimc-is-$(CONFIG_PABLO_V11_0_0) += hardware/is-hw-cstat-v2.o
fimc-is-$(CONFIG_PABLO_V11_20_0) += hardware/is-hw-cstat-v2.o
fimc-is-$(CONFIG_PABLO_V11_30_0) += hardware/is-hw-cstat-v2.o
fimc-is-$(CONFIG_PABLO_V12_0_0) += hardware/pablo-hw-cstat.o
fimc-is-$(CONFIG_PABLO_V12_1_0) += hardware/pablo-hw-cstat.o
fimc-is-$(CONFIG_PABLO_V12_20_0) += hardware/is-hw-cstat-v2.o
fimc-is-$(CONFIG_PABLO_V13_0_0) += hardware/pablo-hw-byrp-v3.o
fimc-is-$(CONFIG_PABLO_V13_0_0) += hardware/pablo-hw-rgbp.o
fimc-is-$(CONFIG_PABLO_V13_20_0) += hardware/is-hw-cstat-v2.o
fimc-is-$(CONFIG_PABLO_V14_0_0) += hardware/pablo-hw-byrp-v3.o
fimc-is-$(CONFIG_PABLO_V14_0_0) += hardware/pablo-hw-rgbp.o
fimc-is-$(CONFIG_PABLO_V14_20_0) += hardware/is-hw-cstat-v2.o
fimc-is-$(CONFIG_PABLO_V14_30_0) += hardware/pablo-hw-itp.o
fimc-is-$(CONFIG_PABLO_V14_30_0) += hardware/pablo-hw-ipp.o
fimc-is-$(CONFIG_PABLO_V15_0_0) += hardware/pablo-hw-byrp-v3.o
fimc-is-$(CONFIG_PABLO_V15_0_0) += hardware/pablo-hw-rgbp.o

fimc-is-$(CONFIG_CAMERA_PDP) += hardware/is-hw-pdp.o

# hardware/api
fimc-is-$(CONFIG_PABLO_V8_1_0) += hardware/api/vra/is-hw-api-vra.o
fimc-is-$(CONFIG_PABLO_V8_10_0) += hardware/api/vra/is-hw-api-vra.o
fimc-is-$(CONFIG_PABLO_V8_20_0) += hardware/api/vra/is-hw-api-vra-v3_2.o

fimc-is-$(CONFIG_CSIS_PDP_TOP_V5_0) += hardware/api/csis_top/is-hw-api-csis_pdp_top-v5_0.o
fimc-is-$(CONFIG_CSIS_PDP_TOP_V5_20) += hardware/api/csis_top/is-hw-api-csis_pdp_top-v5_20.o
fimc-is-$(CONFIG_CSIS_PDP_TOP_V6_0) += hardware/api/csis_top/is-hw-api-csis_pdp_top-v6_0.o
fimc-is-$(CONFIG_CSIS_PDP_TOP_V6_1) += hardware/api/csis_top/is-hw-api-csis_pdp_top-v6_0.o
fimc-is-$(CONFIG_CSIS_PDP_TOP_V13_0) += hardware/api/csis_top/is-hw-api-csis-pdp-top-v13_0.o
fimc-is-$(CONFIG_CSIS_PDP_TOP_V14_0) += hardware/api/csis_top/is-hw-api-csis-pdp-top-v14_0.o
fimc-is-$(CONFIG_CSIS_PDP_TOP_V15_0) += hardware/api/csis_top/pablo-hw-api-csis-pdp-top-v15_0.o

fimc-is-$(CONFIG_PDP_V1_0_0) += hardware/api/pdp/is-hw-api-pdp-v1_0_0.o
fimc-is-$(CONFIG_PDP_V3_1) += hardware/api/pdp/is-hw-api-pdp-v3_1.o
fimc-is-$(CONFIG_PDP_V4_1) += hardware/api/pdp/is-hw-api-pdp-v4_0.o
fimc-is-$(CONFIG_PDP_V4_4) += hardware/api/pdp/is-hw-api-pdp-v4_0.o
fimc-is-$(CONFIG_PDP_V5_0) += hardware/api/pdp/is-hw-api-pdp-v4_0.o
fimc-is-$(CONFIG_PDP_V6_0) += hardware/api/pdp/is-hw-api-pdp-v6_0.o
fimc-is-$(CONFIG_PDP_V13_0) += hardware/api/pdp/is-hw-api-pdp-v6_0.o
fimc-is-$(CONFIG_PDP_V14_0) += hardware/api/pdp/is-hw-api-pdp-v6_0.o
fimc-is-$(CONFIG_PDP_V15_0) += hardware/api/pdp/is-hw-api-pdp-v6_0.o
fimc-is-$(CONFIG_CSTAT_V1_1) += hardware/api/cstat/is-hw-api-cstat-v1_1.o
fimc-is-$(CONFIG_CSTAT_V2_0) += hardware/api/cstat/is-hw-api-cstat-v2_0.o
fimc-is-$(CONFIG_CSTAT_V1_20) += hardware/api/cstat/is-hw-api-cstat-v1_20.o
fimc-is-$(CONFIG_CSTAT_V1_40) += hardware/api/cstat/is-hw-api-cstat-v1_40.o
fimc-is-$(CONFIG_CSTAT_V2_20) += hardware/api/cstat/is-hw-api-cstat-v2_20.o
fimc-is-$(CONFIG_CSTAT_V3_0) += hardware/api/cstat/is-hw-api-cstat-v3_0.o
fimc-is-$(CONFIG_CSTAT_V3_20) += hardware/api/cstat/is-hw-api-cstat-v3_20.o
fimc-is-$(CONFIG_CSTAT_V4_20) += hardware/api/cstat/is-hw-api-cstat-v4_20.o
fimc-is-$(CONFIG_BYRP_V1_1) += hardware/api/byrp/is-hw-api-byrp-v1_1.o
fimc-is-$(CONFIG_BYRP_API_V4_0) += hardware/api/byrp/pablo-hw-api-byrp-v4_0.o
fimc-is-$(CONFIG_BYRP_API_V14_0) += hardware/api/byrp/pablo-hw-api-byrp-v14_0.o
fimc-is-$(CONFIG_BYRP_API_V15_0) += hardware/api/byrp/pablo-hw-api-byrp-v15_0.o
fimc-is-$(CONFIG_RGBP_V1_1) += hardware/api/rgbp/is-hw-api-rgbp-v1_1.o
fimc-is-$(CONFIG_YUVPP_V2_1) += hardware/api/yuvp/is-hw-api-yuvpp-v2_1.o
fimc-is-$(CONFIG_LME_V1_1) += hardware/api/lme/is-hw-api-lme-v1_1.o
fimc-is-$(CONFIG_LME_V2_1) += hardware/api/lme/is-hw-api-lme-v2_1.o
fimc-is-$(CONFIG_MCFP_V10_1) += hardware/api/mcfp/is-hw-api-mcfp-v10_1.o
fimc-is-$(CONFIG_YUVP_V1_1) += hardware/api/yuvp/is-hw-api-yuvp-v1_1.o
fimc-is-$(CONFIG_TAA_V9_20) += hardware/api/ipp/is-hw-api-3aa-v9_20.o
fimc-is-$(CONFIG_DNS_V1_20) += hardware/api/dns/is-hw-api-dns-v1_20.o
fimc-is-$(CONFIG_ITP_V1_20) += hardware/api/itp/is-hw-api-itp-v1_20.o
fimc-is-$(CONFIG_ORBMCH_V2_1) += hardware/api/orbmch/is-hw-api-orbmch-v2_1.o
fimc-is-$(CONFIG_MCFP_V10_20) += hardware/api/mcfp/is-hw-api-mcfp-v10_20.o
fimc-is-$(CONFIG_RGBP_API_V13_0) += hardware/api/rgbp/pablo-hw-api-rgbp-v13_0.o
fimc-is-$(CONFIG_RGBP_API_V14_0) += hardware/api/rgbp/pablo-hw-api-rgbp-v14_0.o
fimc-is-$(CONFIG_RGBP_API_V15_0) += hardware/api/rgbp/pablo-hw-api-rgbp-v15_0.o
fimc-is-$(CONFIG_IPP_API_V14_30) += hardware/api/ipp/pablo-hw-api-ipp-v14_30.o
fimc-is-$(CONFIG_ITP_API_V14_30) += hardware/api/itp/pablo-hw-api-itp-v14_30.o
# interface
fimc-is-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += interface/is-interface-ischain.o \
		interface/is-interface-ddk.o

fimc-is-$(CONFIG_PABLO_V8_1_0) += interface/is-interface-vra.o
fimc-is-$(CONFIG_PABLO_V8_10_0) += interface/is-interface-vra.o
fimc-is-$(CONFIG_PABLO_V8_20_0) += interface/is-interface-vra-v2.o
fimc-is-$(CONFIG_PABLO_SENSOR_ADT) += interface/pablo-sensor-adapter-v1.o
fimc-is-$(CONFIG_PABLO_ICPU_ADT_V2) += interface/pablo-icpu-adapter-v2.o
fimc-is-$(CONFIG_PABLO_CRTA_BUFMGR) += interface/pablo-crta-bufmgr.o

# ischain
fimc-is-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) += ischain/setup-is-module.o \
					ischain/pablo-hw-chain-info-common.o \
					ischain/pablo-subdev-api.o \
					ischain/pablo-subdev-mcsc-api.o \

fimc-is-$(CONFIG_PABLO_V11_0_0) += ischain/is-v11_0_0/setup-is.o \
		ischain/is-v11_0_0/setup-is-sensor.o \
		ischain/is-v11_0_0/is-hw-pwr.o \
		ischain/is-v11_0_0/is-hw-chain.o \
		ischain/is-v11_0_0/is-hw-dvfs.o \
		ischain/is-v11_0_0/is-subdev-cstat.o \
		ischain/is-v11_0_0/is-subdev-byrp.o \
		ischain/is-v11_0_0/is-subdev-rgbp.o \
		ischain/is-v11_0_0/is-subdev-mcs.o \
		ischain/is-v11_0_0/is-subdev-mcsp.o \
		ischain/is-v11_0_0/is-subdev-paf.o \
		ischain/is-v11_0_0/is-subdev-yuvp.o \
		ischain/is-v11_0_0/is-subdev-mcfp.o \
		ischain/is-v11_0_0/is-subdev-lme.o \
		ischain/is-v11_0_0/is-subdev-sensor.o \
		ischain/is-v11_0_0/is-votf.o \
		ischain/is-v11_0_0/pablo-hw-chain-info.o

fimc-is-$(CONFIG_PABLO_V11_20_0) += ischain/is-v11_20_0/setup-is.o \
		ischain/is-v11_20_0/setup-is-sensor.o \
		ischain/is-v11_20_0/is-hw-pwr.o \
		ischain/is-v11_20_0/is-hw-chain.o \
		ischain/is-v11_20_0/is-hw-dvfs.o \
		ischain/is-v11_20_0/is-subdev-cstat.o \
		ischain/is-v11_20_0/is-subdev-byrp.o \
		ischain/is-v11_20_0/is-subdev-rgbp.o \
		ischain/is-v11_20_0/is-subdev-mcs.o \
		ischain/is-v11_20_0/is-subdev-mcsp.o \
		ischain/is-v11_20_0/is-subdev-paf.o \
		ischain/is-v11_20_0/is-subdev-yuvp.o \
		ischain/is-v11_20_0/is-subdev-mcfp.o \
		ischain/is-v11_20_0/is-subdev-lme.o \
		ischain/is-v11_20_0/is-subdev-sensor.o \
		ischain/is-v11_20_0/is-votf.o \
		ischain/is-v11_20_0/pablo-hw-chain-info.o

fimc-is-$(CONFIG_PABLO_V11_30_0) += ischain/is-v11_30_0/setup-is.o \
		ischain/is-v11_30_0/setup-is-sensor.o \
		ischain/is-v11_30_0/is-hw-pwr.o \
		ischain/is-v11_30_0/is-hw-chain.o \
		ischain/is-v11_30_0/is-hw-dvfs.o \
		ischain/is-v11_30_0/is-subdev-cstat.o \
		ischain/is-v11_30_0/is-subdev-byrp.o \
		ischain/is-v11_30_0/is-subdev-rgbp.o \
		ischain/is-v11_30_0/is-subdev-mcs.o \
		ischain/is-v11_30_0/is-subdev-mcsp.o \
		ischain/is-v11_30_0/is-subdev-paf.o \
		ischain/is-v11_30_0/is-subdev-yuvp.o \
		ischain/is-v11_30_0/is-subdev-mcfp.o \
		ischain/is-v11_30_0/is-subdev-lme.o \
		ischain/is-v11_30_0/is-subdev-sensor.o \
		ischain/is-v11_30_0/is-subdev-sensor-vc.o \
		ischain/is-v11_30_0/is-votf.o \
		ischain/is-v11_30_0/pablo-hw-chain-info.o

fimc-is-$(CONFIG_PABLO_V12_0_0) += ischain/is-v12_0_0/setup-is.o \
		ischain/is-v12_0_0/setup-is-sensor.o \
		ischain/is-v12_0_0/is-hw-pwr.o \
		ischain/is-v12_0_0/is-hw-chain.o \
		ischain/is-v12_0_0/is-hw-dvfs.o \
		ischain/is-v12_0_0/is-subdev-cstat.o \
		ischain/is-v12_0_0/is-subdev-byrp.o \
		ischain/is-v12_0_0/is-subdev-rgbp.o \
		ischain/is-v12_0_0/is-subdev-mcs.o \
		ischain/is-v12_0_0/is-subdev-mcsp.o \
		ischain/is-v12_0_0/is-subdev-yuvp.o \
		ischain/is-v12_0_0/is-subdev-shrp.o \
		ischain/is-v12_0_0/is-subdev-mcfp.o \
		ischain/is-v12_0_0/is-subdev-lme.o \
		ischain/is-v12_0_0/is-subdev-sensor.o \
		ischain/is-v12_0_0/is-votf.o \
		ischain/is-v12_0_0/pablo-hw-chain-info.o \
		ischain/is-v12_0_0/is-vendor-metadata.o

fimc-is-$(CONFIG_PABLO_V12_1_0) += ischain/is-v12_0_0/setup-is.o \
		ischain/is-v12_0_0/setup-is-sensor.o \
		ischain/is-v12_0_0/is-hw-pwr.o \
		ischain/is-v12_0_0/is-hw-chain.o \
		ischain/is-v12_0_0/is-hw-dvfs.o \
		ischain/is-v12_0_0/is-subdev-cstat.o \
		ischain/is-v12_0_0/is-subdev-byrp.o \
		ischain/is-v12_0_0/is-subdev-rgbp.o \
		ischain/is-v12_0_0/is-subdev-mcs.o \
		ischain/is-v12_0_0/is-subdev-mcsp.o \
		ischain/is-v12_0_0/is-subdev-yuvp.o \
		ischain/is-v12_0_0/is-subdev-shrp.o \
		ischain/is-v12_0_0/is-subdev-mcfp.o \
		ischain/is-v12_0_0/is-subdev-lme.o \
		ischain/is-v12_0_0/is-subdev-sensor.o \
		ischain/is-v12_0_0/is-votf.o \
		ischain/is-v12_0_0/pablo-hw-chain-info.o \
		ischain/is-v12_0_0/is-vendor-metadata.o

fimc-is-$(CONFIG_PABLO_V12_20_0) += ischain/is-v12_20_0/setup-is.o \
		ischain/is-v12_20_0/setup-is-sensor.o \
		ischain/is-v12_20_0/is-hw-pwr.o \
		ischain/is-v12_20_0/is-hw-chain.o \
		ischain/is-v12_20_0/is-hw-dvfs.o \
		ischain/is-v12_20_0/is-subdev-cstat.o \
		ischain/is-v12_20_0/is-subdev-byrp.o \
		ischain/is-v12_20_0/is-subdev-rgbp.o \
		ischain/is-v12_20_0/is-subdev-mcs.o \
		ischain/is-v12_20_0/is-subdev-mcsp.o \
		ischain/is-v12_20_0/is-subdev-yuvp.o \
		ischain/is-v12_20_0/is-subdev-mcfp.o \
		ischain/is-v12_20_0/is-subdev-lme.o \
		ischain/is-v12_20_0/is-subdev-sensor.o \
		ischain/is-v12_20_0/is-votf.o \
		ischain/is-v12_20_0/pablo-hw-chain-info.o \
		ischain/is-v12_20_0/is-vendor-metadata.o


fimc-is-$(CONFIG_PABLO_V13_0_0) += ischain/is-v13_0_0/setup-is.o \
		ischain/is-v13_0_0/setup-is-sensor.o \
		ischain/is-v13_0_0/is-hw-pwr.o \
		ischain/is-v13_0_0/is-hw-chain.o \
		ischain/is-v13_0_0/is-hw-dvfs.o \
		ischain/is-v13_0_0/is-subdev-byrp.o \
		ischain/is-v13_0_0/is-subdev-rgbp.o \
		ischain/is-v13_0_0/is-subdev-mcs.o \
		ischain/is-v13_0_0/is-subdev-mcsp.o \
		ischain/is-v13_0_0/is-subdev-mtnr.o \
		ischain/is-v13_0_0/is-subdev-msnr.o \
		ischain/is-v13_0_0/is-subdev-yuvp.o \
		ischain/is-v13_0_0/is-subdev-yuvsc.o \
		ischain/is-v13_0_0/is-subdev-mlsc.o \
		ischain/is-v13_0_0/is-subdev-sensor.o \
		ischain/is-v13_0_0/is-votf.o \
		ischain/is-v13_0_0/pablo-hw-chain-info.o \
		ischain/is-v13_0_0/is-vendor-metadata.o

fimc-is-$(CONFIG_PABLO_V13_20_0) += ischain/is-v13_20_0/setup-is.o \
		ischain/is-v13_20_0/setup-is-sensor.o \
		ischain/is-v13_20_0/is-hw-pwr.o \
		ischain/is-v13_20_0/is-hw-chain.o \
		ischain/is-v13_20_0/is-hw-dvfs.o \
		ischain/is-v13_20_0/is-subdev-cstat.o \
		ischain/is-v13_20_0/is-subdev-byrp.o \
		ischain/is-v13_20_0/is-subdev-rgbp.o \
		ischain/is-v13_20_0/is-subdev-mcs.o \
		ischain/is-v13_20_0/is-subdev-mcsp.o \
		ischain/is-v13_20_0/is-subdev-yuvp.o \
		ischain/is-v13_20_0/is-subdev-mcfp.o \
		ischain/is-v13_20_0/is-subdev-lme.o \
		ischain/is-v13_20_0/is-subdev-sensor.o \
		ischain/is-v13_20_0/is-votf.o \
		ischain/is-v13_20_0/pablo-hw-chain-info.o \
		ischain/is-v13_20_0/is-vendor-metadata.o

fimc-is-$(CONFIG_PABLO_V14_0_0) += ischain/is-v14_0_0/setup-is.o \
		ischain/is-v14_0_0/setup-is-sensor.o \
		ischain/is-v14_0_0/is-hw-pwr.o \
		ischain/is-v14_0_0/is-hw-chain.o \
		ischain/is-v14_0_0/is-hw-dvfs.o \
		ischain/is-v14_0_0/is-subdev-byrp.o \
		ischain/is-v14_0_0/is-subdev-rgbp.o \
		ischain/is-v14_0_0/is-subdev-mcs.o \
		ischain/is-v14_0_0/is-subdev-mcsp.o \
		ischain/is-v14_0_0/is-subdev-mtnr.o \
		ischain/is-v14_0_0/is-subdev-msnr.o \
		ischain/is-v14_0_0/is-subdev-yuvp.o \
		ischain/is-v14_0_0/is-subdev-yuvsc.o \
		ischain/is-v14_0_0/is-subdev-mlsc.o \
		ischain/is-v14_0_0/is-subdev-sensor.o \
		ischain/is-v14_0_0/is-subdev-paf.o \
		ischain/is-v14_0_0/is-votf.o \
		ischain/is-v14_0_0/pablo-hw-chain-info.o \
		ischain/is-v14_0_0/is-vendor-metadata.o

fimc-is-$(CONFIG_PABLO_V14_20_0) += ischain/is-v14_20_0/setup-is.o \
		ischain/is-v14_20_0/setup-is-sensor.o \
		ischain/is-v14_20_0/is-hw-pwr.o \
		ischain/is-v14_20_0/is-hw-chain.o \
		ischain/is-v14_20_0/is-hw-dvfs.o \
		ischain/is-v14_20_0/is-subdev-cstat.o \
		ischain/is-v14_20_0/is-subdev-byrp.o \
		ischain/is-v14_20_0/is-subdev-rgbp.o \
		ischain/is-v14_20_0/is-subdev-mcs.o \
		ischain/is-v14_20_0/is-subdev-mcsp.o \
		ischain/is-v14_20_0/is-subdev-yuvp.o \
		ischain/is-v14_20_0/is-subdev-mcfp.o \
		ischain/is-v14_20_0/is-subdev-lme.o \
		ischain/is-v14_20_0/is-subdev-sensor.o \
		ischain/is-v14_20_0/is-subdev-paf.o \
		ischain/is-v14_20_0/is-votf.o \
		ischain/is-v14_20_0/pablo-hw-chain-info.o \
		ischain/is-v14_20_0/is-vendor-metadata.o

fimc-is-$(CONFIG_PABLO_V14_30_0) += ischain/is-v14_30_0/setup-is.o \
		ischain/is-v14_30_0/setup-is-sensor.o \
		ischain/is-v14_30_0/is-hw-pwr.o \
		ischain/is-v14_30_0/is-hw-chain.o \
		ischain/is-v14_30_0/is-hw-dvfs.o \
		ischain/is-v14_30_0/is-subdev-ipp.o \
		ischain/is-v14_30_0/is-subdev-isp.o \
		ischain/is-v14_30_0/is-subdev-mcs.o \
		ischain/is-v14_30_0/is-subdev-sensor.o \
		ischain/is-v14_30_0/pablo-hw-chain-info.o\
		ischain/is-v14_30_0/is-vendor-metadata.o\
#		ischain/is-v14_30_0/is-votf.o \

fimc-is-$(CONFIG_PABLO_V15_0_0) += ischain/is-v15_0_0/setup-is.o \
		ischain/is-v15_0_0/setup-is-sensor.o \
		ischain/is-v15_0_0/is-hw-pwr.o \
		ischain/is-v15_0_0/is-hw-chain.o \
		ischain/is-v15_0_0/is-hw-dvfs.o \
		ischain/is-v15_0_0/is-subdev-byrp.o \
		ischain/is-v15_0_0/is-subdev-rgbp.o \
		ischain/is-v15_0_0/is-subdev-mcs.o \
		ischain/is-v15_0_0/is-subdev-mcsp.o \
		ischain/is-v15_0_0/is-subdev-mtnr.o \
		ischain/is-v15_0_0/is-subdev-msnr.o \
		ischain/is-v15_0_0/is-subdev-yuvp.o \
		ischain/is-v15_0_0/is-subdev-yuvsc.o \
		ischain/is-v15_0_0/is-subdev-mlsc.o \
		ischain/is-v15_0_0/is-subdev-sensor.o \
		ischain/is-v15_0_0/is-subdev-paf.o \
		ischain/is-v15_0_0/is-votf.o \
		ischain/is-v15_0_0/pablo-hw-chain-info.o \
		ischain/is-v15_0_0/is-vendor-metadata.o

# sensor/csi
fimc-is-$(CONFIG_CSIS_V1_2) += csi/is-hw-csi-v1_2.o \
				csi/is-hw-phy.o
fimc-is-$(CONFIG_CSIS_V5_3) += csi/is-hw-csi-v5_3.o \
				csi/is-hw-phy.o
fimc-is-$(CONFIG_CSIS_V5_4) += csi/is-hw-csi-v5_4.o \
				csi/is-hw-phy.o
fimc-is-$(CONFIG_CSIS_V5_4_3) += csi/is-hw-csi-v5_4_3.o \
				csi/is-hw-phy.o
fimc-is-$(CONFIG_CSIS_V5_4_8) += csi/is-hw-csi-v8_0.o \
				csi/is-hw-phy.o
fimc-is-$(CONFIG_CSIS_V8_0) += csi/is-hw-csi-v8_0.o \
				csi/is-hw-phy.o
fimc-is-$(CONFIG_CSIS_V8_1) += csi/is-hw-csi-v8_1.o \
				csi/is-hw-phy.o
fimc-is-$(CONFIG_CSIS_V5_20) += csi/is-hw-csi-v5_20.o \
				csi/is-hw-phy.o
fimc-is-$(CONFIG_CSIS_V6_0) += csi/is-hw-csi-v6_0.o \
				csi/is-hw-phy.o
fimc-is-$(CONFIG_CSIS_V15_0) += csi/pablo-hw-csi-v15_0.o \
				csi/is-hw-phy.o

# sensor/module_framework
fimc-is-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP)	+= sensor/is-helper-i2c.o \
						   sensor/is-helper-i3c.o \
						   sensor/module_framework/is-interface-sensor.o \
						   sensor/module_framework/is-interface-actuator.o \
						   sensor/module_framework/is-control-sensor.o \
						   sensor/module_framework/is-control-actuator.o \
						   sensor/module_framework/is-device-sensor-peri.o \
						   sensor/module_framework/modules/is-device-module-base.o \
						   sensor/module_framework/cis/is-cis.o

# for zebu
fimc-is-$(CONFIG_CAMERA_CIS_ZEBU_OBJ)		+= sensor/module_framework/modules/is-device-module-zebu.o

# vendor
fimc-is-$(CONFIG_CAMERA_VENDOR_DEFAULT) += vendor/default/is-vendor.o \
				    vendor/default/is-sysfs.o \
				    vendor/default/is-vendor-mipi.o

ccflags-$(CONFIG_VIDEO_EXYNOS_PABLO_ISP) := -DDYNAMIC_DEBUG_MODULE

FULL_CAM_PATH=$(srctree)/$(src)/..

subdir-ccflags-y := -I$(FULL_CAM_PATH)/camera
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/include
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/lib
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/interface
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/byrp
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/common
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/csis_top
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/cstat
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/dlfe
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/dns
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/ictrl
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/ipp
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/itp
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/lme
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/mcfp
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/mcsc
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/mlsc
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/msnr
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/mtnr
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/orbmch
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/pdp
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/rgbp
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/shrp
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/vra
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/yuvp
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/api/yuvsc
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/hardware/include
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/vendor
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/sensor/module_framework
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/sensor/module_framework/cis
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/icpu/include
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/debug
subdir-ccflags-$(CONFIG_PABLO_V11_0_0) += -I$(FULL_CAM_PATH)/camera/ischain/is-v11_0_0
subdir-ccflags-$(CONFIG_PABLO_V11_20_0) += -I$(FULL_CAM_PATH)/camera/ischain/is-v11_20_0
subdir-ccflags-$(CONFIG_PABLO_V11_30_0) += -I$(FULL_CAM_PATH)/camera/ischain/is-v11_30_0
subdir-ccflags-$(CONFIG_PABLO_V12_0_0) += -I$(FULL_CAM_PATH)/camera/ischain/is-v12_0_0
subdir-ccflags-$(CONFIG_PABLO_V12_1_0) += -I$(FULL_CAM_PATH)/camera/ischain/is-v12_0_0
subdir-ccflags-$(CONFIG_PABLO_V12_20_0) += -I$(FULL_CAM_PATH)/camera/ischain/is-v12_20_0
subdir-ccflags-$(CONFIG_PABLO_V13_0_0) += -I$(FULL_CAM_PATH)/camera/ischain/is-v13_0_0
subdir-ccflags-$(CONFIG_PABLO_V13_20_0) += -I$(FULL_CAM_PATH)/camera/ischain/is-v13_20_0
subdir-ccflags-$(CONFIG_PABLO_V14_0_0) += -I$(FULL_CAM_PATH)/camera/ischain/is-v14_0_0
subdir-ccflags-$(CONFIG_PABLO_V14_20_0) += -I$(FULL_CAM_PATH)/camera/ischain/is-v14_20_0
subdir-ccflags-$(CONFIG_PABLO_V14_30_0) += -I$(FULL_CAM_PATH)/camera/ischain/is-v14_30_0
subdir-ccflags-$(CONFIG_PABLO_V11_0_0) += -I$(FULL_CAM_PATH)/camera/include/v11_0_0
subdir-ccflags-$(CONFIG_PABLO_V11_20_0) += -I$(FULL_CAM_PATH)/camera/include/v11_20_0
subdir-ccflags-$(CONFIG_PABLO_V11_30_0) += -I$(FULL_CAM_PATH)/camera/include/v11_30_0
subdir-ccflags-$(CONFIG_PABLO_V12_0_0) += -I$(FULL_CAM_PATH)/camera/include/v12_0_0
subdir-ccflags-$(CONFIG_PABLO_V12_1_0) += -I$(FULL_CAM_PATH)/camera/include/v12_0_0
subdir-ccflags-$(CONFIG_PABLO_V12_20_0) += -I$(FULL_CAM_PATH)/camera/include/v12_20_0
subdir-ccflags-$(CONFIG_PABLO_V13_0_0) += -I$(FULL_CAM_PATH)/camera/include/v13_0_0
subdir-ccflags-$(CONFIG_PABLO_V13_20_0) += -I$(FULL_CAM_PATH)/camera/include/v13_20_0
subdir-ccflags-$(CONFIG_PABLO_V14_0_0) += -I$(FULL_CAM_PATH)/camera/include/v14_0_0
subdir-ccflags-$(CONFIG_PABLO_V14_20_0) += -I$(FULL_CAM_PATH)/camera/include/v14_20_0
subdir-ccflags-$(CONFIG_PABLO_V14_30_0) += -I$(FULL_CAM_PATH)/camera/include/v14_30_0
subdir-ccflags-$(CONFIG_PABLO_V15_0_0) += -I$(FULL_CAM_PATH)/camera/ischain/is-v15_0_0
subdir-ccflags-$(CONFIG_PABLO_V15_0_0) += -I$(FULL_CAM_PATH)/camera/include/v15_0_0

#testing
subdir-ccflags-y += -I$(FULL_CAM_PATH)/camera/testing/include

# For using vendor specific code, please rename default to xxx.
subdir-ccflags-$(CONFIG_CAMERA_VENDOR_DEFAULT) += -I$(FULL_CAM_PATH)/camera/vendor/default

ccflags-y := -DDYNAMIC_DEBUG_MODULE
