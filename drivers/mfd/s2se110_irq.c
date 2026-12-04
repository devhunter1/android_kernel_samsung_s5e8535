/*
 * s2se110-irq.c - Interrupt controller support for S2SE110
 *
 * Copyright (C) 2024 Samsung Electronics Co.Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 *
*/

#include <linux/err.h>
#include <linux/irq.h>
#include <linux/interrupt.h>
#include <linux/of_irq.h>
#include <linux/gpio.h>
#include <linux/pmic/s2se110-mfd.h>
#include <linux/input.h>

static const uint8_t s2se110_mask_reg[] = {
	[S2SE110_PMIC_INT1] = S2SE110_PM1_INT1M,
	[S2SE110_PMIC_INT2] = S2SE110_PM1_INT2M,
	[S2SE110_PMIC_INT3] = S2SE110_PM1_INT3M,
	[S2SE110_PMIC_INT4] = S2SE110_PM1_INT4M,
};

static int s2se110_get_base_addr(struct s2se110_dev *s2se110,
			enum s2se110_irq_source src)
{
	switch (src) {
	case S2SE110_PMIC_INT1 ... S2SE110_PMIC_INT4:
		return s2se110->pm1;
	default:
		return -EINVAL;
	}
}

struct s2se110_irq_data {
	int mask;
	enum s2se110_irq_source group;
};

#define DECLARE_IRQ(idx, _group, _mask)		\
	[(idx)] = { .group = (_group), .mask = (_mask) }

static const struct s2se110_irq_data s2se110_irqs[] = {
	DECLARE_IRQ(S2SE110_PMIC_IRQ_SYS_LDO_OK_F_INT1,		S2SE110_PMIC_INT1, 1 << 0),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_SPMI_LDO_OK_F_INT1,	S2SE110_PMIC_INT1, 1 << 1),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_INT120C_INT1,		S2SE110_PMIC_INT1, 1 << 2),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_INT140C_INT1,		S2SE110_PMIC_INT1, 1 << 3),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_TSD_INT1,			S2SE110_PMIC_INT1, 1 << 4),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_WTSR_INT1,			S2SE110_PMIC_INT1, 1 << 5),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_WRSTB_INT1,		S2SE110_PMIC_INT1, 1 << 6),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_TX_TRAN_FAIL_INT1,		S2SE110_PMIC_INT1, 1 << 7),

	DECLARE_IRQ(S2SE110_PMIC_IRQ_OI_B1_INT2,		S2SE110_PMIC_INT2, 1 << 0),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_OI_B2_INT2,		S2SE110_PMIC_INT2, 1 << 1),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_OI_B3_INT2,		S2SE110_PMIC_INT2, 1 << 2),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_OI_B4_INT2,		S2SE110_PMIC_INT2, 1 << 3),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_OVP_INT2,			S2SE110_PMIC_INT2, 1 << 7),

	DECLARE_IRQ(S2SE110_PMIC_IRQ_OCP_B1_INT3,		S2SE110_PMIC_INT3, 1 << 0),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_OCP_B2_INT3,		S2SE110_PMIC_INT3, 1 << 1),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_OCP_B3_INT3,		S2SE110_PMIC_INT3, 1 << 2),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_OCP_B4_INT3,		S2SE110_PMIC_INT3, 1 << 3),

	DECLARE_IRQ(S2SE110_PMIC_IRQ_PWRONF_INT4,		S2SE110_PMIC_INT4, 1 << 0),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_PWRONR_INT4,		S2SE110_PMIC_INT4, 1 << 1),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_GPIO_LVL_OK_F_INT4,	S2SE110_PMIC_INT4, 1 << 2),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_CHECKSUM_INT4,		S2SE110_PMIC_INT4, 1 << 3),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_PARITY_ERR_DATA_INT4,	S2SE110_PMIC_INT4, 1 << 4),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_PARITY_ERR_ADDR_L_INT4,	S2SE110_PMIC_INT4, 1 << 5),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_PARITY_ERR_ADDR_H_INT4,	S2SE110_PMIC_INT4, 1 << 6),
	DECLARE_IRQ(S2SE110_PMIC_IRQ_PARITY_ERR_CMD_INT4,	S2SE110_PMIC_INT4, 1 << 7),
};

static void s2se110_irq_lock(struct irq_data *data)
{
	struct s2se110_dev *s2se110 = irq_get_chip_data(data->irq);

	mutex_lock(&s2se110->irq_lock);
}

