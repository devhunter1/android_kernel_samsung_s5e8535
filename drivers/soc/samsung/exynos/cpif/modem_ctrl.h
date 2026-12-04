/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (C) 2019 Samsung Electronics.
 *
 */

#ifndef __MODEM_CTRL_H__
#define __MODEM_CTRL_H__

#define MIF_INIT_TIMEOUT	(15 * HZ)

#if IS_ENABLED(CONFIG_SEC_MODEM_S5100) || IS_ENABLED(CONFIG_SEC_MODEM_S5400) || IS_ENABLED(CONFIG_SEC_MODEM_S5410)
struct msi_reg_type {
	u32 msi_data;
	u32 msi_check;
	u32 err_report;
	u32 reserved;
	u32 boot_stage;
	u32 img_addr_lo;
	u32 img_addr_hi;
	u32 img_size;
};

#if IS_ENABLED(CONFIG_SEC_MODEM_S5400) || IS_ENABLED(CONFIG_SEC_MODEM_S5410)
enum boot_stage_bit {
	BOOT_STAGE_ROM_BIT,
	BOOT_STAGE_PCI_LINKUP_START_BIT,
	BOOT_STAGE_PCI_LTSSM_DISABLE_BIT,
	BOOT_STAGE_PCI_PHY_INIT_DONE_BIT,
	BOOT_STAGE_PCI_DBI_DONE_BIT,
	BOOT_STAGE_PCI_MSI_START_BIT,
	BOOT_STAGE_PCI_WAIT_DOORBELL_BIT,
	BOOT_STAGE_DOWNLOAD_PBL_BIT,
	BOOT_STAGE_DOWNLOAD_PSP_BL1_DONE_BIT,
	BOOT_STAGE_DOWNLOAD_HOST_BL1_DONE_BIT,
	BOOT_STAGE_DOWNLOAD_HOST_BL1B_DONE_BIT,
	BOOT_STAGE_DOWNLOAD_PBL_DONE_BIT,
	BOOT_STAGE_BL1_WAIT_DOORBELL_BIT,
	BOOT_STAGE_BL1_DOWNLOAD_DONE_BIT,
	RESERVED_BIT,
	/* Not documented but the it is the last stage */
#if  IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	BOOT_STAGE_START_BIT,
#endif
	BOOT_STAGE_DONE_BIT,
};
#else
enum boot_stage_bit {
	BOOT_STAGE_ROM_BIT,
	BOOT_STAGE_PCI_LINKUP_START_BIT,
	BOOT_STAGE_PCI_PHY_INIT_DONE_BIT,
	BOOT_STAGE_PCI_DBI_DONE_BIT,
	BOOT_STAGE_PCI_LTSSM_DISABLE_BIT,
	BOOT_STAGE_PCI_LTSSM_ENABLE_BIT,
	BOOT_STAGE_PCI_MSI_START_BIT,
	BOOT_STAGE_PCI_WAIT_DOORBELL_BIT,
	BOOT_STAGE_DOWNLOAD_PBL_BIT,
	BOOT_STAGE_DOWNLOAD_PBL_DONE_BIT,
	BOOT_STAGE_SECURITY_START_BIT,
	BOOT_STAGE_CHECK_BL1_ID_BIT,
	BOOT_STAGE_JUMP_BL1_BIT,
	/* Not documented but the it is the last stage */
	BOOT_STAGE_DONE_BIT,
};
#endif

#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
enum secure_boot_stage {
	/* secure channel */
	SECURE_BOOT_STAGE_CP_CUSTOS_BOOT_DONE = 0xC000,
	SECURE_BOOT_STAGE_AP_READY,
	SECURE_BOOT_STAGE_CP_SEND_MSG = 0xC010,
	SECURE_BOOT_STAGE_AP_RECEIVE_MSG,
	SECURE_BOOT_STAGE_CP_RESULT = 0xC020,
	SECURE_BOOT_STAGE_AP_RESULT,
	/* key provisioning */
	SECURE_BOOT_STAGE_KEY_CP_REQ = 0xC030,
	SECURE_BOOT_STAGE_KEY_AP_REQ_RESP,
	SECURE_BOOT_STAGE_KEY_AP_ALREADY_PROVISIONED,
	SECURE_BOOT_STAGE_KEY_CP_CHECKSUM = 0xC040,
	SECURE_BOOT_STAGE_KEY_AP_SEND_MSG,
	SECURE_BOOT_STAGE_KEY_CP_RESULT = 0xC050,
	SECURE_BOOT_STAGE_KEY_AP_RESULT,
	SECURE_BOOT_STAGE_AP_ERR = 0xCFFF,
};
/* Secure Chennel CMD */
#define CUSTOS_SC_CMD_REQUEST 0x1
#define CUSTOS_SC_CMD_BINDING 0x2
#define CUSTOS_SC_CMD_RELEASE 0x3
/* Key Provider CMD */
#define CUSTOS_SC_KP_CMD_CHECK_KEY_PROVISIONING 0x11
#define CUSTOS_SC_KP_CMD_CHECK_KEY_PROVISIONING_POST 0x12
#define CUSTOS_SC_KP_CMD_EXECUTE_KEY_PROVISIONING 0x13
#define CUSTOS_SC_KP_CMD_EXECUTE_KEY_PROVISIONING_POST 0x14
/* Key Subscriber CMD */
#define CUSTOS_SC_KS_CMD_CHECK_KEY_PROVISIONING 0x21
#define CUSTOS_SC_KS_CMD_EXECUTE_KEY_PROVISIONING 0x22
/* Status */
#define CUSTOS_SC_STATUS_REQUEST 0x33
#define CUSTOS_SC_STATUS_TERMINATION_OK 0xF0
#define CUSTOS_SC_STATUS_TERMINATION_ERROR 0xF1
/* Error Detail */
#define CUSTOS_OTP_IS_NOT_EMPTY 0xCAFECAFE
#define CUSTOS_KEY_PROVISIONING_IS_NOT_ALLOWED 0x1307
#define CUSTOS_KEY_PROVISIONING_IS_NOT_ALLOWED2 0x1308
#endif

