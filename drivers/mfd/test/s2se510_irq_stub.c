#include "s2se510_irq_stub.h"

int s2p_write_reg(struct s2p_dev *sdev, uint16_t base_addr, uint8_t reg, uint8_t value) {return 0;}
int s2p_register_irq_handler(struct device *dev, void *handler) {return 0;}
int s2p_allocate_pmic_irq(struct device *dev, struct s2p_irq_info *pm_irq_info, const uint32_t type_size)
{
	uint32_t i = 0;

	if (!dev || !pm_irq_info)
		return -ENODEV;

	for (i = 0; i < type_size; i++) {
		pm_irq_info[i].irq_id = devm_kzalloc(dev,
				pm_irq_info[i].count * sizeof(uint32_t), GFP_KERNEL);
		if (!pm_irq_info[i].irq_id)
			return -ENOMEM;

		pm_irq_info[i].irq_cnt = devm_kzalloc(dev,
				pm_irq_info[i].count * sizeof(uint32_t), GFP_KERNEL);
		if (!pm_irq_info[i].irq_cnt)
			return -ENOMEM;

		pm_irq_info[i].irq_name = devm_kzalloc(dev,
				pm_irq_info[i].count * sizeof(char [S2P_NAME_MAX]), GFP_KERNEL);
		if (!pm_irq_info[i].irq_name)
			return -ENOMEM;

		pm_irq_info[i].irq_noti_name = devm_kzalloc(dev,
				pm_irq_info[i].count * sizeof(char [S2P_NAME_MAX]), GFP_KERNEL);
		if (!pm_irq_info[i].irq_noti_name)
			return -ENOMEM;

		pm_irq_info[i].irq_type = devm_kzalloc(dev,
				pm_irq_info[i].count * sizeof(enum s2p_irq_type), GFP_KERNEL);
		if (!pm_irq_info[i].irq_type)
			return -ENOMEM;
	}

	for (i = 0; i < type_size; i++)
		mutex_init(&pm_irq_info[i].lock);

	return 0;
}

int s2p_create_irq_notifier_wq(struct device *dev, struct s2p_irq_info *pm_irq_info,
		const uint32_t type_size, const char *mfd_dev_name, const uint32_t dev_id)
{
				uint32_t i = 0, cnt = 0;
	char device_name[S2P_NAME_MAX]= {0, };

	for (i = 0; i < type_size; i++) {
		cnt = snprintf(device_name, S2P_NAME_MAX - 1, "%s", mfd_dev_name);
		if (dev_id)
			cnt += snprintf(device_name + cnt, S2P_NAME_MAX - 1, "-%d", dev_id);
		snprintf(device_name + cnt, S2P_NAME_MAX - 1, "-[%d]", i);

		pm_irq_info[i].notifier_wqueue = create_singlethread_workqueue(device_name);
		if (!pm_irq_info[i].notifier_wqueue) {
			pr_err("%s: failed to create notifier work_queue\n", __func__);
			return -ESRCH;
		}
		// INIT_DELAYED_WORK(&pm_irq_info[i].notifier_work, s2p_notifier_work);
	}

	return 0;
}

irqreturn_t s2p_handle_regulator_irq(int irq, void *data) {return IRQ_HANDLED;}
int s2p_set_registers(struct s2p_dev *sdev,
		const struct s2p_reg_data *reg_info,
		unsigned int reg_count) {return 0;}
int s2p_create_irq_sysfs(struct s2p_dev *sdev, const char *mfd_dev_name, const uint32_t dev_id) {return 0;}
void s2p_destroy_irq_list_mutex(struct s2p_pmic_irq_list *irq_list) {}
void s2p_destroy_workqueue(struct s2p_irq_info *pm_irq_info, const uint32_t type_size) {}
int s2p_update_reg(struct s2p_dev *sdev, uint16_t base_addr, uint8_t reg, uint8_t val, uint8_t mask) {return 0;}
int s2p_bulk_read(struct s2p_dev *sdev, uint16_t base_addr, uint8_t reg, int count, uint8_t *buf) {return 0;}