static void s2se110_irq_sync_unlock(struct irq_data *data)
{
	struct s2se110_dev *s2se110 = irq_get_chip_data(data->irq);

	mutex_unlock(&s2se110->irq_lock);
}

static const inline struct s2se110_irq_data *
irq_to_s2se110_irq(struct s2se110_dev *s2se110, int irq)
{
	return &s2se110_irqs[irq - s2se110->sdev->irq_base];
}

static inline void s2se110_set_irq_mask(struct irq_data *data, bool mask,
					const char *func_name)
{
	struct s2se110_dev *s2se110 = irq_get_chip_data(data->irq);
	const struct s2se110_irq_data *irq_data = irq_to_s2se110_irq(s2se110, data->irq);
	uint8_t mask_reg = 0;
	int base_addr = 0;

	if (irq_data->group >= S2SE110_IRQ_GROUP_NR) {
		dev_err(s2se110->dev, "%s: irq_data groups exceeded (group num: %d)\n",
				func_name, irq_data->group);
		return;
	}

	if (mask)
		s2se110->irq_masks_cur[irq_data->group] |= irq_data->mask;
	else
		s2se110->irq_masks_cur[irq_data->group] &= ~irq_data->mask;

	mask_reg = s2se110_mask_reg[irq_data->group];
	base_addr = s2se110_get_base_addr(s2se110, irq_data->group);
	if (base_addr < 0) {
		dev_err(s2se110->dev, "%s: base_addr(%#02x) is out of expected range\n",
				func_name, base_addr);
		return;
	}

	s2p_write_reg(s2se110->sdev, base_addr, mask_reg, s2se110->irq_masks_cur[irq_data->group]);
}

static void s2se110_irq_mask(struct irq_data *data)
{
	s2se110_set_irq_mask(data, true, __func__);
}

static void s2se110_irq_unmask(struct irq_data *data)
{
	s2se110_set_irq_mask(data, false, __func__);
}

static struct irq_chip s2se110_irq_chip = {
	.name			= MFD_DEV_NAME,
	.irq_bus_lock		= s2se110_irq_lock,
	.irq_bus_sync_unlock	= s2se110_irq_sync_unlock,
	.irq_mask		= s2se110_irq_mask,
	.irq_unmask		= s2se110_irq_unmask,
};

static void s2se110_report_irq(struct s2se110_dev *s2se110)
{
	uint32_t i = 0;

	/* Apply masking */
	for (i = 0; i < S2SE110_IRQ_GROUP_NR; i++)
		s2se110->irq_reg[i] &= ~s2se110->irq_masks_cur[i];

	/* Report */
	for (i = 0; i < S2SE110_IRQ_NR; i++)
		if (s2se110->irq_reg[s2se110_irqs[i].group] & s2se110_irqs[i].mask)
			handle_nested_irq(s2se110->sdev->irq_base + i);
}

static int s2se110_check_irq(const uint8_t *vgi_src, const int device_type)
{
	switch (device_type) {
	case TYPE_S2SE110_1:
		if (!(vgi_src[1] & S2SE110_VGI1_IRQ_EXTRA1))
			return -EPERM;
		break;
	case TYPE_S2SE110_2:
		if (!(vgi_src[2] & S2SE110_VGI2_IRQ_EXTRA2))
			return -EPERM;
		break;
	default:
		pr_err("%s: device_type(%d) error\n", __func__, device_type);
		return -EINVAL;
	}

	return 0;
}

static int s2se110_enable_irq(struct s2se110_dev *s2se110, const bool en)
{
	return s2p_update_reg(s2se110->sdev, S2SE110_COM_ADDR, S2SE110_COM_TX_MASK,
				(en) ? 0 : 0x1, 0x1);
}

static int s2se110_irq_handler(struct device *dev, uint8_t *vgi_src)
{
	struct s2se110_dev *s2se110 = dev_get_drvdata(dev);
	uint8_t *irq_reg = NULL;
	int ret = 0;

	if (!vgi_src || !s2se110)
		return -ENODEV;

	ret = s2se110_check_irq(vgi_src, s2se110->sdev->device_type);
	if (ret == -EINVAL)
		return ret;
	else if (ret == -EPERM)
		return 0;

	irq_reg = s2se110->irq_reg;

	ret = s2se110_enable_irq(s2se110, false);
	if (ret)
		return ret;

	ret = s2p_bulk_read(s2se110->sdev, s2se110->pm1, S2SE110_PM1_INT1,
			S2SE110_IRQ_GROUP_NR, &irq_reg[S2SE110_PMIC_INT1]);
	if (ret) {
		dev_err(dev, "[EXT%d_PMIC] %s: Failed to read pmic interrupt: %d\n",
				s2se110->sdev->device_type + 1, __func__, ret);
		return ret;
	}

	ret = s2se110_enable_irq(s2se110, true);
	if (ret)
		return ret;

	dev_info(dev, "[EXT%d_PMIC] %s: %#hhx %#hhx %#hhx %#hhx\n",
			s2se110->sdev->device_type + 1, __func__,
			irq_reg[0], irq_reg[1], irq_reg[2], irq_reg[3]);

	s2se110_report_irq(s2se110);

	return 0;
}

