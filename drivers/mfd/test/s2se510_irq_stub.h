#include <linux/interrupt.h>
#include <linux/pmic/s2p.h>
#include <linux/pmic/pmic_class.h>

int s2p_write_reg(struct s2p_dev *sdev, uint16_t base_addr, uint8_t reg, uint8_t value);
int s2p_register_irq_handler(struct device *dev, void *handler);
int s2p_allocate_pmic_irq(struct device *dev, struct s2p_irq_info *pm_irq_info, const uint32_t type_size);
int s2p_create_irq_notifier_wq(struct device *dev, struct s2p_irq_info *pm_irq_info,
		const uint32_t type_size, const char *mfd_dev_name, const uint32_t dev_id);
irqreturn_t s2p_handle_regulator_irq(int irq, void *data);
int s2p_set_registers(struct s2p_dev *sdev,
		const struct s2p_reg_data *reg_info,
		unsigned int reg_count);
int s2p_create_irq_sysfs(struct s2p_dev *sdev, const char *mfd_dev_name, const uint32_t dev_id);
void s2p_destroy_irq_list_mutex(struct s2p_pmic_irq_list *irq_list);
void s2p_destroy_workqueue(struct s2p_irq_info *pm_irq_info, const uint32_t type_size);
int s2p_update_reg(struct s2p_dev *sdev, uint16_t base_addr, uint8_t reg, uint8_t val, uint8_t mask);
int s2p_bulk_read(struct s2p_dev *sdev, uint16_t base_addr, uint8_t reg, int count, uint8_t *buf);

int s2p_init(struct device *dev, struct s2p_dev *sdev);
int exynos_esca_read_reg(struct device_node *esca_mfd_node, u8 channel,
				u16 type, u8 reg, u8 *dest);
int exynos_esca_bulk_read(struct device_node *esca_mfd_node, u8 channel,
				u16 type, u8 reg, int count, u8 *buf);
int exynos_esca_write_reg(struct device_node *esca_mfd_node, u8 channel,
				u16 type, u8 reg, u8 value);
int exynos_esca_bulk_write(struct device_node *esca_mfd_node, u8 channel,
				u16 type, u8 reg, int count, u8 *buf);
int exynos_esca_update_reg(struct device_node *esca_mfd_node, u8 channel,
				u16 type, u8 reg, u8 value, u8 mask);
int exynos_acpm_read_reg(struct device_node *acpm_mfd_node, u8 channel,
				u16 type, u8 reg, u8 *dest);
int exynos_acpm_bulk_read(struct device_node *acpm_mfd_node, u8 channel,
				u16 type, u8 reg, int count, u8 *buf);
int exynos_acpm_write_reg(struct device_node *acpm_mfd_node, u8 channel,
				u16 type, u8 reg, u8 value);
int exynos_acpm_bulk_write(struct device_node *acpm_mfd_node, u8 channel,
				u16 type, u8 reg, int count, u8 *buf);
int exynos_acpm_update_reg(struct device_node *acpm_mfd_node, u8 channel,
				u16 type, u8 reg, u8 value, u8 mask);

int s2p_read_reg(struct s2p_dev *sdev, uint16_t base_addr, uint8_t reg, uint8_t *dest);
void s2p_remove_irq_sysfs_entries(struct device *sysfs_dev);
void s2p_remove(struct s2p_dev *sdev);