static int of_s2p_core_parse_dt(struct device *dev, struct s2p_platform_data *pdata)
{
	struct device_node *np = dev->of_node;
	int ret = 0;
	uint32_t val = 0;

	if (!np)
		return -EINVAL;

	pdata->bus_node = np;

	// ret = of_property_read_u32(np, "s2p,wakeup", &val);
	// if (ret)
	// 	return ret;
	pdata->wakeup = !!val;

	// ret = of_property_read_u32(np, "sid", &val);
	// if (ret)
	// 	return ret;
	pdata->sid = val;

	return ret;
}

int s2p_init(struct device *dev, struct s2p_dev *sdev)
{
	struct s2p_platform_data *pdata = NULL;
	struct s2p_pmic_rev *rev_id = NULL;
	int ret = 0;

	dev_info(dev, "[PMIC] %s: start\n", __func__);

	pdata = devm_kzalloc(dev, sizeof(struct s2p_platform_data), GFP_KERNEL);
	if (!pdata)
		return -ENOMEM;

	rev_id = devm_kzalloc(dev, sizeof(struct s2p_pmic_rev), GFP_KERNEL);
	if (!rev_id)
		return -ENOMEM;

	ret = of_s2p_core_parse_dt(dev, pdata);
	if (ret < 0) {
		dev_err(dev, "Failed to get device of_node\n");
		return ret;
	}
	dev->platform_data = pdata;

	pdata->irq_base = devm_irq_alloc_descs_from(dev, 0, sdev->irq_base_count, -1);
	if (pdata->irq_base < 0) {
		dev_err(dev, "%s: devm_irq_alloc_descs Fail! (%d)\n", __func__, pdata->irq_base);
		return -EINVAL;
	}

	sdev->dev = dev;
	sdev->pdata = pdata;
	sdev->rev_id = rev_id;
	sdev->wakeup = pdata->wakeup;
	sdev->sid = pdata->sid;
	sdev->irq_base = pdata->irq_base;
	sdev->bus_node = pdata->bus_node;
	spin_lock_init(&sdev->bus_lock);

	ret = device_init_wakeup(dev, sdev->wakeup);
	if (ret < 0) {
		dev_err(dev, "%s: device_init_wakeup fail(%d)\n", __func__, ret);
		return ret;
	}

	dev_info(dev, "[PMIC] %s: end\n", __func__);

	return ret;
}

int exynos_esca_read_reg(struct device_node *esca_mfd_node, u8 channel,
				u16 type, u8 reg, u8 *dest){return 0;}
int exynos_esca_bulk_read(struct device_node *esca_mfd_node, u8 channel,
				u16 type, u8 reg, int count, u8 *buf){return 0;}
int exynos_esca_write_reg(struct device_node *esca_mfd_node, u8 channel,
				u16 type, u8 reg, u8 value){return 0;}
int exynos_esca_bulk_write(struct device_node *esca_mfd_node, u8 channel,
				u16 type, u8 reg, int count, u8 *buf){return 0;}
int exynos_esca_update_reg(struct device_node *esca_mfd_node, u8 channel,
				u16 type, u8 reg, u8 value, u8 mask){return 0;}

int exynos_acpm_read_reg(struct device_node *acpm_mfd_node, u8 channel,
				u16 type, u8 reg, u8 *dest){return 0;}
int exynos_acpm_bulk_read(struct device_node *acpm_mfd_node, u8 channel,
				u16 type, u8 reg, int count, u8 *buf){return 0;}
int exynos_acpm_write_reg(struct device_node *acpm_mfd_node, u8 channel,
				u16 type, u8 reg, u8 value){return 0;}
int exynos_acpm_bulk_write(struct device_node *acpm_mfd_node, u8 channel,
				u16 type, u8 reg, int count, u8 *buf){return 0;}
int exynos_acpm_update_reg(struct device_node *acpm_mfd_node, u8 channel,
				u16 type, u8 reg, u8 value, u8 mask){return 0;}

int s2p_read_reg(struct s2p_dev *sdev, uint16_t base_addr, uint8_t reg, uint8_t *dest){return 0;}
void s2p_remove_irq_sysfs_entries(struct device *sysfs_dev){}
void s2p_remove(struct s2p_dev *sdev){}