static void s2se110_mask_interrupt(struct s2se110_dev *s2se110)
{
	uint32_t i = 0;

	/* Mask individual interrupt sources */
	for (i = 0; i < S2SE110_IRQ_GROUP_NR; i++) {
		int base_addr = 0;

		s2se110->irq_masks_cur[i] = 0xFF;

		base_addr = s2se110_get_base_addr(s2se110, i);
		if (base_addr == -EINVAL)
			continue;

		s2p_write_reg(s2se110->sdev, base_addr, s2se110_mask_reg[i], 0xFF);
	}
}

static void s2se110_register_genirq(struct s2se110_dev *s2se110, const int irq_base)
{
	uint32_t i = 0;

	for (i = 0; i < S2SE110_IRQ_NR; i++) {
		uint32_t cur_irq = i + irq_base;

		irq_set_chip_data(cur_irq, s2se110);
		irq_set_chip_and_handler(cur_irq, &s2se110_irq_chip, handle_level_irq);
		irq_set_nested_thread(cur_irq, true);
#if IS_ENABLED(CONFIG_ARM)
		set_irq_flags(cur_irq, IRQF_VALID);
#else
		irq_set_noprobe(cur_irq);
#endif
	}
}

enum s2se110_irq_type {
	S2SE110_OCP,
	S2SE110_OI,
	S2SE110_TEMP,
	S2SE110_OVP,
	S2SE110_IRQ_TYPE_CNT,
};

