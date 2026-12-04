#ifndef ACPM_FRAMEWORK

struct pmucal_seq aud_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "AUD_CONFIGURATION", 0x14860000, 0x18c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "AUD_STATUS", 0x14860000, 0x18c4, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq aud_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "AUD_STATUS", 0x14860000, 0x18c4, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq aud_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "AUD_CONFIGURATION", 0x14860000, 0x18c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "AUD_STATUS", 0x14860000, 0x18c4, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq audsp_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "AUDSP_CONFIGURATION", 0x14860000, 0x1900, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "AUDSP_STATUS", 0x14860000, 0x1904, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq audsp_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "AUDSP_STATUS", 0x14860000, 0x1904, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq audsp_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "AUDSP_CONFIGURATION", 0x14860000, 0x1900, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "AUDSP_STATUS", 0x14860000, 0x1904, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq byrp_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "BYRP_CONFIGURATION", 0x14860000, 0x1940, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "BYRP_STATUS", 0x14860000, 0x1944, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq byrp_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "BYRP_STATUS", 0x14860000, 0x1944, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq byrp_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "BYRP_CONFIGURATION", 0x14860000, 0x1940, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "BYRP_STATUS", 0x14860000, 0x1944, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq vts_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "VTS_CONFIGURATION", 0x14860000, 0x1a00, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "VTS_STATUS", 0x14860000, 0x1a04, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq vts_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "VTS_STATUS", 0x14860000, 0x1a04, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq vts_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "VTS_CONFIGURATION", 0x14860000, 0x1a00, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "VTS_STATUS", 0x14860000, 0x1a04, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq aoccsis_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "AOCCSIS_CONFIGURATION", 0x14860000, 0x1d00, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "AOCCSIS_STATUS", 0x14860000, 0x1d04, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq aoccsis_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "AOCCSIS_STATUS", 0x14860000, 0x1d04, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq aoccsis_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "AOCCSIS_CONFIGURATION", 0x14860000, 0x1d00, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "AOCCSIS_STATUS", 0x14860000, 0x1d04, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq csis_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "CSIS_CONFIGURATION", 0x14860000, 0x1d40, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "CSIS_STATUS", 0x14860000, 0x1d44, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq csis_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "CSIS_STATUS", 0x14860000, 0x1d44, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq csis_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "CSIS_CONFIGURATION", 0x14860000, 0x1d40, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "CSIS_STATUS", 0x14860000, 0x1d44, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq dcpu_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "DCPU_CONFIGURATION", 0x14860000, 0x1d80, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "DCPU_STATUS", 0x14860000, 0x1d84, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq dcpu_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "DCPU_STATUS", 0x14860000, 0x1d84, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq dcpu_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "DCPU_CONFIGURATION", 0x14860000, 0x1d80, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "DCPU_STATUS", 0x14860000, 0x1d84, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq dpub_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "DPUB_CONFIGURATION", 0x14860000, 0x1dc0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "DPUB_STATUS", 0x14860000, 0x1dc4, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq dpub_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "DPUB_STATUS", 0x14860000, 0x1dc4, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq dpub_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "DPUB_CONFIGURATION", 0x14860000, 0x1dc0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "DPUB_STATUS", 0x14860000, 0x1dc4, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq dpuf0_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "DPUF0_CONFIGURATION", 0x14860000, 0x1e00, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "DPUF0_STATUS", 0x14860000, 0x1e04, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq dpuf0_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "DPUF0_STATUS", 0x14860000, 0x1e04, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq dpuf0_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "DPUF0_CONFIGURATION", 0x14860000, 0x1e00, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "DPUF0_STATUS", 0x14860000, 0x1e04, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq dpuf1_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "DPUF1_CONFIGURATION", 0x14860000, 0x1e40, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "DPUF1_STATUS", 0x14860000, 0x1e44, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq dpuf1_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "DPUF1_STATUS", 0x14860000, 0x1e44, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq dpuf1_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "DPUF1_CONFIGURATION", 0x14860000, 0x1e40, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "DPUF1_STATUS", 0x14860000, 0x1e44, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq g3d_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "G3D_CONFIGURATION", 0x14860000, 0x1e80, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "G3D_STATUS", 0x14860000, 0x1e84, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
//	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "SYSTEM_OPTION", 0x14860000, 0x3c0c, (0xffffffff << 0), (0x8 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_COND_SET_BIT_ATOMIC, "PD_G3DCORE_OUT", 0x14860000, 0x2a60, (0xffffffff << 0), (0x0 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_0", 0x62230000, 0x1000, (0xffffffff << 0), (0x200c << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_1", 0x62230000, 0x1004, (0xffffffff << 0), (0x210d << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_2", 0x62230000, 0x1008, (0xffffffff << 0), (0x100 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_3", 0x62230000, 0x100c, (0xffffffff << 0), (0x5e10d << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_4", 0x62230000, 0x1010, (0xffffffff << 0), (0x800b << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_5", 0x62230000, 0x1014, (0xffffffff << 0), (0x8009 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_6", 0x62230000, 0x1018, (0xffffffff << 0), (0x28e10e << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_7", 0x62230000, 0x101c, (0xffffffff << 0), (0x200a << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_8", 0x62230000, 0x1020, (0xffffffff << 0), (0x410f << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_9", 0x62230000, 0x1024, (0xffffffff << 0), (0x4103 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_10", 0x62230000, 0x1028, (0xffffffff << 0), (0x4105 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_11", 0x62230000, 0x102c, (0xffffffff << 0), (0x4107 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_12", 0x62230000, 0x1030, (0xffffffff << 0), (0x4109 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_13", 0x62230000, 0x1034, (0xffffffff << 0), (0x410b << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_14", 0x62230000, 0x1038, (0xffffffff << 0), (0x2115 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_15", 0x62230000, 0x103c, (0xffffffff << 0), (0x2117 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_16", 0x62230000, 0x1040, (0xffffffff << 0), (0x2119 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_17", 0x62230000, 0x1044, (0xffffffff << 0), (0x211b << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_18", 0x62230000, 0x1048, (0xffffffff << 0), (0x211d << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_19", 0x62230000, 0x104c, (0xffffffff << 0), (0x211f << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_20", 0x62230000, 0x1050, (0xffffffff << 0), (0x4101 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_21", 0x62230000, 0x1054, (0xffffffff << 0), (0x4102 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_22", 0x62230000, 0x1058, (0xffffffff << 0), (0x4104 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_23", 0x62230000, 0x105c, (0xffffffff << 0), (0x4106 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_24", 0x62230000, 0x1060, (0xffffffff << 0), (0x4108 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_25", 0x62230000, 0x1064, (0xffffffff << 0), (0x410a << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_26", 0x62230000, 0x1068, (0xffffffff << 0), (0x2114 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_27", 0x62230000, 0x106c, (0xffffffff << 0), (0x2116 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_28", 0x62230000, 0x1070, (0xffffffff << 0), (0x2118 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_29", 0x62230000, 0x1074, (0xffffffff << 0), (0x211a << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_30", 0x62230000, 0x1078, (0xffffffff << 0), (0x211c << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_31", 0x62230000, 0x107c, (0xffffffff << 0), (0x211e << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_32", 0x62230000, 0x1080, (0xffffffff << 0), (0x4100 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_33", 0x62230000, 0x1084, (0xffffffff << 0), (0x24e00c << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_34", 0x62230000, 0x1088, (0xffffffff << 0), (0x410c << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_35", 0x62230000, 0x108c, (0xffffffff << 0), (0x410d << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_36", 0x62230000, 0x1090, (0xffffffff << 0), (0x8001 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_37", 0x62230000, 0x1094, (0xffffffff << 0), (0x8000 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_38", 0x62230000, 0x1098, (0xffffffff << 0), (0xf13f << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_40", 0x62230000, 0x10a0, (0xffffffff << 0), (0x46e001 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_41", 0x62230000, 0x10a4, (0xffffffff << 0), (0x32e10d << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_42", 0x62230000, 0x10a8, (0xffffffff << 0), (0x2109 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_43", 0x62230000, 0x10ac, (0xffffffff << 0), (0x123e100 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_50", 0x62230000, 0x10c8, (0xffffffff << 0), (0x800b << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_51", 0x62230000, 0x10cc, (0xffffffff << 0), (0x2109 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_52", 0x62230000, 0x10d0, (0xffffffff << 0), (0x4103 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_53", 0x62230000, 0x10d4, (0xffffffff << 0), (0x4105 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_54", 0x62230000, 0x10d8, (0xffffffff << 0), (0x4107 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_55", 0x62230000, 0x10dc, (0xffffffff << 0), (0x4109 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_56", 0x62230000, 0x10e0, (0xffffffff << 0), (0x410b << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_57", 0x62230000, 0x10e4, (0xffffffff << 0), (0x4102 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_58", 0x62230000, 0x10e8, (0xffffffff << 0), (0x4104 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_59", 0x62230000, 0x10ec, (0xffffffff << 0), (0x4106 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_60", 0x62230000, 0x10f0, (0xffffffff << 0), (0x4108 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_61", 0x62230000, 0x10f4, (0xffffffff << 0), (0x410a << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_62", 0x62230000, 0x10f8, (0xffffffff << 0), (0x8001 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_63", 0x62230000, 0x10fc, (0xffffffff << 0), (0x123e100 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_70", 0x62230000, 0x1118, (0xffffffff << 0), (0x50e00d << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_71", 0x62230000, 0x111c, (0xffffffff << 0), (0x2109 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_72", 0x62230000, 0x1120, (0xffffffff << 0), (0x123e100 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_80", 0x62230000, 0x1140, (0xffffffff << 0), (0x200a << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_81", 0x62230000, 0x1144, (0xffffffff << 0), (0x2109 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_82", 0x62230000, 0x1148, (0xffffffff << 0), (0x8101 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_83", 0x62230000, 0x114c, (0xffffffff << 0), (0xc002 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_84", 0x62230000, 0x1150, (0xffffffff << 0), (0x4003 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_85", 0x62230000, 0x1154, (0xffffffff << 0), (0x4005 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_86", 0x62230000, 0x1158, (0xffffffff << 0), (0x4007 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_87", 0x62230000, 0x115c, (0xffffffff << 0), (0x4009 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_88", 0x62230000, 0x1160, (0xffffffff << 0), (0x400b << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_89", 0x62230000, 0x1164, (0xffffffff << 0), (0xb003 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_90", 0x62230000, 0x1168, (0xffffffff << 0), (0x4002 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_91", 0x62230000, 0x116c, (0xffffffff << 0), (0x4004 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_92", 0x62230000, 0x1170, (0xffffffff << 0), (0x4006 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_93", 0x62230000, 0x1174, (0xffffffff << 0), (0x4008 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_94", 0x62230000, 0x1178, (0xffffffff << 0), (0x400a << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_95", 0x62230000, 0x117c, (0xffffffff << 0), (0x123e100 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_0", 0x62230000, 0x2000, (0xffffffff << 0), (0x102e10d << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_1", 0x62230000, 0x2004, (0xffffffff << 0), (0x8101 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_2", 0x62230000, 0x2008, (0xffffffff << 0), (0x8100 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_3", 0x62230000, 0x200c, (0xffffffff << 0), (0xb02a << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_4", 0x62230000, 0x2010, (0xffffffff << 0), (0x2109 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_5", 0x62230000, 0x2014, (0xffffffff << 0), (0x400d << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_6", 0x62230000, 0x2018, (0xffffffff << 0), (0x10ce10d << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_7", 0x62230000, 0x201c, (0xffffffff << 0), (0x4003 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_8", 0x62230000, 0x2020, (0xffffffff << 0), (0x4005 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_9", 0x62230000, 0x2024, (0xffffffff << 0), (0x4007 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_10", 0x62230000, 0x2028, (0xffffffff << 0), (0x4009 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_11", 0x62230000, 0x202c, (0xffffffff << 0), (0x400b << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_12", 0x62230000, 0x2030, (0xffffffff << 0), (0x2015 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_13", 0x62230000, 0x2034, (0xffffffff << 0), (0x2017 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_14", 0x62230000, 0x2038, (0xffffffff << 0), (0x2019 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_15", 0x62230000, 0x203c, (0xffffffff << 0), (0x201b << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_16", 0x62230000, 0x2040, (0xffffffff << 0), (0x201d << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_17", 0x62230000, 0x2044, (0xffffffff << 0), (0x201f << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_18", 0x62230000, 0x2048, (0xffffffff << 0), (0x4001 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_19", 0x62230000, 0x204c, (0xffffffff << 0), (0xb003 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_20", 0x62230000, 0x2050, (0xffffffff << 0), (0x400f << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_21", 0x62230000, 0x2054, (0xffffffff << 0), (0x400c << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_22", 0x62230000, 0x2058, (0xffffffff << 0), (0x11ce10d << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_23", 0x62230000, 0x205c, (0xffffffff << 0), (0x4002 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_24", 0x62230000, 0x2060, (0xffffffff << 0), (0x4004 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_25", 0x62230000, 0x2064, (0xffffffff << 0), (0x4006 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_26", 0x62230000, 0x2068, (0xffffffff << 0), (0x4008 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_27", 0x62230000, 0x206c, (0xffffffff << 0), (0x400a << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_28", 0x62230000, 0x2070, (0xffffffff << 0), (0x2014 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_29", 0x62230000, 0x2074, (0xffffffff << 0), (0x2016 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_30", 0x62230000, 0x2078, (0xffffffff << 0), (0x2018 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_31", 0x62230000, 0x207c, (0xffffffff << 0), (0x201a << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_32", 0x62230000, 0x2080, (0xffffffff << 0), (0x201c << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_33", 0x62230000, 0x2084, (0xffffffff << 0), (0x201e << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_34", 0x62230000, 0x2088, (0xffffffff << 0), (0x4000 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_35", 0x62230000, 0x208c, (0xffffffff << 0), (0x3109 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_36", 0x62230000, 0x2090, (0xffffffff << 0), (0x126e10d << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_37", 0x62230000, 0x2094, (0xffffffff << 0), (0x810b << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_38", 0x62230000, 0x2098, (0xffffffff << 0), (0x210a << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_39", 0x62230000, 0x209c, (0xffffffff << 0), (0x210d << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_40", 0x62230000, 0x20a0, (0xffffffff << 0), (0x100 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_41", 0x62230000, 0x20a4, (0xffffffff << 0), (0x210c << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_42", 0x62230000, 0x20a8, (0xffffffff << 0), (0xf13f << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "PM_OUT_0_31", 0x62230000, 0x0034, (0xffffffff << 0), (0xfff00000 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "PM_OUT_32_63", 0x62230000, 0x0040, (0xffffffff << 0), (0x3fff << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_0", 0x62210000, 0x0100, (0xffffffff << 0), (0x9006 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_1", 0x62210000, 0x0104, (0xffffffff << 0), (0x9007 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_2", 0x62210000, 0x0108, (0xffffffff << 0), (0x9008 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_3", 0x62210000, 0x010c, (0xffffffff << 0), (0x9009 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_4", 0x62210000, 0x0110, (0xffffffff << 0), (0x900a << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_5", 0x62210000, 0x0114, (0xffffffff << 0), (0x9003 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_6", 0x62210000, 0x0118, (0xffffffff << 0), (0x9e117 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_7", 0x62210000, 0x011c, (0xffffffff << 0), (0x411a << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_8", 0x62210000, 0x0120, (0xffffffff << 0), (0x4110 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_9", 0x62210000, 0x0124, (0xffffffff << 0), (0x2000 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_10", 0x62210000, 0x0128, (0xffffffff << 0), (0x109 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_11", 0x62210000, 0x012c, (0xffffffff << 0), (0x111 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_12", 0x62210000, 0x0130, (0xffffffff << 0), (0x110 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_13", 0x62210000, 0x0134, (0xffffffff << 0), (0x0 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_14", 0x62210000, 0x0138, (0xffffffff << 0), (0xf13f << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_0", 0x62210000, 0x0180, (0xffffffff << 0), (0x102e116 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_1", 0x62210000, 0x0184, (0xffffffff << 0), (0x8115 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_2", 0x62210000, 0x0188, (0xffffffff << 0), (0x11 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_3", 0x62210000, 0x018c, (0xffffffff << 0), (0x9 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_4", 0x62210000, 0x0190, (0xffffffff << 0), (0x4010 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_5", 0x62210000, 0x0194, (0xffffffff << 0), (0x401a << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_6", 0x62210000, 0x0198, (0xffffffff << 0), (0x100 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_7", 0x62210000, 0x019c, (0xffffffff << 0), (0x9013 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_8", 0x62210000, 0x01a0, (0xffffffff << 0), (0x901a << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_9", 0x62210000, 0x01a4, (0xffffffff << 0), (0x9019 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_10", 0x62210000, 0x01a8, (0xffffffff << 0), (0x9018 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_11", 0x62210000, 0x01ac, (0xffffffff << 0), (0x9017 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_12", 0x62210000, 0x01b0, (0xffffffff << 0), (0x9016 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_13", 0x62210000, 0x01b4, (0xffffffff << 0), (0xb006 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_14", 0x62210000, 0x01b8, (0xffffffff << 0), (0x112e116 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_15", 0x62210000, 0x01bc, (0xffffffff << 0), (0x1115 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_16", 0x62210000, 0x01c0, (0xffffffff << 0), (0x15 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_17", 0x62210000, 0x01c4, (0xffffffff << 0), (0x1015 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_18", 0x62210000, 0x01c8, (0xffffffff << 0), (0xf13f << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_0", 0x62220000, 0x0100, (0xffffffff << 0), (0x109 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_1", 0x62220000, 0x0104, (0xffffffff << 0), (0x111 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_2", 0x62220000, 0x0108, (0xffffffff << 0), (0x110 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_DOWN_3", 0x62220000, 0x010c, (0xffffffff << 0), (0xf13f << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_0", 0x62220000, 0x0180, (0xffffffff << 0), (0x11 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_1", 0x62220000, 0x0184, (0xffffffff << 0), (0x9 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "STATE_UP_2", 0x62220000, 0x0188, (0xffffffff << 0), (0xf13f << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "MASK_DOWN_SEQ", 0x62210000, 0x0020, (0xffffffff << 0), (0xffff8000 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "MASK_UP_SEQ", 0x62210000, 0x001c, (0xffffffff << 0), (0xfff88000 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "MASK_DOWN_SEQ", 0x62220000, 0x0020, (0xffffffff << 0), (0xfffffff0 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "MASK_UP_SEQ", 0x62220000, 0x001c, (0xffffffff << 0), (0xfffffff8 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
};

