/*
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */

#ifndef __CHUB_H__
#define __CHUB_H__

#include "main.h"
#include "log.h"
#include "wakelock.h"
#include <soc/samsung/exynos/nanohub.h>
#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
#include <soc/samsung/exynos/exynos-s2mpu.h>
#endif

#define REMAPPER_MAX		0x2
#define REMAPPER_WINDOW_MAX 0x10
#define REMAPPER_CHUB_INDEX 0

#ifndef BOOTARGS_OFFSET
#define BOOTARGS_OFFSET		0x200
#endif

#define MAX_PHYSENSOR_NUM (10)
#define MAX_SENSOR_NAME (24)
#define MAX_SENSOR_VENDOR_NAME (8)

#define MAX_CHUB_NOTI	10

#define SENSOR_VARIATION 10

struct sensor_info {
	uint8_t sensortype;
	uint8_t senstype;
	uint8_t chipid;
	char vendorname[MAX_SENSOR_VENDOR_NAME];
	char name[MAX_SENSOR_NAME];
};

struct sensor_map {
	char magic[16];
	int index;
	struct sensor_info sinfo[MAX_PHYSENSOR_NUM];
};

struct sensor_map_pack {
	char magic[15];
	uint8_t num_os;
	struct sensor_map sensormap;
};

struct chub_bootargs {
	char magic[16];
	u32 ipc_version;
	u32 bl_start;
	u32 bl_end;
	u32 code_start;
	u32 code_end;
	u32 ipc_start;
	u32 ipc_end;
	u32 cipc_init_map;
	u32 ram_start;
	u32 ram_end;
	u32 dump_start;
	u32 dump_end;
	u32 chubclk;
	u16 bootmode;
	u16 runtimelog;
	/* LOCAL_POWERGATE */
	u32 psp;
	u32 msp;
	u32 ctrl;
	/* boot time parameter for Alive MCT */
	u64 boottime;
	u32 logbuf_num;
	u32 cipc_start_offset;
	u32 fw_ver;
	/* ipc_v2 */
	u32 ipc_ap_rx_offset;
	u32 ipc_ap_tx_offset;
	u32 ipc_log_offset;
	u32 sensor_map_offset;
	u32 ipc_debug_offset;
};

struct contexthub_notifi_info {
	bool inUse;
	struct contexthub_notifier_block *nb;
};


struct barac_value {
	unsigned int offset;
	unsigned int ctrl;
	unsigned int base_addr;
	unsigned int end_addr;
	unsigned int remap_addr;
};

struct baaw_value {
	unsigned int offset;
	unsigned int start_addr;
	unsigned int end_addr;
	unsigned int remap_addr;
	unsigned int enable;
};

struct remapper {
	const char *name;
	void __iomem *addr;
	unsigned int size;
	union {
		struct baaw_value	baaw[REMAPPER_WINDOW_MAX];
		struct barac_value	barac[REMAPPER_WINDOW_MAX];
	};
};

struct chub_iomem {
	void __iomem *sram;
	void __iomem *mailbox;
	void __iomem *chub_dumpgpr;
	void __iomem *chub_out;
	void *dram;
	resource_size_t sram_size;
	phys_addr_t dram_size;
	phys_addr_t sram_phys;
	phys_addr_t dram_phys;
	struct remapper chub_remapper[REMAPPER_MAX];
};

struct chub_notifier {
	struct notifier_block panic;
	struct notifier_block itmon;
    struct contexthub_notifier_block chub;
#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
	struct s2mpu_notifier_block s2mpu_nb;
#endif
};

enum chub_status {
	CHUB_ST_NO_POWER,
	CHUB_ST_POWER_ON,
};

struct chub_atomic {
	atomic_t chub_status;
};

enum chub_remapper {
	CHUB_REMAPPER_NONE,
	CHUB_REMAPPER_BAAW,
	CHUB_REMAPPER_BARAC,
	CHUB_REMAPPER_BARAC_V2,
};

struct chub_requirement {
	bool smc;
	bool mct;
	bool multi_os;
	u32 memlogger_dump;
	u32 num_os;
	u32 remapper;
	u32 remapper_dram_start_addr;
};

struct contexthub_symbol_addr {
	unsigned int base;
	unsigned int size;
	unsigned int offset;
	unsigned int length;
};

struct contexthub_symbol_table {
	unsigned int size;
	unsigned int count;
	unsigned int name_offset;
	unsigned int reserved;
	struct contexthub_symbol_addr symbol[];
};

struct contexthub_event {
	atomic_t flag;
	wait_queue_head_t wq;
};

enum RESET_REASON {
	RESET_UNKNOWN,
	RESET_USER,
	RESET_COMMS,
	RESET_ITMON,
	RESET_S2MPU,
	RESET_MULTI_OS,
	RESET_CHUB_WDT,
	RESET_CHUB_HARDFAULT,
	RESET_CHUB_ASSERT_FAIL,
	RESET_C2A_IPC_ERROR,
	RESET_A2C_IPC_ERROR,
	RESET_MAX,
};

extern const char* reset_reason_str[RESET_MAX];

struct contexthub_debug {
	struct work_struct debug_work;
	struct wake_lock wakelock_reset;
	atomic_t reason;
	atomic_t reset_ctrl;
	atomic_t force_wdt;
	atomic_t force_wdt_cfsr;
	unsigned int reset_cnt[RESET_MAX];
};

struct contexthub_irq {
    int wdt_irq;
};

struct nanohub_ipc_data {
	struct nanohub_data data;
	struct platform_device *device;
	struct chub_iomem iomem;
	struct chub_log log;
	struct chub_notifier notifier;
	struct chub_requirement requirement;
	struct contexthub_debug debug;
	struct contexthub_symbol_table *symbol_table;
	struct contexthub_event chub_alive;
	struct chub_atomic atomic;
	struct contexthub_irq irq;
};

void contexthub_set_os_num(uint8_t num);
uint8_t contexthub_get_os_num(void);
int contexthub_notifier_call(struct nanohub_ipc_data *ipc_data, enum CHUB_STATE state);
int contexthub_alive_check(struct device *dev);
int contexthub_get_sensortype(struct device *dev, char *buf);
int contexthub_hw_reset(struct device *dev, unsigned int reason);
int contexthub_boot_prepare(struct platform_device *pdev);
int contexthub_poweron(struct device *dev);
int contexthub_power_reset(struct platform_device *pdev);
void ipc_callback(void *cookie, void *buf, uint32_t len);
void nanohub_ipc_comms_init(struct nanohub_ipc_data *ipc_data);
int contexthub_imgloader_init(struct nanohub_ipc_data *ipc_data);
int nanohub_ipc_write(void *data, uint8_t *tx, int length, int timeout);

#endif