static int s2se110_set_regulator_interrupt(struct s2se110_dev *s2se110, const uint32_t irq_base)
{
	struct s2p_dev *sdev = s2se110->sdev;
	struct device *dev = sdev->dev;
	struct s2p_irq_info *pmic_irq = NULL;
	struct s2p_irq_info *pm_irq_info = NULL;
	const char int_type_name[S2SE110_IRQ_TYPE_CNT][10] = { "OCP", "OI", "TEMP", "OVP" };
	const int int_type_count[S2SE110_IRQ_TYPE_CNT] = { S2SE110_BUCK_MAX, S2SE110_BUCK_MAX,
							S2SE110_TEMP_MAX , S2SE110_OVP_MAX };
	const char temp_int_type[S2SE110_TEMP_MAX][10] = { "120C", "140C" };
	struct s2p_pmic_irq_list *irq_list = NULL;
	uint32_t i = 0;
	int ret = 0, dev_type = sdev->device_type;

	if (!irq_base) {
		dev_err(dev, "%s: Failed to get irq base: %u\n", __func__, irq_base);
		return -ENODEV;
	}

	dev_info(dev, "[EXT%d PMIC] %s: start, irq_base: %u\n", dev_type + 1, __func__, irq_base);

	pm_irq_info = devm_kzalloc(dev, S2SE110_IRQ_TYPE_CNT * sizeof(struct s2p_irq_info), GFP_KERNEL);
	if (!pm_irq_info)
		return -ENOMEM;

	for (i = 0; i < S2SE110_IRQ_TYPE_CNT; i++) {
		strcpy(pm_irq_info[i].name, int_type_name[i]);
		pm_irq_info[i].count = int_type_count[i];
	}

	ret = s2p_allocate_pmic_irq(dev, pm_irq_info, S2SE110_IRQ_TYPE_CNT);
	if (ret < 0)
		return ret;

	ret = s2p_create_irq_notifier_wq(dev, pm_irq_info, S2SE110_IRQ_TYPE_CNT, MFD_DEV_NAME, sdev->device_type + 1);
	if (ret < 0)
		return ret;

	irq_list = devm_kzalloc(dev, sizeof(struct s2p_pmic_irq_list), GFP_KERNEL);
	if (!irq_list)
		return -ENOMEM;

	irq_list->irq_type_cnt = S2SE110_IRQ_TYPE_CNT;
	irq_list->irqs = pm_irq_info;
	sdev->irq_list = irq_list;

	/* BUCK1E ~ 4E OCP ineterrupt */
	pmic_irq = &pm_irq_info[S2SE110_OCP];
	for (i = 0; i < pmic_irq->count; i++) {
		pmic_irq->irq_id[i] = irq_base + S2SE110_PMIC_IRQ_OCP_B1_INT3 + i;
		pmic_irq->irq_type[i] = S2P_OCP;

		/* Dynamic allocation for device name */
		snprintf(pmic_irq->irq_name[i], sizeof(pmic_irq->irq_name[i]) - 1,
				"BUCK%dE%d_%s_IRQ%d@%s", i + 1, dev_type + 1, pmic_irq->name,
				pmic_irq->irq_id[i], dev_name(dev));
		snprintf(pmic_irq->irq_noti_name[i], sizeof(pmic_irq->irq_noti_name[i]) - 1,
				"BUCK%dE%d_%s_IRQ", i + 1, dev_type + 1, pmic_irq->name);

		ret = devm_request_threaded_irq(dev, pmic_irq->irq_id[i], NULL,
						s2p_handle_regulator_irq, 0,
						pmic_irq->irq_name[i], pmic_irq);
		if (ret < 0) {
			dev_err(dev, "Failed to request %s: %d, errono: %d\n",
				pmic_irq->irq_name[i], pmic_irq->irq_id[i], ret);
			goto err;
		}
	}

	/* BUCK1E ~ 4E OI interrupt */
	pmic_irq = &pm_irq_info[S2SE110_OI];
	for (i = 0; i < pmic_irq->count; i++) {
		pmic_irq->irq_id[i] = irq_base + S2SE110_PMIC_IRQ_OI_B1_INT2 + i;
		pmic_irq->irq_type[i] = S2P_OI;

		/* Dynamic allocation for device name */
		snprintf(pmic_irq->irq_name[i], sizeof(pmic_irq->irq_name[i]) - 1,
				"BUCK%dE%d_%s_IRQ%d@%s", i + 1, dev_type + 1, pmic_irq->name,
				pmic_irq->irq_id[i], dev_name(dev));
		snprintf(pmic_irq->irq_noti_name[i], sizeof(pmic_irq->irq_noti_name[i]) - 1,
				"BUCK%dE%d_%s_IRQ", i + 1, dev_type + 1, pmic_irq->name);

		ret = devm_request_threaded_irq(dev, pmic_irq->irq_id[i], NULL,
						s2p_handle_regulator_irq, 0,
						pmic_irq->irq_name[i], pmic_irq);
		if (ret < 0) {
			dev_err(dev, "Failed to request %s: %d, errono: %d\n",
				pmic_irq->irq_name[i], pmic_irq->irq_id[i], ret);
			goto err;
		}
	}

	/* Thermal interrupt */
	pmic_irq = &pm_irq_info[S2SE110_TEMP];
	for (i = 0; i < pmic_irq->count; i++) {
		pmic_irq->irq_id[i] = irq_base + S2SE110_PMIC_IRQ_INT120C_INT1 + i;
		pmic_irq->irq_type[i] = S2P_TEMP;

		/* Dynamic allocation for device name */
		snprintf(pmic_irq->irq_name[i], sizeof(pmic_irq->irq_name[i]) - 1,
			"%s_E%d_%s_IRQ%d@%s", temp_int_type[i], dev_type + 1, pmic_irq->name,
				pmic_irq->irq_id[i], dev_name(dev));
		snprintf(pmic_irq->irq_noti_name[i], sizeof(pmic_irq->irq_noti_name[i]) - 1,
			"%s_E%d_%s_IRQ", temp_int_type[i], dev_type + 1, pmic_irq->name);

		ret = devm_request_threaded_irq(dev, pmic_irq->irq_id[i], NULL,
						s2p_handle_regulator_irq, 0,
						pmic_irq->irq_name[i], pmic_irq);
		if (ret < 0) {
			dev_err(dev, "Failed to request %s: %d, errono: %d\n",
				pmic_irq->irq_name[i], pmic_irq->irq_id[i], ret);
			goto err;
		}
	}

	/* OVP interrupt */
	pmic_irq = &pm_irq_info[S2SE110_OVP];
	for (i = 0; i < pmic_irq->count; i++) {
		pmic_irq->irq_id[i] = irq_base + S2SE110_PMIC_IRQ_OVP_INT2 + i;
		pmic_irq->irq_type[i] = S2P_OVP;

		/* Dynamic allocation for device name */
		snprintf(pmic_irq->irq_name[i], sizeof(pmic_irq->irq_name[i]) - 1,
			"%s_E%d_IRQ%d@%s", pmic_irq->name, dev_type + 1, pmic_irq->irq_id[i],
			dev_name(dev));
		snprintf(pmic_irq->irq_noti_name[i], sizeof(pmic_irq->irq_noti_name[i]) - 1,
			"%s_E%d_IRQ", pmic_irq->name, dev_type + 1);

		ret = devm_request_threaded_irq(dev, pmic_irq->irq_id[i], NULL,
						s2p_handle_regulator_irq, 0,
						pmic_irq->irq_name[i], pmic_irq);
		if (ret < 0) {
			dev_err(dev, "Failed to request %s: %d, errono: %d\n",
				pmic_irq->irq_name[i], pmic_irq->irq_id[i], ret);
			goto err;
		}
	}

	return 0;

err:
	s2p_destroy_irq_list_mutex(sdev->irq_list);
#if IS_ENABLED(CONFIG_DRV_SAMSUNG_PMIC)
	s2p_destroy_workqueue(sdev->irq_list->irqs, sdev->irq_list->irq_type_cnt);
#endif /* CONFIG_DRV_SAMSUNG_PMIC */

	return ret;
}

