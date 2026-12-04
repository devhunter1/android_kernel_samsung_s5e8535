#include <soc/samsung/exynos-pd.h>

/* LH Group 0 */
#define LH_INTC0_IEN_SET				(0x0288)
#define LH_INTC0_IEN_CLR				(0x028C)
#define LH_INTC0_IPEND					(0x0290)
#define LH_INTC0_IPRIO_IPEND				(0x0294)
#define LH_INTC0_IPRIORIY(x)				(0x0298 + 4*(x))
#define LH_INTC0_IPRIO_SECURE_PEND			(0x02A8)
#define LH_INTC0_IPRIO_NONSECURE_PEND			(0x02AC)
/* LH Group 1 */
#define LH_INTC1_IEN_SET				(0x02B8)
#define LH_INTC1_IEN_CLR				(0x02BC)
#define LH_INTC1_IPEND					(0x02C0)
#define LH_INTC1_IPRIO_IPEND				(0x02C4)
#define LH_INTC1_IPRIORITY(x)				(0x02C8 + 4*(x))
#define LH_INTC1_IPRIO_SECURE_PEND			(0x02D8)
#define LH_INTC1_IPRIO_NONSECURE_PEND			(0x02DC)

#define LH_INT_CLR					(0x0400)
#define LH_FAULT_INJECT					(0x0404)
#define LH_END_OF_REGS					(LH_FAULT_INJECT + 0x4)

#define MAX_GROUP_ID					(2)
#define MAX_PORT_ID					(32)

#define TREX_PARITY_SIZE				(0x10)
#define TREX_PARITY_CTRL				(0x0000)
#define TREX_PARITY_INTERRUPT				(0x0004)
#define TREX_PARITY_VECTOR_0				(0x0008)
#define TREX_PARITY_VECTOR_1				(0x000C)

struct ped_drv_data {
	struct lh_nodegroup *lh_group;
	struct extra_nodegroup *extra_group;
	int num_nodegroup;
	int num_extra_nodegroup;
	char **lh_aggregator_list;
	int num_aggregator_list;
};

struct ped_platdata {
	struct lh_nodegroup *lh_group;
	struct extra_nodegroup *extra_group;
	int num_nodegroup;
	int num_extra_nodegroup;
	char **lh_aggregator_list;
	int num_aggregator_list;
	bool probed;
};

struct ped_dev {
	struct device *dev;
	struct ped_platdata *pdata;
	u32 irq;
	spinlock_t ctrl_lock;
	bool suspend_state;
	struct memlog *log_desc;
	struct memlog_obj *log_err_obj;
	u64 accumulated_count;
	bool init_skip;
	bool monitoring_enabled;
};

struct ped_pd_status {
	struct notifier_block pd_nb;
	bool power_on;
	const char *name;
	raw_spinlock_t lock;
};

struct lh_nodegroup {
	char name[16];
	u64 phy_regs;
	int num_group0;
	int num_group1;
	u32 group0_mask;
	u32 group1_mask;
	u32 group0_ignore;
	u32 group1_ignore;
	u32 group0_sicd_mask;
	u32 group1_sicd_mask;
	bool pd_support;
	struct ped_pd_status pd_status;
	void __iomem *regs;
};

struct extra_nodegroup {
	char name[16];
	u64 phy_regs;
	u64 nr_vector;
	bool pd_support;
	struct ped_pd_status pd_status;
	void __iomem *regs;
};

#define PED_LOG_CNT	64
#define PED_GRP_POWER_OFF_MAGIC		(0xF0FFF0FF00000000ULL)

struct ped_log_data {
	u64 ts;
	char name[24];
	u64 grp;
	u64 result;
	u64 accumulated_count;
} __packed;

#if IS_ENABLED(CONFIG_SOC_S5E9955)

#define TREX_PARITY_BASE_OFFSET				(0xD000)

char* s5e9955_lh_aggregator_list[] = {
	"ALIVE", "AUD", "BYRP", "CHUBVTS", "CHUBVTS",
	"CMGP", "CPUCL0", "CSIS", "CSIS_ALIVE", "DLFE",
	"DNC", "DOF", "DPUB", "DPUF0", "DPUF1",
	"DSP", "G3D", "GNPU0", "GNPU1", "GNSS",
	"HSI0",	"HSI1", "ICPU", "LME", "M2M",
	"MCSC",	"MFC", "MFD", "MIF0", "MIF1",
	"MIF2", "MIF3",	"MLSC", "CPALV_BUS", "CPCPU_BUS",
	"MSNR", "MTNR", "NOCL0", "NOCL1", "NOCL2A",
	"NOCL2B", "NPUMEM_0", "NPUMEM_1", "PERIC0", "PERIC1",
	"PERIC2", "PERIS", "PSP", "RGBP", "SDMA",
	"SNPU0", "SNPU1", "UFD", "UFS", "UNPU",
	"YUVP", "TREX_G3D", "TREX_NOCL0", "TREX_NOCL1", "TREX_NOCL2A",
	"TREX_NOCL2B", "TREX_SDMA",
};

