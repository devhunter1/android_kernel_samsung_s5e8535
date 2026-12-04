struct phycal_seq pci_sysfs_ch0[] = {
};

struct phycal_seq pci_save_ch0[] = {
};

struct phycal_seq pci_restore_ch0[] = {
};

struct phycal_seq pci_l1ss_en_ch0[] = {
};

struct phycal_seq pci_l1ss_dis_ch0[] = {
};

struct phycal_seq pci_poweron_ch0[] = {
};

struct phycal_seq pci_poweroff_ch0[] = {
};

struct phycal_seq pci_suspend_ch0[] = {
};

struct phycal_seq pci_resume_ch0[] = {
};

struct phycal_seq pci_msi_hndlr_ch0[] = {
};

struct phycal_seq pci_reg_dump_ch0[] = {
};

struct phycal_seq pci_history_buff_en_ch0[] = {
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x391b0000, 0x9000, (0x1 << 24), (0x1 << 24), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_DELAY, "delay", 0, 0, 0, 0x0, 0, 0, 0, 0, EP_TYPE_ALL, 0, 30, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x391b0000, 0x9000, (0x1 << 24), (0x0 << 24), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x391b0000, 0x9000, (0x1 << 31), (0x0 << 31), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_SIGNAL_MASK", 0x391b0000, 0x9004, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_SIGNAL_MASK", 0x391b0000, 0x9004, (0xffffffff << 0), (0xfff0cc7f << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x391b0000, 0x9000, (0x1 << 15), (0x1 << 15), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x391b0000, 0x9000, (0x1 << 12), (0x1 << 12), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x391b0000, 0x9000, (0x1 << 13), (0x1 << 13), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x391b0000, 0x9000, (0x1 << 31), (0x1 << 31), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DTB_SEL", 0x391b0000, 0x8014, (0xf << 4), (0x8 << 4), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL0", 0x39130000, 0xc418, (0x1ff << 0), (0x147 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL0", 0x39130000, 0xc418, (0x1ff << 16), (0x42 << 16), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL1", 0x39130000, 0xc41c, (0x1ff << 0), (0x2 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL1", 0x39130000, 0xc41c, (0x1ff << 16), (0x3 << 16), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_ESSENTIAL_SEL0", 0x39130000, 0xc408, (0xffffffff << 0), (0x8 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x391b0000, 0x9000, (0xf << 8), (0x1 << 8), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
};

struct phycal_seq pci_history_buff_v2_en_ch0[] = {
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_MODE", 0x391b0000, 0xd000, (0x1 << 24), (0x1 << 24), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_DELAY, "delay", 0, 0, 0, 0x0, 0, 0, 0, 0, EP_TYPE_ALL, 0, 30, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_MODE", 0x391b0000, 0xd000, (0x1 << 24), (0x0 << 24), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_MODE", 0x391b0000, 0xd000, (0x1 << 31), (0x0 << 31), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_SIGNAL_MASK_3", 0x391b0000, 0xd02c, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_SIGNAL_MASK_2", 0x391b0000, 0xd028, (0xffffffff << 0), (0xfff0c000 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_SIGNAL_MASK_1", 0x391b0000, 0xd024, (0xffffffff << 0), (0x7ff00 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_SIGNAL_MASK_0", 0x391b0000, 0xd020, (0xffffffff << 0), (0xc0033 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL0", 0x39130000, 0xc418, (0x1ff << 0), (0x147 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL0", 0x39130000, 0xc418, (0x1ff << 16), (0x42 << 16), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL1", 0x39130000, 0xc41c, (0x1ff << 0), (0x2 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL1", 0x39130000, 0xc41c, (0x1ff << 16), (0x3 << 16), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL2", 0x39130000, 0xc420, (0x1ff << 0), (0x4 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL2", 0x39130000, 0xc420, (0x1ff << 16), (0x5 << 16), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL3", 0x39130000, 0xc424, (0x1ff << 0), (0x70 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL3", 0x39130000, 0xc424, (0x1ff << 16), (0x71 << 16), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_ESSENTIAL_SEL0", 0x39130000, 0xc408, (0xffffffff << 0), (0x8 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_CXPL_DEBUG_SEL_0", 0x391b0000, 0xd010, (0xff << 0), (0x24 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_CXPL_DEBUG_SEL_0", 0x391b0000, 0xd010, (0xff << 8), (0x3d << 8), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_CXPL_DEBUG_SEL_1", 0x391b0000, 0xd014, (0xff << 0), (0x22 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_CXPL_DEBUG_SEL_1", 0x391b0000, 0xd014, (0xff << 8), (0x21 << 8), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DTB_SEL", 0x391b0000, 0x8014, (0xf << 4), (0x8 << 4), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__ctrl_reg", 0x391b0000, 0xd034, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__ctrl_reg", 0x391b0000, 0xd034, (0x1 << 1), (0x0 << 1), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__ctrl_reg", 0x391b0000, 0xd034, (0x1 << 6), (0x0 << 6), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__unit_val", 0x391b0000, 0xd030, (0xffffffff << 0), (0x4c << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__target_val", 0x391b0000, 0xd038, (0xffffffff << 0), (0x4d << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__margin", 0x391b0000, 0xd03c, (0xffffffff << 0), (0x2 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__ctrl_reg", 0x391b0000, 0xd034, (0x3 << 4), (0x1 << 4), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__ctrl_reg", 0x391b0000, 0xd034, (0xff << 8), (0x11 << 8), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__ctrl_reg", 0x391b0000, 0xd034, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__ctrl_reg", 0x391b0000, 0xd034, (0x1 << 1), (0x1 << 1), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_UNIT_COUNTER__UNIT_VAL", 0x391b0000, 0xd004, (0xffffffff << 0), (0x176fed << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_UNIT_COUNTER__CTRL_REG", 0x391b0000, 0xd008, (0x3 << 0), (0x3 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_MODE", 0x391b0000, 0xd000, (0x1 << 15), (0x1 << 15), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_MODE", 0x391b0000, 0xd000, (0x1 << 12), (0x1 << 12), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_MODE", 0x391b0000, 0xd000, (0x1 << 13), (0x1 << 13), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_MODE", 0x391b0000, 0xd000, (0x1 << 31), (0x1 << 31), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
};

struct phycal_seq pci_history_buff_dis_ch0[] = {
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PMC_cmn_reg180", 0x39110000, 0x0600, (0xff << 0), (0x8 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
};

struct phycal_seq pci_sysfs_ch1[] = {
};

struct phycal_seq pci_save_ch1[] = {
};

struct phycal_seq pci_restore_ch1[] = {
};

struct phycal_seq pci_l1ss_en_ch1[] = {
};

struct phycal_seq pci_l1ss_dis_ch1[] = {
};

struct phycal_seq pci_poweron_ch1[] = {
};

struct phycal_seq pci_poweroff_ch1[] = {
};

struct phycal_seq pci_suspend_ch1[] = {
};

struct phycal_seq pci_resume_ch1[] = {
};

struct phycal_seq pci_msi_hndlr_ch1[] = {
};

struct phycal_seq pci_reg_dump_ch1[] = {
};

struct phycal_seq pci_history_buff_en_ch1[] = {
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x399b0000, 0x9000, (0x1 << 24), (0x1 << 24), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_DELAY, "delay", 0, 0, 0, 0x0, 0, 0, 0, 0, EP_TYPE_ALL, 0, 30, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x399b0000, 0x9000, (0x1 << 24), (0x0 << 24), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x399b0000, 0x9000, (0x1 << 31), (0x0 << 31), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_SIGNAL_MASK", 0x399b0000, 0x9004, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_SIGNAL_MASK", 0x399b0000, 0x9004, (0xffffffff << 0), (0xfff0cc7f << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x399b0000, 0x9000, (0x1 << 15), (0x1 << 15), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x399b0000, 0x9000, (0x1 << 12), (0x1 << 12), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x399b0000, 0x9000, (0x1 << 13), (0x1 << 13), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x399b0000, 0x9000, (0x1 << 31), (0x1 << 31), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DTB_SEL", 0x399b0000, 0x8014, (0xf << 4), (0x8 << 4), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL0", 0x39930000, 0xc418, (0x1ff << 0), (0x147 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL0", 0x39930000, 0xc418, (0x1ff << 16), (0x42 << 16), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL1", 0x39930000, 0xc41c, (0x1ff << 0), (0x2 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL1", 0x39930000, 0xc41c, (0x1ff << 16), (0x3 << 16), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_ESSENTIAL_SEL0", 0x39930000, 0xc408, (0xffffffff << 0), (0x8 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DEBUG_MODE", 0x399b0000, 0x9000, (0xf << 8), (0x1 << 8), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
};

struct phycal_seq pci_history_buff_v2_en_ch1[] = {
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_MODE", 0x399b0000, 0xd000, (0x1 << 24), (0x1 << 24), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_DELAY, "delay", 0, 0, 0, 0x0, 0, 0, 0, 0, EP_TYPE_ALL, 0, 30, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_MODE", 0x399b0000, 0xd000, (0x1 << 24), (0x0 << 24), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_MODE", 0x399b0000, 0xd000, (0x1 << 31), (0x0 << 31), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_SIGNAL_MASK_3", 0x399b0000, 0xd02c, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_SIGNAL_MASK_2", 0x399b0000, 0xd028, (0xffffffff << 0), (0xfff0c000 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_SIGNAL_MASK_1", 0x399b0000, 0xd024, (0xffffffff << 0), (0x7ff0f << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_SIGNAL_MASK_0", 0x399b0000, 0xd020, (0xffffffff << 0), (0xc00c0033 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL0", 0x39930000, 0xc418, (0x1ff << 0), (0x147 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL0", 0x39930000, 0xc418, (0x1ff << 16), (0x42 << 16), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL1", 0x39930000, 0xc41c, (0x1ff << 0), (0x2 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL1", 0x39930000, 0xc41c, (0x1ff << 16), (0x3 << 16), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL2", 0x39930000, 0xc420, (0x1ff << 0), (0x4 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL2", 0x39930000, 0xc420, (0x1ff << 16), (0x5 << 16), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL3", 0x39930000, 0xc424, (0x1ff << 0), (0x70 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_DYNAMIC_SEL3", 0x39930000, 0xc424, (0x1ff << 16), (0x71 << 16), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "TRACE_SIG_CTRL_TRACE_SIG_ESSENTIAL_SEL0", 0x39930000, 0xc408, (0xffffffff << 0), (0x8 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_CXPL_DEBUG_SEL_0", 0x399b0000, 0xd010, (0xff << 0), (0x24 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_CXPL_DEBUG_SEL_0", 0x399b0000, 0xd010, (0xff << 8), (0x3d << 8), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_CXPL_DEBUG_SEL_1", 0x399b0000, 0xd014, (0xff << 0), (0x22 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_CXPL_DEBUG_SEL_1", 0x399b0000, 0xd014, (0xff << 8), (0x21 << 8), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "PCIE_DTB_SEL", 0x399b0000, 0x8014, (0xf << 4), (0x8 << 4), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__ctrl_reg", 0x399b0000, 0xd034, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__ctrl_reg", 0x399b0000, 0xd034, (0x1 << 1), (0x0 << 1), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__ctrl_reg", 0x399b0000, 0xd034, (0x1 << 6), (0x0 << 6), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__unit_val", 0x399b0000, 0xd030, (0xffffffff << 0), (0x4c << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__target_val", 0x399b0000, 0xd038, (0xffffffff << 0), (0x4d << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__margin", 0x399b0000, 0xd03c, (0xffffffff << 0), (0x2 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__ctrl_reg", 0x399b0000, 0xd034, (0x3 << 4), (0x1 << 4), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__ctrl_reg", 0x399b0000, 0xd034, (0xff << 8), (0x11 << 8), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__ctrl_reg", 0x399b0000, 0xd034, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_freq_checker__ctrl_reg", 0x399b0000, 0xd034, (0x1 << 1), (0x1 << 1), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_UNIT_COUNTER__UNIT_VAL", 0x399b0000, 0xd004, (0xffffffff << 0), (0x176fed << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_UNIT_COUNTER__CTRL_REG", 0x399b0000, 0xd008, (0x3 << 0), (0x3 << 0), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_MODE", 0x399b0000, 0xd000, (0x1 << 15), (0x1 << 15), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_MODE", 0x399b0000, 0xd000, (0x1 << 12), (0x1 << 12), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_MODE", 0x399b0000, 0xd000, (0x1 << 13), (0x1 << 13), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
	PHYCAL_SEQ_DESC(PHYCAL_EXT_WRITE, "HSI_DEBUG_V2_DEBUG_MODE", 0x399b0000, 0xd000, (0x1 << 31), (0x1 << 31), 0, 0, 0xffffffff, 0, EP_TYPE_ALL, 0, 0, "NULL"),
};

struct phycal_seq pci_history_buff_dis_ch1[] = {
};

