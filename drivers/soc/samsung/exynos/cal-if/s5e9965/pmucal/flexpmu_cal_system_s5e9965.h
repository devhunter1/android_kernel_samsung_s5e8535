/* common sequence descriptor for lpm init. - exposed to common logic */
struct pmucal_seq pmucal_lpm_init[] = {
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffff << 0), (0xff << 8) | (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "PMU_SPARE_CTRL", 0x14860000, 0x3c30, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffff << 16), (0xff << 24) | (0x0 << 16), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};
unsigned int pmucal_lpm_init_size = ARRAY_SIZE(pmucal_lpm_init);
/* individual sequence descriptor for each power mode - enter, exit, early_wakeup */
struct pmucal_seq enter_sicd[] = {
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffff << 0), (0x0 << 8) | (0x3 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "PMU_SPARE_CTRL", 0x14860000, 0x3c30, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffff << 16), (0x0 << 24) | (0x3 << 16), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};
struct pmucal_seq save_sicd[] = {
};
struct pmucal_seq exit_sicd[] = {
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffff << 0), (0x1 << 8) | (0x3 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "PMU_SPARE_CTRL", 0x14860000, 0x3c30, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffff << 16), (0x1 << 24) | (0x3 << 16), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};
struct pmucal_seq early_sicd[] = {
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffff << 0), (0x1 << 8) | (0x3 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "PMU_SPARE_CTRL", 0x14860000, 0x3c30, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffff << 16), (0x1 << 24) | (0x3 << 16), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};
struct pmucal_seq enter_sleep[] = {
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffff << 0), (0x0 << 8) | (0x4 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "PMU_SPARE_CTRL", 0x14860000, 0x3c30, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffff << 16), (0x0 << 24) | (0x4 << 16), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};
struct pmucal_seq save_sleep[] = {
};
struct pmucal_seq exit_sleep[] = {
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffff << 0), (0x1 << 8) | (0x4 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "PMU_SPARE_CTRL", 0x14860000, 0x3c30, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffff << 16), (0x1 << 24) | (0x4 << 16), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};
struct pmucal_seq early_sleep[] = {
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffff << 0), (0x1 << 8) | (0x4 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_SET_BIT_ATOMIC, "PMU_SPARE_CTRL", 0x14860000, 0x3c30, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WAIT, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffff << 16), (0x1 << 24) | (0x4 << 16), 0, 0, 0xffffffff, 0),
	PMUCAL_SEQ_DESC(PMUCAL_WRITE, "PMU_SPARE0", 0x14860000, 0x3a0, (0xffffffff << 0), (0x0 << 0), 0, 0, 0xffffffff, 0),
};
struct pmucal_seq enter_stop[] = {
	PMUCAL_SEQ_DESC(PMUCAL_CLEAR_PEND, "GRP1_INTR_BID_CLEAR", 0x14860000, 0x301c, (0x1 << 0), (0x1 << 0), 0x14860000, 0x3018, (0x1 << 0), (0x1 << 0) | (0x1 << 0)),
};
struct pmucal_seq save_stop[] = {
};
struct pmucal_seq exit_stop[] = {
};
struct pmucal_seq early_stop[] = {
};
/* global array for supported low power modes - exposed to common logic */
 struct pmucal_lpm pmucal_lpm_list[NUM_SYS_POWERDOWN] = {
	[SYS_SICD] = {
		.id = SYS_SICD,
		.enter = enter_sicd,
		.save = save_sicd,
		.exit = exit_sicd,
		.early_wakeup = early_sicd,
		.num_enter = ARRAY_SIZE(enter_sicd),
		.num_save = ARRAY_SIZE(save_sicd),
		.num_exit = ARRAY_SIZE(exit_sicd),
		.num_early_wakeup = ARRAY_SIZE(early_sicd),
	},
	[SYS_SLEEP] = {
		.id = SYS_SLEEP,
		.enter = enter_sleep,
		.save = save_sleep,
		.exit = exit_sleep,
		.early_wakeup = early_sleep,
		.num_enter = ARRAY_SIZE(enter_sleep),
		.num_save = ARRAY_SIZE(save_sleep),
		.num_exit = ARRAY_SIZE(exit_sleep),
		.num_early_wakeup = ARRAY_SIZE(early_sleep),
	},
	[SYS_STOP] = {
		.id = SYS_STOP,
		.enter = enter_stop,
		.save = save_stop,
		.exit = exit_stop,
		.early_wakeup = early_stop,
		.num_enter = ARRAY_SIZE(enter_stop),
		.num_save = ARRAY_SIZE(save_stop),
		.num_exit = ARRAY_SIZE(exit_stop),
		.num_early_wakeup = ARRAY_SIZE(early_stop),
	},
};
unsigned int pmucal_lpm_list_size = ARRAY_SIZE(pmucal_lpm_list);
