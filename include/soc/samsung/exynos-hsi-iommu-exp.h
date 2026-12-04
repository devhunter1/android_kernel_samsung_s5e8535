/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * PCIe Exynos IOMMU driver header file
 *
 * Copyright (C) 2021 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 */

#ifndef _EXYNOS_PCIE_IOMMU_EXP_H_
#define _EXYNOS_PCIE_IOMMU_EXP_H_

#include <linux/types.h>
#include <linux/iommu.h>

#if IS_ENABLED(CONFIG_EXYNOS_HSI_IOMMU)
int hsi_sysmmu_map(struct iommu_domain *dom, unsigned long iova, phys_addr_t paddr, size_t size,
		   int prot);
size_t hsi_sysmmu_unmap(struct iommu_domain *dom, unsigned long iova, size_t size);
void hsi_sysmmu_enable(struct iommu_domain *dom);
void hsi_sysmmu_disable(struct iommu_domain *dom);
int hsi_sysmmu_add_fault_handler(struct iommu_domain *dom, struct notifier_block *hsi_sysmmu_nb);
struct iommu_domain *hsi_sysmmu_get_domain_for_dev(struct device *dev, int vid);
struct iommu_domain *hsi_sysmmu_get_domain_for_port(const char *port_name, int vid);
void hsi_sysmmu_set_use_iocc(struct iommu_domain *dom);
#else
static void __maybe_unused hsi_sysmmu_enable(struct iommu_domain *dom)
{
	pr_err("PCIe SysMMU is NOT Enabled!!!\n");
}
static void __maybe_unused hsi_sysmmu_disable(struct iommu_domain *dom)
{
	pr_err("PCIe SysMMU is NOT Enabled!!!\n");
}
static size_t __maybe_unused hsi_sysmmu_map(struct iommu_domain *dom, unsigned long iova,
		phys_addr_t paddr, size_t size, int prot)
{
	pr_err("PCIe SysMMU is NOT Enabled!!!\n");

	return -ENODEV;
}
static size_t __maybe_unused hsi_sysmmu_unmap(struct iommu_domain *dom, unsigned long iova, size_t size)
{
	pr_err("PCIe SysMMU is NOT Enabled!!!\n");

	return -ENODEV;
}

static int __maybe_unused hsi_sysmmu_add_fault_handler(struct iommu_domain *dom, struct notifier_block *hsi_sysmmu_nb)
{
	pr_err("PCIe SysMMU is NOT Enabled!!!\n");

	return -ENODEV;
}

static __maybe_unused struct iommu_domain *hsi_sysmmu_get_domain_for_dev(struct device *dev, int vid)
{
	pr_err("PCIe SysMMU is NOT Enabled!!!\n");

	return NULL;
}

static __maybe_unused struct iommu_domain *hsi_sysmmu_get_domain_for_port(const char *port_name, int vid)
{
	pr_err("PCIe SysMMU is NOT Enabled!!!\n");

	return NULL;
}

static void __maybe_unused hsi_sysmmu_set_use_iocc(struct iommu_domain *dom)
{
	pr_err("PCIe SysMMU is NOT Enabled!!!\n");

}
#endif
#endif /* _EXYNOS_PCIE_IOMMU_EXP_H_ */