struct pmucal_seq g3d_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "G3D_STATUS", 0x14860000, 0x1e84, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq g3d_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "G3D_CONFIGURATION", 0x14860000, 0x1e80, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "G3D_STATUS", 0x14860000, 0x1e84, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq g3dcore_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "PD_G3DCORE", 0x14860000, 0x0768, (0xffffffff << 0), (0x3 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_SET_BIT_ATOMIC_SUB, "CTRL", 0x62210000, 0x0014, (0xffffffff << 0), (0x0 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_SET_BIT_ATOMIC_SUB, "CTRL", 0x62210000, 0x0014, (0xffffffff << 0), (0x1 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_SET_BIT_ATOMIC_SUB, "CTRL", 0x62220000, 0x0014, (0xffffffff << 0), (0x0 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_SET_BIT_ATOMIC_SUB, "CTRL", 0x62220000, 0x0014, (0xffffffff << 0), (0x1 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_SET_BIT_ATOMIC_SUB, "CTRL", 0x62230000, 0x0014, (0xffffffff << 0), (0x0 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_SET_BIT_ATOMIC_SUB, "CTRL", 0x62230000, 0x0014, (0xffffffff << 0), (0x1 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "BG3D_PWRCTL_CTL2", 0x230d0000, 0x0004, (0x1ff << 0), (0x12 << 0), 0x230d0000, 0x0004, (0x3 << 7), (0x0 << 7)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "BG3D_PWRCTL_CTL2", 0x230d0000, 0x0004, (0x1ff << 0), (0x8a << 0), 0x230d0000, 0x0004, (0x3 << 7), (0x1 << 7)),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "BG3D_PWRCTL_STATUS", 0x230d0000, 0x0008, (0x1 << 1), (0x1 << 1), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "G3DCORE_STATUS", 0x14860000, 0x1ec4, (0x1 << 0), (0x1 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "G3DCORE_STATUS", 0x14860000, 0x1ec4, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq g3dcore_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "G3DCORE_STATUS", 0x14860000, 0x1ec4, (0x1 << 0), (0x0 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x0 << 8)),
};

struct pmucal_seq g3dcore_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "BG3D_PWRCTL_CTL2", 0x230d0000, 0x0004, (0x1ff << 0), (0x10 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "BG3D_PWRCTL_STATUS", 0x230d0000, 0x0008, (0x3 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WAIT_RETRY, "STATUS", 0x62230000, 0x0008, (0x1 << 0), (0x0 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WRITE, "G3DCORE_STATUS", 0x14860000, 0x1ec4, (0x1 << 0), (0x0 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x1 << 8)),
	PMUCAL_SEQ_DESC(PMUCAL_COND_WAIT_RETRY, "G3DCORE_STATUS", 0x14860000, 0x1ec4, (0x1 << 0), (0x0 << 0), 0x14860000, 0x3c0c, (0x1 << 8), (0x0 << 8)),
};

struct pmucal_seq hsi0_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "HSI0_CONFIGURATION", 0x14860000, 0x1f40, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "HSI0_STATUS", 0x14860000, 0x1f44, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq hsi0_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "HSI0_STATUS", 0x14860000, 0x1f44, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq hsi0_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "HSI0_CONFIGURATION", 0x14860000, 0x1f40, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "HSI0_STATUS", 0x14860000, 0x1f44, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq icpu_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "ICPU_CONFIGURATION", 0x14860000, 0x1f80, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "ICPU_STATUS", 0x14860000, 0x1f84, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq icpu_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "ICPU_STATUS", 0x14860000, 0x1f84, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq icpu_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "ICPU_CONFIGURATION", 0x14860000, 0x1f80, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "ICPU_STATUS", 0x14860000, 0x1f84, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq lme_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "LME_CONFIGURATION", 0x14860000, 0x1fc0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "LME_STATUS", 0x14860000, 0x1fc4, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq lme_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "LME_STATUS", 0x14860000, 0x1fc4, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq lme_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "LME_CONFIGURATION", 0x14860000, 0x1fc0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "LME_STATUS", 0x14860000, 0x1fc4, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq m2m_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "M2M_CONFIGURATION", 0x14860000, 0x2000, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "M2M_STATUS", 0x14860000, 0x2004, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq m2m_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "M2M_STATUS", 0x14860000, 0x2004, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq m2m_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "M2M_CONFIGURATION", 0x14860000, 0x2000, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "M2M_STATUS", 0x14860000, 0x2004, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mcsc_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "MCSC_CONFIGURATION", 0x14860000, 0x2040, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "MCSC_STATUS", 0x14860000, 0x2044, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mcsc_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "MCSC_STATUS", 0x14860000, 0x2044, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mcsc_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "MCSC_CONFIGURATION", 0x14860000, 0x2040, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "MCSC_STATUS", 0x14860000, 0x2044, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mfc_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "MFC_CONFIGURATION", 0x14860000, 0x2080, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "MFC_STATUS", 0x14860000, 0x2084, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mfc_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "MFC_STATUS", 0x14860000, 0x2084, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mfc_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "MFC_CONFIGURATION", 0x14860000, 0x2080, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "MFC_STATUS", 0x14860000, 0x2084, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mfd_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "MFD_CONFIGURATION", 0x14860000, 0x20c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "MFD_STATUS", 0x14860000, 0x20c4, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mfd_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "MFD_STATUS", 0x14860000, 0x20c4, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mfd_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "MFD_CONFIGURATION", 0x14860000, 0x20c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "MFD_STATUS", 0x14860000, 0x20c4, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mlsc_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "MLSC_CONFIGURATION", 0x14860000, 0x21c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "MLSC_STATUS", 0x14860000, 0x21c4, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mlsc_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "MLSC_STATUS", 0x14860000, 0x21c4, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mlsc_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "MLSC_CONFIGURATION", 0x14860000, 0x21c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "MLSC_STATUS", 0x14860000, 0x21c4, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq msnr_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "MSNR_CONFIGURATION", 0x14860000, 0x2200, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "MSNR_STATUS", 0x14860000, 0x2204, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq msnr_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "MSNR_STATUS", 0x14860000, 0x2204, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq msnr_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "MSNR_CONFIGURATION", 0x14860000, 0x2200, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "MSNR_STATUS", 0x14860000, 0x2204, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mtnr_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "MTNR_CONFIGURATION", 0x14860000, 0x2240, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "MTNR_STATUS", 0x14860000, 0x2244, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mtnr_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "MTNR_STATUS", 0x14860000, 0x2244, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq mtnr_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "MTNR_CONFIGURATION", 0x14860000, 0x2240, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "MTNR_STATUS", 0x14860000, 0x2244, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npe_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "NPE_CONFIGURATION", 0x14860000, 0x23c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPE_STATUS", 0x14860000, 0x23c4, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npe_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "NPE_STATUS", 0x14860000, 0x23c4, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npe_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "NPE_CONFIGURATION", 0x14860000, 0x23c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPE_STATUS", 0x14860000, 0x23c4, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npucon_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "NPUCON_CONFIGURATION", 0x14860000, 0x2400, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUCON_STATUS", 0x14860000, 0x2404, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npucon_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "NPUCON_STATUS", 0x14860000, 0x2404, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npucon_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "NPUCON_CONFIGURATION", 0x14860000, 0x2400, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUCON_STATUS", 0x14860000, 0x2404, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npudma_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "NPUDMA_CONFIGURATION", 0x14860000, 0x24c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUDMA_STATUS", 0x14860000, 0x24c4, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npudma_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "NPUDMA_STATUS", 0x14860000, 0x24c4, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npudma_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "NPUDMA_CONFIGURATION", 0x14860000, 0x24c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUDMA_STATUS", 0x14860000, 0x24c4, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npumem_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "NPUMEM_CONFIGURATION", 0x14860000, 0x2500, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUMEM_STATUS", 0x14860000, 0x2504, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npumem_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "NPUMEM_STATUS", 0x14860000, 0x2504, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npumem_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "NPUMEM_CONFIGURATION", 0x14860000, 0x2500, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUMEM_STATUS", 0x14860000, 0x2504, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npuve1_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "NPUDMA_CONFIGURATION", 0x14860000, 0x24c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUDMA_STATUS", 0x14860000, 0x24c4, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "NPUSP_CONFIGURATION", 0x14860000, 0x2540, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUSP_STATUS", 0x14860000, 0x2544, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "NPUTE0_CONFIGURATION", 0x14860000, 0x2580, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUTE0_STATUS", 0x14860000, 0x2584, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "NPUTE1_CONFIGURATION", 0x14860000, 0x25c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUTE1_STATUS", 0x14860000, 0x25c4, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "NPUTE2_CONFIGURATION", 0x14860000, 0x2600, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUTE2_STATUS", 0x14860000, 0x2604, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "NPUTE3_CONFIGURATION", 0x14860000, 0x2640, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUTE3_STATUS", 0x14860000, 0x2644, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "NPUVE0_CONFIGURATION", 0x14860000, 0x2680, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUVE0_STATUS", 0x14860000, 0x2684, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "NPUVE1_CONFIGURATION", 0x14860000, 0x26c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUVE1_STATUS", 0x14860000, 0x26c4, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npuve1_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "NPUVE1_STATUS", 0x14860000, 0x26c4, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq npuve1_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "NPUVE1_CONFIGURATION", 0x14860000, 0x26c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUVE1_STATUS", 0x14860000, 0x26c4, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "NPUVE0_CONFIGURATION", 0x14860000, 0x2680, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUVE0_STATUS", 0x14860000, 0x2684, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "NPUTE3_CONFIGURATION", 0x14860000, 0x2640, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUTE3_STATUS", 0x14860000, 0x2644, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "NPUTE2_CONFIGURATION", 0x14860000, 0x2600, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUTE2_STATUS", 0x14860000, 0x2604, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "NPUTE1_CONFIGURATION", 0x14860000, 0x25c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUTE1_STATUS", 0x14860000, 0x25c4, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "NPUTE0_CONFIGURATION", 0x14860000, 0x2580, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUTE0_STATUS", 0x14860000, 0x2584, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "NPUSP_CONFIGURATION", 0x14860000, 0x2540, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUSP_STATUS", 0x14860000, 0x2544, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "NPUDMA_CONFIGURATION", 0x14860000, 0x24c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "NPUDMA_STATUS", 0x14860000, 0x24c4, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq pcie0_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "PCIE0_CONFIGURATION", 0x14860000, 0x2700, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PCIE0_STATUS", 0x14860000, 0x2704, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq pcie0_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "PCIE0_STATUS", 0x14860000, 0x2704, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq pcie0_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "PCIE0_CONFIGURATION", 0x14860000, 0x2700, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PCIE0_STATUS", 0x14860000, 0x2704, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq pcie1_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "PCIE1_CONFIGURATION", 0x14860000, 0x2740, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PCIE1_STATUS", 0x14860000, 0x2744, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq pcie1_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "PCIE1_STATUS", 0x14860000, 0x2744, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq pcie1_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "PCIE1_CONFIGURATION", 0x14860000, 0x2740, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PCIE1_STATUS", 0x14860000, 0x2744, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq rgbp_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "RGBP_CONFIGURATION", 0x14860000, 0x2900, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "RGBP_STATUS", 0x14860000, 0x2904, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq rgbp_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "RGBP_STATUS", 0x14860000, 0x2904, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq rgbp_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "RGBP_CONFIGURATION", 0x14860000, 0x2900, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "RGBP_STATUS", 0x14860000, 0x2904, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq vps_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "VPS_CONFIGURATION", 0x14860000, 0x2980, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "VPS_STATUS", 0x14860000, 0x2984, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq vps_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "VPS_STATUS", 0x14860000, 0x2984, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq vps_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "VPS_CONFIGURATION", 0x14860000, 0x2980, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "VPS_STATUS", 0x14860000, 0x2984, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq yuvp_on[] = {
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "YUVP_CONFIGURATION", 0x14860000, 0x29c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "YUVP_STATUS", 0x14860000, 0x29c4, (0x1 << 0), (0x1 << 0), 0, 0, 0xffffffff, 0),
};

struct pmucal_seq yuvp_status[] = {
	PMUCAL_SEQ_DESC(PMUCAL_READ, "YUVP_STATUS", 0x14860000, 0x29c4, (0x1 << 0), 0, 0, 0, 0xffffffff, 0),
};

struct pmucal_seq yuvp_off[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLR_BIT_ATOMIC, "YUVP_CONFIGURATION", 0x14860000, 0x29c0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "YUVP_STATUS", 0x14860000, 0x29c4, (0x1 << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};


enum pmucal_local_pdnum {
	PD_AUD,
	PD_AUDSP,
	PD_AOCCSIS,
	PD_BYRP,
	PD_CSIS,
	PD_DCPU,
	PD_DPUB,
	PD_DPUF0,
	PD_DPUF1,
	PD_G3D,
	PD_G3DCORE,
	PD_HSI0,
	PD_ICPU,
	PD_LME,
	PD_M2M,
	PD_MCSC,
	PD_MFC,
	PD_MFD,
	PD_MLSC,
	PD_MSNR,
	PD_MTNR,
	PD_VPS,
	PD_NPE,
	PD_NPUCON,
	PD_NPUMEM,
	PD_NPUVE1,
	PD_PCIE0,
	PD_PCIE1,
	PD_RGBP,
	PD_VTS,
	PD_YUVP,
	PD_MAX,
};

struct pmucal_pd pmucal_pd_list[] = {
	PMUCAL_PD_DESC(PD_AUD, "blkpwr_aud", aud_on, aud_off, aud_status, true),
	PMUCAL_PD_DESC(PD_AUDSP, "blkpwr_audsp", audsp_on, audsp_off, audsp_status, true),
	PMUCAL_PD_DESC(PD_BYRP, "blkpwr_byrp", byrp_on, byrp_off, byrp_status, false),
	PMUCAL_PD_DESC(PD_CSIS, "blkpwr_csis", csis_on, csis_off, csis_status, false),
	PMUCAL_PD_DESC(PD_AOCCSIS, "blkpwr_aoccsis", aoccsis_on, aoccsis_off, aoccsis_status, false),
	PMUCAL_PD_DESC(PD_DCPU, "blkpwr_dcpu", dcpu_on, dcpu_off, dcpu_status, true),
	PMUCAL_PD_DESC(PD_DPUB, "blkpwr_dpub", dpub_on, dpub_off, dpub_status, false),
	PMUCAL_PD_DESC(PD_DPUF0, "blkpwr_dpuf0", dpuf0_on, dpuf0_off, dpuf0_status, false),
	PMUCAL_PD_DESC(PD_DPUF1, "blkpwr_dpuf1", dpuf1_on, dpuf1_off, dpuf1_status, false),
	PMUCAL_PD_DESC(PD_G3D, "blkpwr_g3d", g3d_on, g3d_off, g3d_status, false),
	PMUCAL_PD_DESC(PD_G3DCORE, "blkpwr_g3dcore", g3dcore_on, g3dcore_off, g3dcore_status, false),
	PMUCAL_PD_DESC(PD_HSI0, "blkpwr_hsi0", hsi0_on, hsi0_off, hsi0_status, true),
	PMUCAL_PD_DESC(PD_ICPU, "blkpwr_icpu", icpu_on, icpu_off, icpu_status, false),
	PMUCAL_PD_DESC(PD_LME, "blkpwr_lme", lme_on, lme_off, lme_status, false),
	PMUCAL_PD_DESC(PD_M2M, "blkpwr_m2m", m2m_on, m2m_off, m2m_status, false),
	PMUCAL_PD_DESC(PD_MCSC, "blkpwr_mcsc", mcsc_on, mcsc_off, mcsc_status, false),
	PMUCAL_PD_DESC(PD_MFC, "blkpwr_mfc", mfc_on,mfc_off, mfc_status, false),
	PMUCAL_PD_DESC(PD_MFD, "blkpwr_mfd", mfd_on, mfd_off, mfd_status, false),
	PMUCAL_PD_DESC(PD_MLSC, "blkpwr_mlsc", mlsc_on,mlsc_off, mlsc_status, false),
	PMUCAL_PD_DESC(PD_MSNR, "blkpwr_msnr", msnr_on, msnr_off, msnr_status, false),
	PMUCAL_PD_DESC(PD_MTNR, "blkpwr_mtnr", mtnr_on,mtnr_off, mtnr_status, false),
	PMUCAL_PD_DESC(PD_NPE, "blkpwr_npe", npe_on, npe_off, npe_status, false),
	PMUCAL_PD_DESC(PD_NPUCON, "blkpwr_npucon", npucon_on, npucon_off, npucon_status, false),
	PMUCAL_PD_DESC(PD_NPUMEM, "blkpwr_npumem", npumem_on, npumem_off, npumem_status, false),
	PMUCAL_PD_DESC(PD_NPUVE1, "blkpwr_npuve1", npuve1_on, npuve1_off, npuve1_status, false),
	PMUCAL_PD_DESC(PD_PCIE0, "blkpwr_pcie0", pcie0_on, pcie0_off, pcie0_status, false),
	PMUCAL_PD_DESC(PD_PCIE1, "blkpwr_pcie1", pcie1_on, pcie1_off, pcie1_status, false),
	PMUCAL_PD_DESC(PD_RGBP, "blkpwr_rgbp", rgbp_on, rgbp_off, rgbp_status, false),
	PMUCAL_PD_DESC(PD_VPS, "blkpwr_vps", vps_on, vps_off, vps_status, false),
	PMUCAL_PD_DESC(PD_VTS, "blkpwr_vts", vts_on, vts_off, vts_status, true),
	PMUCAL_PD_DESC(PD_YUVP, "blkpwr_yuvp", yuvp_on, yuvp_off, yuvp_status, false),
};
unsigned int pmucal_pd_list_size = ARRAY_SIZE(pmucal_pd_list);
#else


enum pmucal_local_pdnum {
	PD_MAX,
};

struct pmucal_pd pmucal_pd_list[] = {
};
unsigned int pmucal_pd_list_size = ARRAY_SIZE(pmucal_pd_list);
#endif