struct lh_nodegroup s5e9955_nodegroup_list[] = {
	{"ALIVE", 0x13910000, 32, 3, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"AUD", 0x13090000, 10, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_aud", }, NULL},
	{"BYRP", 0x23030000, 7, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_byrp", }, NULL},
	{"CHUBVTS", 0x14E90000, 12, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"CMGP", 0x150B0000, 3, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"CPUCL0", 0x2FEC0000, 32, 7, 0x1ff0, 0, 0, 0, 0xffffffff, 0x7f,
	 false, { .name = "no_pd", }, NULL},
	{"CSIS_ALIVE", 0x23830000, 3, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_aoccsis", }, NULL},
	{"CSIS", 0x23930000, 14, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_csis", }, NULL},
	//{"DLFE", 0x24050000, 5, 0, 0, 0, 0, 0, 0, 0,
	// true, { .name = "pd_dlfe", }, NULL},
	{"DNC", 0x212F0000, 31, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_dnc", }, NULL},
	{"DOF", 0x1F030000, 3, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_dof", }, NULL},
	{"DPUB", 0x1B0F0000, 24, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_dpub", }, NULL},
	{"DPUF0", 0x1B8F0000, 10, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_dpuf0", }, NULL},
	{"DPUF1", 0x1BAF0000, 5, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_dpuf1", }, NULL},
	{"DSP", 0x215C0000, 7, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_dsp", }, NULL},
	{"G3D", 0x22090000, 20, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_g3d", }, NULL},
	{"GNPU0", 0x216F0000, 21, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_gnpu0", }, NULL},
	{"GNPU1", 0x217F0000, 21, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_gnpu1", }, NULL},
	//{"GNSS", 0x171A0000, 2, 0, 0, 0, 0, 0, 0, 0,
	// false, { .name = "no_pd", }, NULL},
	{"HSI0", 0x18850000, 4, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_hsi0", }, NULL},
	{"HSI1", 0x190D0000, 7, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_hsi1", }, NULL},
	{"ICPU", 0x24850000, 9, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_icpu", }, NULL},
	{"LME", 0x1D0F0000, 5, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_lme", }, NULL},
	{"M2M", 0x1D920000, 12, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_m2m", }, NULL},
	{"MCSC", 0x258A0000, 8, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_mcsc", }, NULL},
	{"MFC", 0x1E100000, 14, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_mfc", }, NULL},
	{"MFD", 0x1E900000, 9, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_mfd", }, NULL},
	{"MIF0", 0x2D090000, 4, 0, 0x2, 0, 0, 0, 0xffff, 0,
	 false, { .name = "no_pd", }, NULL},
	{"MIF1", 0x2D290000, 4, 0, 0x2, 0, 0, 0, 0xffff, 0,
	 false, { .name = "no_pd", }, NULL},
	{"MIF2", 0x2D490000, 4, 0, 0x2, 0, 0, 0, 0xffff, 0,
	 false, { .name = "no_pd", }, NULL},
	{"MIF3", 0x2D690000, 4, 0, 0x2, 0, 0, 0, 0xffff, 0,
	 false, { .name = "no_pd", }, NULL},
	{"MLSC", 0x278F0000, 8, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_mlsc", }, NULL},
	{"MSNR", 0x26050000, 9, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_msnr", }, NULL},
	{"MTNR", 0x26830000, 8, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_mtnr", }, NULL},
	{"NOCL0", 0x2A3F0000, 30, 0, 0, 0, 0, 0, 0x3fffffff, 0,
	 false, { .name = "no_pd", }, NULL},
	{"NOCL1_0", 0x2B0D0000, 32, 32, 0, 0, 0, 0x4000, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"NOCL1_1", 0x2B190000, 26, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"NOCL2A_0", 0x2B880000, 32, 32, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"NOCL2A_1", 0x2B890000, 3, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"NOCL2B", 0x2C050000, 27, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"NPUMEM_0", 0x21A50000, 32, 32, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npumem", }, NULL},
	{"NPUMEM_1", 0x21A60000, 25, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npumem", }, NULL},
	{"PERIC0", 0x10960000, 2, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"PERIC1", 0x11140000, 2, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"PERIC2", 0x11840000, 3, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"PERIS", 0x100F0000, 5, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"PSP", 0x17880000, 5, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"RGBP", 0x25030000, 8, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_rgbp", }, NULL},
	{"SDMA", 0x213C0000, 24, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_sdma", }, NULL},
	{"SNPU0", 0x218F0000, 21, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_snpu0", }, NULL},
	{"SNPU1", 0x219F0000, 21, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_snpu1", }, NULL},
	//{"UFD", 0x15980000, 5, 0, 0, 0, 0, 0, 0, 0,
	// true, { .name = "pd_ufd", }, NULL},
	{"UFS", 0x18090000, 3, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	//{"UNPU", 0x16050000, 7, 0, 0, 0, 0, 0, 0, 0,
	// true, { .name = "pd_unpu", }, NULL},
	{"YUVP", 0x288C0000, 7, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_yuvp", }, NULL},
	//{"CPALV_BUS", 0x2E720000, 5, 0, 0, 0, 0, 0, 1,
	// false, { .name = "no_pd", }, NULL},
	//{"CPCPU_BUS", 0x2E1B0000, 5, 0, 0, 0, 0, 0, 1,
	// false, { .name = "no_pd", }, NULL},
	{"PARITY_INT_COMB", 0x100B0000, 32, 30, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
};

struct extra_nodegroup s5e9955_extra_nodegroup_list[] = {
	{"TREX_G3D_D", 0x221A0000, 1, true, { .name = "pd_g3d", }, NULL},
	{"TREX_NOCL1_D", 0x2B070000, 2, false, { .name = "no_pd", }, NULL},
	{"TREX_NOCL1_P", 0x2B080000, 2, false, { .name = "no_pd", }, NULL},
	{"TREX_NOCL2A_D", 0x2B8E0000, 2, false, { .name = "no_pd", }, NULL},
	{"TREX_NOCL2A_P", 0x2B8F0000, 1, false, { .name = "no_pd", }, NULL},
	{"TREX_NOCL2B_D", 0x2C060000, 1, false, { .name = "no_pd", }, NULL},
	{"TREX_NOCL2B_P", 0x2C070000, 1, false, { .name = "no_pd", }, NULL},
	{"TREX_SDMA_D", 0x214F0000, 1, true, { .name = "pd_sdma", }, NULL},
};
#endif

#if IS_ENABLED(CONFIG_SOC_S5E9965)

#define TREX_PARITY_BASE_OFFSET				(0xE000)

char* s5e9965_lh_aggregator_list[] = {
	"ALIVE", "AUD", "BYRP", "CHUBVTS", "CMU",
	"CPUCL0", "CSIS", "AOCCSIS", "DCPU", "DPUB",
	"DPUF0", "DPUF1", "G3D", "HSI0", "ICPU",
	"LME", "M2M", "MCSC", "MFC", "MFD",
	"MIF0",	"MIF1", "MLSC", "MSNR", "MTNR",
	"NOCL0", "NOCL1", "NOCL2A", "NOCL2B_0", "NOCL2B_1",
	"NPE", "NPUCON", "NPUDMA", "NPUMEM_0", "NPUMEM_1",
	"NPUMEM_2", "NPUSP", "NPUTE0", "NPUTE1", "NPUTE2",
	"NPUTE3", "RSVD", "RSVD", "RSVD", "RSVD",
	"PCIE0", "PCIE1", "PERIC0", "PERIC1", "PERIC2",
	"PERIC3", "PERIS", "PSP", "RGBP", "UFS",
	"VPS", "YUVP", "TREX_NOCL0", "TREX_NOCL1", "TREX_NOCL2A",
	"TREX_NOCL2B", "TREX_G3D", "NPUVE0", "NPUVE1",
};

struct lh_nodegroup s5e9965_nodegroup_list[] = {
	{"ALIVE", 0x149F0000, 30, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"AUD", 0x1F090000, 18, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_aud", }, NULL},
	{"BYRP", 0x24030000, 7, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_byrp", }, NULL},
	{"CHUBVTS", 0x15E90000, 12, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"CMU", 0x62420000, 1, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"CPUCL0", 0x2EEF0000, 32, 6, 0, 0, 0, 0, 0xffffffff, 0x3f,
	 false, { .name = "no_pd", }, NULL},
	{"CSIS", 0x27430000, 8, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_csis", }, NULL},
	{"DCPU", 0x19850000, 8, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_dcpu", }, NULL},
	{"DPUB", 0x180F0000, 27, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_dpub", }, NULL},
	{"DPUF0", 0x189D0000, 6, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_dpuf0", }, NULL},
	{"DPUF1", 0x18BD0000, 6, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_dpuf1", }, NULL},
	{"G3D", 0x23090000, 20, 0, 0, 0, 0x2, 0, 0, 0,
	 true, { .name = "pd_g3d", }, NULL},
	{"HSI0", 0x38850000, 4, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_hsi0", }, NULL},
	{"ICPU", 0x24850000, 7, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_icpu", }, NULL},
	{"LME", 0x2B8F0000, 5, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_lme", }, NULL},
	{"M2M", 0x1D920000, 13, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_m2m", }, NULL},
	{"MCSC", 0x258A0000, 8, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_mcsc", }, NULL},
	{"MFC", 0x1C100000, 14, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_mfc", }, NULL},
	{"MFD", 0x1C900000, 9, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_mfd", }, NULL},
	{"MIF0", 0x34090000, 7, 0, 0x6, 0, 0, 0, 0x7f, 0,
	 false, { .name = "no_pd", }, NULL},
	{"MIF1", 0x34290000, 7, 0, 0x6, 0, 0, 0, 0x7f, 0,
	 false, { .name = "no_pd", }, NULL},
	{"MLSC", 0x278F0000, 8, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_mlsc", }, NULL},
	{"MSNR", 0x26050000, 9, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_msnr", }, NULL},
	{"MTNR", 0x26830000, 6, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_mtnr", }, NULL},
	{"NOCL0", 0x303F0000, 26, 0, 0, 0, 0, 0, 0x3ffffff, 0,
	 false, { .name = "no_pd", }, NULL},
	{"NOCL1_0", 0x311D0000, 32, 32, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"NOCL1_1", 0x311E0000, 7, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"NOCL2A", 0x318A0000, 32, 28, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"NOCL2B_0", 0x32050000, 32, 32, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"NOCL2B_1", 0x32110000, 7, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"NPE", 0x2A050000, 4, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npe", }, NULL},
	{"NPUCON", 0x214F0000, 25, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npucon", }, NULL},
	{"NPUDMA", 0x217C0000, 24, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npuve1", }, NULL},
	{"NPUMEM_0", 0x22150000, 32, 32, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npumem", }, NULL},
	{"NPUMEM_1", 0x22160000, 32, 32, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npumem", }, NULL},
	{"NPUMEM_2", 0x22170000, 15, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npumem", }, NULL},
	{"NPUSP", 0x21EC0000, 7, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npuve1", }, NULL},
	{"NPUTE0", 0x218F0000, 32, 25, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npuve1", }, NULL},
	{"NPUTE1", 0x219F0000, 32, 25, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npuve1", }, NULL},
	{"NPUTE2", 0x21AF0000, 32, 25, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npuve1", }, NULL},
	{"NPUTE3", 0x21BF0000, 32, 25, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npuve1", }, NULL},
	{"NPUVE0", 0x21FE0000, 32, 29, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npuve1", }, NULL},
	{"NPUVE1", 0x220E0000, 32, 29, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_npuve1", }, NULL},
	{"PCIE0", 0x390D0000, 7, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_pcie0", }, NULL},
	{"PCIE1", 0x398D0000, 7, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_pcie1", }, NULL},
	{"PERIC0", 0x10960000, 2, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"PERIC1", 0x11140000, 2, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"PERIC2", 0x11840000, 3, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"PERIC3", 0x120B0000, 2, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"PERIS", 0x100F0000, 5, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"PSP", 0x12880000, 5, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"RGBP", 0x25030000, 8, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_rgbp", }, NULL},
	{"UFS", 0x38090000, 3, 0, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
	{"VPS", 0x29050000, 15, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_vps", }, NULL},
	{"YUVP", 0x288C0000, 7, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_yuvp", }, NULL},
	{"AOCCSIS", 0x27030000, 8, 0, 0, 0, 0, 0, 0, 0,
	 true, { .name = "pd_aoccsis", }, NULL},
	{"PARITY_INT_COMB", 0x100B0000, 32, 32, 0, 0, 0, 0, 0, 0,
	 false, { .name = "no_pd", }, NULL},
};

struct extra_nodegroup s5e9965_extra_nodegroup_list[] = {
	{"TREX_NOCL0_D", 0x30070000, 1, false, { .name = "no_pd", }, NULL},
	{"TREX_NOCL1_D", 0x31070000, 2, false, { .name = "no_pd", }, NULL},
	{"TREX_NOCL1_P", 0x31080000, 2, false, { .name = "no_pd", }, NULL},
	{"TREX_NOCL2A_D", 0x318E0000, 2, false, { .name = "no_pd", }, NULL},
	{"TREX_NOCL2A_P", 0x318F0000, 2, false, { .name = "no_pd", }, NULL},
	{"TREX_NOCL2B_D", 0x32060000, 2, false, { .name = "no_pd", }, NULL},
	{"TREX_NOCL2B_P", 0x32070000, 2, false, { .name = "no_pd", }, NULL},
	{"TREX_G3D_D", 0x231A0000, 1, true, { .name = "pd_g3d", }, NULL},
};
#endif

#ifndef TREX_PARITY_BASE_OFFSET
#define TREX_PARITY_BASE_OFFSET				(0xD000)
#endif
