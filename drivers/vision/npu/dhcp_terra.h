/*
 * This file is generated from XML
 */

#ifndef DHCP_TERRA_H_
#define DHCP_TERRA_H_

typedef struct dhcp_prof_info {
    unsigned int PROFILE_MAX_ITER;
    unsigned int PROFILE_SIZE;
    unsigned int PROFILE_IOVA;
} dhcp_prof_info;

typedef struct dhcp_ivp_info {
    unsigned int PM_ADDR;
    unsigned int PM_SIZE;
    unsigned int DM_ADDR;
    unsigned int DM_SIZE;
} dhcp_ivp_info;

typedef struct rm_reg_dhcp_t {
    unsigned int DRIVER_SYNC_VERSION;
    unsigned int FIRMWARE_SYNC_VERSION;
    unsigned int CHIP_REV;
    unsigned int DNC_PWR_CTRL;
    unsigned int SECURE_BOOT;
    unsigned int RECOVERY_DISABLE;
    struct dhcp_ivp_info IVP_INFO;
    unsigned int PDCL_MBOX_ADDR;
    unsigned int PDCL_MBOX_RESULT;
    unsigned int DL_TABLE_ADDR;
    unsigned int PROF_MODE;
    struct dhcp_prof_info PROF_MAIN[32];
    struct dhcp_prof_info PROF_INFO[32];
    unsigned int IMB_INIT_INFO[4];
    unsigned int DUMP_MODE;
    unsigned int DUMP_START_ADDR;
    unsigned int DUMP_END_ADDR;
    unsigned int DVFS_TABLE_ADDR;
    unsigned int NPU_THERMAL;
    unsigned int CIDLE;
    unsigned int STM_ENABLE;
    unsigned int DUMP_DEBUG_PC;
    unsigned int FORCE_SUSPEND_READY;
    unsigned int FORCE_SUSPEND_REQUEST;
    unsigned char ERR_MSG[256];
} rm_reg_dhcp_t;

typedef union dnc_dhcp_sec_boot {
    unsigned int value;
} dnc_dhcp_sec_boot;

typedef union dnc_dhcp_pwr_ctl {
    unsigned int value;
    struct {
        unsigned short dsp_pm;
        unsigned short npu_pm;
    };
} dnc_dhcp_pwr_ctl;

typedef union dnc_dhcp_core_ctl {
    unsigned int value;
    struct {
        unsigned char npu_cores_nr;
        unsigned char npu_active_bm;
        unsigned char dsp_cores_nr;
        unsigned char dsp_active_bm;
    };
} dnc_dhcp_core_ctl;

enum secure_type {
    non_secure = 0,
    secure = 1,
};


#endif /* DHCP_TERRA_H_ */