#define DECLARE_OI(_base, _reg, _val) {.base = (_base), .reg = (_reg), .val = (_val) }
static const struct s2p_reg_data s2se110_oi_ocp[] = {
	/* BUCK 1~6, SR1S, OCL,OI function enable, OI power down,OVP disable */
	/* OI detection time window : 300us, OI comp. output count : 50 times */
	DECLARE_OI(S2SE110_BUCK_ADDR, S2SE110_BUCK_BUCK1_OCP, 0xCC),
	DECLARE_OI(S2SE110_BUCK_ADDR, S2SE110_BUCK_BUCK2_OCP, 0xCC),
	DECLARE_OI(S2SE110_BUCK_ADDR, S2SE110_BUCK_BUCK3_OCP, 0xCC),
	DECLARE_OI(S2SE110_BUCK_ADDR, S2SE110_BUCK_BUCK4_OCP, 0xCC),
};

static int s2se110_set_buck_oi_ocp(struct s2se110_dev *s2se110)
{
	int ret = 0;
	struct s2p_dev *sdev = s2se110->sdev;

	ret = s2p_set_registers(sdev, s2se110_oi_ocp, ARRAY_SIZE(s2se110_oi_ocp));
	if (ret < 0) {
		dev_err(sdev->dev, "%s: fail(%d)\n", __func__, ret);
		return ret;
	}

	return ret;
}

int s2se110_irq_init(struct s2se110_dev *s2se110)
{
	struct s2p_dev *sdev = s2se110->sdev;
	const int irq_base = sdev->irq_base;
	int ret = 0;

	if (!irq_base) {
		dev_err(s2se110->dev, "[EXT%d_PMIC] %s: No interrupt base specified\n",
					sdev->device_type + 1, __func__);
		return 0;
	}

	mutex_init(&s2se110->irq_lock);

	s2se110_mask_interrupt(s2se110);
	s2se110_register_genirq(s2se110, irq_base);

	s2p_register_irq_handler(s2se110->dev, s2se110_irq_handler);

	ret = s2se110_set_regulator_interrupt(s2se110, irq_base);
	if (ret < 0) {
		dev_err(sdev->dev, "%s: set regulator interrupt fail\n", __func__);
		return ret;
	}

	ret = s2se110_set_buck_oi_ocp(s2se110);
	if (ret < 0) {
		dev_err(sdev->dev, "%s: s2se110_set_buck_oi_ocp fail\n", __func__);
		goto err_irq_info;
	}
#if IS_ENABLED(CONFIG_DRV_SAMSUNG_PMIC)
	ret = s2p_create_irq_sysfs(sdev, MFD_DEV_NAME, sdev->device_type + 1);
	if (ret < 0) {
		dev_err(sdev->dev, "%s: fail to create sysfs\n", __func__);
		goto err_irq_info;
	}
#endif
	return 0;

err_irq_info:
	s2p_destroy_irq_list_mutex(sdev->irq_list);

	return ret;
}
EXPORT_SYMBOL_GPL(s2se110_irq_init);
