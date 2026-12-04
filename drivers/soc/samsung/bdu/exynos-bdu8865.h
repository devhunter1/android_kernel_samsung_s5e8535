#ifndef __EXYNOS_BDU_8865_H_
#define __EXYNOS_BDU_8865_H_

#define CNT_SFR_BASE         		0x1A0F0000
#define ALL_SFR_BASE			0x10000000
#define TREX_CORE_BASE			0x104C0000
#define SCI_BASE_ENUM           	0x18900000
#define BDU_ETF_BASE            	0x04011000
#define BDU_ETR_BASE            	0x04014000
#define BDU_BASE                	0x04010000
#define TREX_BUS0_BASE          	0x16480000  //Nocl1A
#define TREX_BUS2_BASE          	0x16630000  //Bus 2 = Nocl1B
#define TREX_BUS3_BASE          	0x13A10000  //Bus 3 = TREX_P_NOCL0
#define TREX_BUS_CORE_BASE      	0x13A00000
#define PMU_ALIVE_BASE          	0x11860000
#define SYSREG_BUS0_BASE        	0x16420000
#define SYSREG_BUS1_BASE        	0x18C00000  //Trace CPU Glue
#define CMU_NOCL1B_BASE         	0x16600000
#define CMU_NOCL1A_BASE         	0x16400000
#define CMU_NOCL0_BASE          	0x13800000
#define CMU_DSU_BASE            	0x18C70000  //CMU_DSU as BUS1 base

/******************** Bus related config ********************/

#define TREX_DEBUG_TRACE_CFG		(0x1400)
#define TRACE_CFG_SEL_NODE_LSB		(17)
#define TRACE_CFG_BIT_POS_LSB		(16)
#define TRACE_CFG_SEL_NODE_MSB		(25)
#define TRACE_CFG_BIT_POS_MSB		(24)
#define TRACE_CFG_SEL_NODE_VAL		(0x09)
#define TRACE_CFG_SEL_SOURCE		(8)
#define TRACE_CFG_TRACE_MODE		(4)
#define TRACE_CFG_TRACE_EN   	        (0)

#define CMU_QCH_CONFIG_NOCL0            (0x31B4)
#define CMU_QCH_CONFIG_NOCL1A           (0x30D4)
#define CMU_QCH_CONFIG_NOCL1B           (0x30C0)
#define CMU_QCH_CONFIG_P_NOCL0          (0x31DC)
#define CMU_QCH_CONFIG_BDU              (0x3008)
#define CMU_DSU_QCH_CON                 (0x3004)
#define QCH_CON_QCH_EN                  (0)
#define QCH_CON_CLK_REQ                 (1)
#define QCH_CON_IGNORE_FORCE_PM_EN      (2)

#define QCH_CON_DISABLE_TREX_QCH        (1 << QCH_CON_CLK_REQ)
#define QCH_CON_ENABLE_TREX_QCH         (1 << QCH_CON_CLK_REQ | 1 << QCH_CON_QCH_EN)

#define SYSREG_CPUCL0_EN                (0x448)

#define BDU_MUX_NOCL0                   (0x55)              //BDU_MUX_BUS_BUS
#define BDU_MUX_NOCL1A                  (0x66)              //BDU_MUX_BUS1_BUS1
#define BDU_MUX_CPU_GLUE                (0x77)              //BDU_MUX_BUS2_BUS2
#define BDU_MUX_TREX_D_CAM              (0x21)              //SMC1_SMC0
#define BDU_MUX_TREX_P_NOCL0            (0x43)              //SMC3_SMC2

#endif