/* Every bits of boot_stage_bit are filled */
#define BOOT_STAGE_DONE_MASK	(BIT(BOOT_STAGE_DONE_BIT + 1) - 1)
#if IS_ENABLED(CONFIG_SEC_MODEM_S5400) || IS_ENABLED(CONFIG_SEC_MODEM_S5410)
#define BOOT_STAGE_BL1_DOWNLOAD_DONE_MASK      (BIT(BOOT_STAGE_BL1_DOWNLOAD_DONE_BIT + 1) - 1)
#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
#define BOOT_STAGE_START_MASK      (BIT(BOOT_STAGE_START_BIT + 1) - 1)
#endif
#endif

/* WDTRESET fields of the RST_STAT register */
#define WDTRESET_MASK	0x1FFE0000

/* CP state update check address (CSDN)*/
#define CPSTATE_DONE_OFFSET	0x74
#define CPSTATE_DONE_MAGIC	0x4353444E

/* PCIe Lane Margin Testmode (PLMT) */
#define PCIE_LANE_MARGIN_TEST 	0x504C4D54
#endif

void modem_ctrl_set_kerneltime(struct modem_ctl *mc);
int modem_ctrl_check_offset_data(struct modem_ctl *mc);
void change_modem_state(struct modem_ctl *mc, enum modem_state state);
int send_panic_to_cp_notifier(struct notifier_block *nb, unsigned long action,
			      void *nb_data);
int modem_force_crash_exit(struct modem_ctl *mc);

#if IS_ENABLED(CONFIG_SEC_MODEM_S5100) || IS_ENABLED(CONFIG_SEC_MODEM_S5400) || IS_ENABLED(CONFIG_SEC_MODEM_S5410)

void s5100_send_dump_noti(struct modem_ctl *mc);
int s5100_poweron_pcie(struct modem_ctl *mc, enum cp_bin_state cp_state);
int s5100_try_gpio_cp_wakeup(struct modem_ctl *mc);
void s5100_set_pcie_irq_affinity(struct modem_ctl *mc);
int s5100_set_outbound_atu(struct modem_ctl *mc, struct cp_btl *btl,
			   loff_t *pos, u32 map_size);
/* Main PMIC */
extern bool main_pmic_chk_info(const uint32_t sub_no);
extern int main_pmic_read_reg(uint32_t sub_no, uint16_t base_addr, uint8_t reg, uint8_t *dest);
extern int main_pmic_update_reg(uint32_t sub_no, uint16_t base_addr, uint8_t reg, uint8_t val, uint8_t mask);
/* Sub PMIC */
extern bool sub_pmic_chk_info(const uint32_t sub_no);
extern int sub_pmic_read_reg(uint32_t sub_no, uint16_t base_addr, uint8_t reg, uint8_t *dest);
extern int sub_pmic_update_reg(uint32_t sub_no, uint16_t base_addr, uint8_t reg, uint8_t val, uint8_t mask);
/* Extra PMIC */
extern bool ext_pmic_chk_info(const uint32_t ext_no);
extern int ext_pmic_read_reg(uint32_t ext_no, uint16_t base_addr, uint8_t reg, uint8_t *dest);
extern int ext_pmic_update_reg(uint32_t ext_no, uint16_t base_addr, uint8_t reg, uint8_t val, uint8_t mask);
/* Rf PMIC */
extern bool rf_pmic_chk_info(const uint32_t sub_no);
extern int rf_pmic_read_reg(uint32_t sub_no, uint16_t base_addr, uint8_t reg, uint8_t *dest);
extern int rf_pmic_update_reg(uint32_t sub_no, uint16_t base_addr, uint8_t reg, uint8_t val, uint8_t mask);
#endif

#endif /* __MODEM_CTRL_H__ */
