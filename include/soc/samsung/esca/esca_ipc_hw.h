#ifndef _ESCA_IPC_HW_H_
#define _ESCA_IPC_HW_H_

static void esca_ipc_hw_gen_irq(struct esca_ipc_hw *hw, u32 ch_id)
{
	FW_IPC_HW *fw = &hw->fw_info;
	bool polarity = fw->polarity;
	u8 shift = fw->max_irqs;
	void __iomem *addr = hw->base + fw->offset_intgr[!polarity];

	writel((1 << ch_id) << (shift * polarity), addr);
}

static void esca_ipc_hw_clr_irq(struct esca_ipc_hw *hw, u32 val)
{
	FW_IPC_HW *fw = &hw->fw_info;
	bool polarity = fw->polarity;
	u8 shift = fw->max_irqs;
	void __iomem *addr = hw->base + fw->offset_intcr[polarity];

	writel(val << (shift * !polarity), addr);
}

static u32 esca_ipc_hw_get_pend(struct esca_ipc_hw *hw)
{
	FW_IPC_HW *fw = &hw->fw_info;
	bool polarity = fw->polarity;
	u8 shift = fw->max_irqs;
	void __iomem *addr = hw->base + fw->offset_intsr[polarity];

	return readl(addr) >> (shift * !polarity);
}

static void esca_ipc_hw_set_msg(struct esca_ipc_hw *hw, u32 *msg)
{
	FW_IPC_HW *fw = &hw->fw_info;
	bool polarity = fw->polarity;
	void __iomem *my_addr = hw->base + fw->offset_issr[!polarity];
	void __iomem *your_addr = hw->base + fw->offset_issr[polarity];

	for (int i = 0; i < hw->payload_size; i++) {
		u32 val = 0;
		ESCA_FW_MEMCPY((u32 *)(my_addr + 4*i), &val);
		ESCA_FW_MEMCPY((u32 *)(your_addr + 4*i), &val);
	}

	for (int i = 0; i < hw->payload_size; i++)
		ESCA_FW_MEMCPY((u32 *)(my_addr + 4*i), &msg[i]);
}

static void esca_ipc_hw_get_msg(struct esca_ipc_hw *hw, u32 *msg)
{
	FW_IPC_HW *fw = &hw->fw_info;
	bool polarity = fw->polarity;
	void __iomem *addr = hw->base + fw->offset_issr[polarity];

	for (int i = 0; i < hw->payload_size; i++)
		ESCA_FW_MEMCPY(&msg[i], (u32 *)(addr + 4*i));
}

static void esca_ipc_hw_get_fwinfo(FW_IPC_HW *p_dst, FW_IPC_HW *p_src)
{
	ESCA_FW_MEMCPY(&p_dst->polarity, &p_src->polarity);
	ESCA_FW_MEMCPY(&p_dst->max_irqs, &p_src->max_irqs);
	ESCA_FW_MEMCPY(&p_dst->base_addr, &p_src->base_addr);
	ESCA_FW_MEMCPY(&p_dst->offset_intgr[0], &p_src->offset_intgr[0]);
	ESCA_FW_MEMCPY(&p_dst->offset_intgr[1], &p_src->offset_intgr[1]);
	ESCA_FW_MEMCPY(&p_dst->offset_intcr[0], &p_src->offset_intcr[0]);
	ESCA_FW_MEMCPY(&p_dst->offset_intcr[1], &p_src->offset_intcr[1]);
	ESCA_FW_MEMCPY(&p_dst->offset_intmr[0], &p_src->offset_intmr[0]);
	ESCA_FW_MEMCPY(&p_dst->offset_intmr[1], &p_src->offset_intmr[1]);
	ESCA_FW_MEMCPY(&p_dst->offset_intsr[0], &p_src->offset_intsr[0]);
	ESCA_FW_MEMCPY(&p_dst->offset_intsr[1], &p_src->offset_intsr[1]);
	ESCA_FW_MEMCPY(&p_dst->offset_intmsr[0], &p_src->offset_intmsr[0]);
	ESCA_FW_MEMCPY(&p_dst->offset_intmsr[1], &p_src->offset_intmsr[1]);
	ESCA_FW_MEMCPY(&p_dst->offset_issr[0], &p_src->offset_issr[0]);
	ESCA_FW_MEMCPY(&p_dst->offset_issr[1], &p_src->offset_issr[1]);
}

#endif		/* _ESCA_IPC_HW_H_ */
