/*
 * Copyright (c) 2015 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <asm/barrier.h>
#include <soc/samsung/esca/esca_drv.h>
#include <soc/samsung/esca/esca_ipc_hw.h>

static u32 ESCA_MBOX__APP = -1, ESCA_MBOX__PHY = -1;
static struct esca_ap_magic esca_ap_magic = {
	.msg = "",
	.value = 0x0,
};

inline u32 get_esca_mbox_phy(void)
{
	return ESCA_MBOX__PHY;
}
EXPORT_SYMBOL_GPL(get_esca_mbox_phy);

inline u32 get_esca_mbox_app(void)
{
	return ESCA_MBOX__APP;
}
EXPORT_SYMBOL_GPL(get_esca_mbox_app);

int esca_ipc_request_channel(struct device_node *np, ipc_callback cb,
					unsigned int *id, unsigned int *size)
{
	struct esca_info *esca;
	struct esca_ipc_info *ipc;
	int len, ch_id, _ch_id;
	const __be32 *prop;

	if (!np)
		return -ENODEV;

	prop = of_get_property(np, "esca-ipc-channel", &len);
	if (!prop)
		return -ENOENT;
	ch_id = be32_to_cpup(prop);
	_ch_id = ch_id & ESCA_IPC_CH_MASK;

	esca = GET_ESCA_LAYER_BY_CH(ch_id);
	ipc = &esca->ipc;

	*id = ch_id;
	ESCA_FW_MEMCPY(size, &ipc->hw.payload_size);

	/* Logical channels */
	if (_ch_id >= ipc->num_ch)
		return 0;

	if (!ipc->ch)
		return -1;

	spin_lock(&ipc->ch[_ch_id].lock);
	ipc->ch[_ch_id].ipc_callback = cb;
	spin_unlock(&ipc->ch[_ch_id].lock);

	prop = of_get_property(np, "slave-ipc-channel", &len);
	if (prop) {
		ipc->ch[_ch_id].is_master = true;
		ipc->ch[_ch_id].slave_ch_id = be32_to_cpup(prop);
	}

	return 0;
}
EXPORT_SYMBOL_GPL(esca_ipc_request_channel);

unsigned int esca_ipc_release_channel(struct device_node *np, unsigned int id)
{
	return 0;
}
EXPORT_SYMBOL_GPL(esca_ipc_release_channel);

static int esca_ipc_tx(struct esca_ipc_info *ipc, struct esca_ipc_resp *resp, u32 *data)
{
	struct esca_info *esca = container_of(ipc, struct esca_info, ipc);
	struct esca_ipc_hw *hw = &ipc->hw;
	struct esca_ipc_ch *ch = &ipc->ch[resp->ch_id];
	u32 err_cnt;
	int ret = 0;
	u64 timeout;
	bool timed_out = true;
	/* fw info */
	volatile FW_IPC_RESP *fw_resp = NULL;
	unsigned long flags;

	spin_lock_irqsave(&hw->lock, flags);

	resp->k_tx_start = sched_clock();
	timeout = sched_clock() + ipc->timeout;

	esca_ipc_hw_set_msg(hw, data);
	esca_ipc_hw_gen_irq(hw, resp->ch_id);

	do {
		esca_ipc_hw_get_msg(hw, data);
		err_cnt = ESCA_FW_GET_HDIST(data[3], IRQ_RESPONDED);
		if (err_cnt <= ESCA_FW_ERR_ALLOWED) {
			timed_out = false;
			break;
		}
		udelay(10);
	} while (timeout >= sched_clock());

	esca_ipc_hw_get_msg(hw, data);

	if (!timed_out && !is_err_esca_fw_ptr(esca, data[0])) {
		fw_resp = (volatile FW_IPC_RESP *)(esca->sram_base + data[0]);
		resp->fw_info = fw_resp;
	} else {
		pr_err("%s) [TIMEOUT] tx_start = %llu, now = %llu\n", __func__, resp->k_tx_start, sched_clock());
		pr_err("%s) [TIMEOUT] data = [0x%x]\n", __func__, data[0]);
		ret = -1;
		goto out;
	}

	if (ch->prop == IPC_IRQSYNC_CH) {
		init_completion(&resp->wait);
		list_add(&resp->entry, &ch->wait_list);
	}
out:
	resp->k_tx_end = sched_clock();
	spin_unlock_irqrestore(&hw->lock, flags);

	return ret;
}

static int esca_ipc_rx_sync(struct esca_ipc_info *ipc,
				struct esca_ipc_resp *resp, u32 *data)
{
	struct esca_ipc_hw *hw = &ipc->hw;
	struct esca_ipc_ch *ch = &ipc->ch[resp->ch_id];
	int ret = 0;
	u64 timeout = sched_clock() + ipc->timeout;
	u32 wait_retry_cnt = 5;
	bool timed_out = true;

	resp->k_rx_start = sched_clock();

	if (ch->prop == IPC_IRQSYNC_CH) {
		for (int i = 0; i < wait_retry_cnt; i++) {
			if (esca_fw_is_equal((u32 *)&resp->fw_info->slave_responded, SLAVE_RESPONDED)) {
				timed_out = false;
				goto received;
			}

			if (i > 0)
				pr_err("%s) retry(%d) now = %llu, rx_start = %llu", __func__, i, sched_clock(), resp->k_rx_start);

			resp->k_wait_start = sched_clock();

			wait_for_completion_interruptible_timeout(&resp->wait,
					nsecs_to_jiffies(ESCA_IRQ_TIMEOUT));

			resp->k_wait_end = sched_clock();

			if (resp->k_wait_end - resp->k_wait_start > (ESCA_IRQ_TIMEOUT * 2)) {
				pr_info("%s) wait_for_completion : start = %llu, end = %llu, complete = %llu\n", __func__, resp->k_wait_start, resp->k_wait_end, resp->k_complete);
			}
		}
	}

	preempt_disable();
	do {
		if (esca_fw_is_equal((u32 *)&resp->fw_info->slave_responded, SLAVE_RESPONDED)) {
			timed_out = false;
			break;
		}
		udelay(10);
	} while (timeout >= sched_clock());
	preempt_enable();

received:
	if (timed_out) {
		//check that it has been responsed once more before error return
		if (!esca_fw_is_equal((u32 *)&resp->fw_info->slave_responded, SLAVE_RESPONDED)) {
			pr_err("%s) [TIMEOUT] rx_start = %llu, now = %llu\n", __func__,  resp->k_rx_start, sched_clock());
			pr_err("%s) [TIMEOUT] fw_info_addr = 0x%llx, responded = 0x%x", __func__, (u64)resp->fw_info, resp->fw_info->slave_responded);
			ret =  -1;
			goto out;
		}
	}

	for (int i = 0; i < hw->payload_size; i++)
		ESCA_FW_MEMCPY(&data[i], &resp->fw_info->data[i]);

	writel(MASTER_RECEIVED, &resp->fw_info->master_received);

out:
	resp->k_rx_end = sched_clock();
	return ret;
}

#define TSTAMP_MAX	(15)
static u32 tstamp_idx;
static u64 tstamp[TSTAMP_MAX][2];

static void print_tstamp(void)
{
	for (int i = 0; i < TSTAMP_MAX; i++) {
		pr_info("[ESCA_V3][%s] (LINE = %llu, TIME = %llu)\n", __func__, tstamp[i][0], tstamp[i][1]);
	}
}

static void set_tstamp(u32 line, u64 time)
{
	tstamp[tstamp_idx][0] = line;
	tstamp[tstamp_idx][1] = time;
	tstamp_idx = (tstamp_idx + 1) % TSTAMP_MAX;
}

static s32 esca_ipc_rx_async(struct esca_ipc_info *ipc, u32 ch_id)
{
	s32 ret = 0;
	struct esca_info *esca = container_of(ipc, struct esca_info, ipc);
	struct esca_ipc_ch *ch = &ipc->ch[ch_id];
	volatile FW_IPC_RQ *rq;
	volatile FW_IPC_RESP *r, *resps, **p_resps;
	int i = 0;
	u32 val = 0, fw_rq_addr = 0, nr_resps = 0;
	unsigned long flags;
	u64 rx_start = sched_clock();

	set_tstamp(__LINE__, sched_clock());
	spin_lock_irqsave(&ch->lock, flags);
	set_tstamp(__LINE__, sched_clock());

	if (esca_fw_get_addr(esca, &fw_rq_addr, &ch->fw_info->queue)) {
		ret = -1;
		goto err;
	}
	rq = (FW_IPC_RQ *)(esca->sram_base + fw_rq_addr);

	set_tstamp(__LINE__, sched_clock());
	rq_lock_acquire(rq);
	set_tstamp(__LINE__, sched_clock());

	ESCA_FW_MEMCPY(&nr_resps, &rq->num_entries);
	if (!nr_resps) {
		goto rq_release;
	}

	set_tstamp(__LINE__, sched_clock());

	if (nr_resps > rq->max_entries) {
		pr_err("%s) nr_resps : %d, max_entreis : %d\n", __func__, nr_resps, rq->max_entries);
		ret = -2;
		goto rq_release;
	}

	set_tstamp(__LINE__, sched_clock());

	resps = ch->resps;
	p_resps = (volatile FW_IPC_RESP **)ch->p_resps;

	if (!resps || !p_resps) {
		ret = -3;
		goto rq_release;
	}

	if (esca_fw_get_addr(esca, &val, (u32 *)&rq->head.next)) {
		ret = -4;
		goto rq_release;
	}

	set_tstamp(__LINE__, sched_clock());

	do {
		if (val == fw_rq_addr) {
			ret = -5;
			goto rq_release;
		}
		r = (volatile FW_IPC_RESP *)(esca->sram_base + val);
		for (int j = 0; j < ipc->hw.payload_size; j++)
			ESCA_FW_MEMCPY(&resps[i].data[j], &r->data[j]);
		p_resps[i] = r;
		if (esca_fw_get_addr(esca, &val, (u32 *)&r->rq_entry.next)) {
			ret = -6;
			goto rq_release;
		}
		i++;
	} while (i < nr_resps);

	set_tstamp(__LINE__, sched_clock());

	ESCA_FW_MEMSET(&rq->num_entries, 0);
	set_tstamp(__LINE__, sched_clock());
	ESCA_FW_MEMSET(&rq->head.prev, fw_rq_addr);
	set_tstamp(__LINE__, sched_clock());
	ESCA_FW_MEMSET(&rq->head.next, fw_rq_addr);

	set_tstamp(__LINE__, sched_clock());
	/* Dequeue */
	for (i = 0; i < nr_resps; i++) {
		writel(MASTER_RECEIVED, &p_resps[i]->master_received);
	}
	set_tstamp(__LINE__, sched_clock());

rq_release:
	rq_lock_release(rq);
	set_tstamp(__LINE__, sched_clock());

	if (sched_clock() > rx_start + 3000000)
		print_tstamp();

	if (ret)
		goto err;

	if (ch->ipc_callback) {
		for (i = 0; i < nr_resps; i++)
			ch->ipc_callback((u32*)resps[i].data, ipc->hw.payload_size);
	}
err:
	if (ret) {
		pr_err("%s) ret: %d\n", __func__, ret);
		goto out;
	}

out:
	spin_unlock_irqrestore(&ch->lock, flags);
	return ret;
}

static void esca_ipc_handle_wait(struct esca_ipc_info *ipc, u32 ch_id)
{
	struct esca_ipc_ch *ch = &ipc->ch[ch_id];
	struct esca_ipc_resp *r;

	spin_lock(&ch->lock);
	list_for_each_entry(r, &ch->wait_list, entry) {
		if (!r->fw_info || !r->fw_info->slave_responded)
			continue;

		if (esca_fw_is_equal((u32 *)&r->fw_info->slave_responded, SLAVE_RESPONDED)) {
			r->k_complete = sched_clock();
			complete(&r->wait);
		}
	}
	spin_unlock(&ch->lock);
}

int esca_ipc_send_data(unsigned int ch_id, struct ipc_config *cfg)
{
	struct esca_info *esca;
	struct esca_ipc_info *ipc;
	unsigned int _ch_id;
	struct esca_ipc_ch *ch = NULL;
	struct esca_ipc_resp resp;
	unsigned long flags;
	int ret = 0;

	resp.fw_info = NULL;
	resp.k_tx_start = resp.k_tx_end = resp.k_rx_start = resp.k_rx_end = 0;

	esca = GET_ESCA_LAYER_BY_CH(ch_id);
	if (!esca || !esca->ipc.hw.base || !esca->ipc.ch) {
		ret = -1;
		goto err;
	} else if (!cfg || !cfg->cmd) {
		ret = -2;
		goto err;
	}

	ipc = &esca->ipc;
	_ch_id = ch_id & ESCA_IPC_CH_MASK;
	if (_ch_id >= ipc->num_ch) {
		cfg->cmd[0] &= ~(VCH_ID_MASK << VCH_ID_SHIFT);
		cfg->cmd[0] |= ((_ch_id & VCH_ID_MASK) << VCH_ID_SHIFT);
		_ch_id = VCH_ID;
	}
	ch = &ipc->ch[_ch_id];

	resp.ch_id = _ch_id;

	ret = esca_ipc_tx(ipc, &resp, cfg->cmd);
	if (ret) {
		ret = -4;
		goto err;
	}

	if (ch->prop & IPCF_ASYNC)
		goto free;

	ret = esca_ipc_rx_sync(ipc, &resp, cfg->cmd);
	if (ret) {
		ret = -6;
		goto err;
	}
	
	esca_ktime_sram_sync();

free:
	if (ch->prop == IPC_IRQSYNC_CH) {
		spin_lock_irqsave(&ch->lock, flags);
		list_del(&resp.entry);
		spin_unlock_irqrestore(&ch->lock, flags);
	}
err:
	if (ret) {
		pr_err("%s) ret: %d\n", __func__, ret);
		pr_err("%s) tx_start_time = %llu, tx_end_time = %llu\n", __func__, resp.k_tx_start, resp.k_tx_end);
		pr_err("%s) rx_start_time = %llu, rx_end_time = %llu\n", __func__, resp.k_rx_start, resp.k_rx_end);
		pr_err("%s) esca fw addr = 0x%llx", __func__, (u64)resp.fw_info);
		if (resp.fw_info)
			pr_err("%s) [ESCA] t_start = 0x%x, t_end = 0x%x, now = 0x%x\n", __func__, resp.fw_info->t_start, resp.fw_info->t_end, esca_get_gptimer());
		esca_ramdump();
		dump_stack();
		mdelay(10);
		dbg_snapshot_expire_watchdog_with_msg("ESCA IPC TIMEOUT");
	}

	return ret;
}
EXPORT_SYMBOL_GPL(esca_ipc_send_data);

static irqreturn_t esca_ipc_irq_handler(int irq, void *data)
{
	struct esca_ipc_info *ipc;
	struct esca_ipc_hw *hw;
	struct esca_info *slave_esca;
	u32 status = 0;

	ipc = data;
	if (!ipc)
		return IRQ_NONE;

	hw = &ipc->hw;
	if (!hw->base)
		return IRQ_NONE;

	status = esca_ipc_hw_get_pend(hw);
	esca_ipc_hw_clr_irq(hw, status);

	for (int i = 0; i < ipc->num_ch; i++) {
		if (!(status & (1 << i)))
			continue;

		if (ipc->ch[i].prop & IPCF_ASYNC) {
			if (esca_ipc_rx_async(ipc, i))
				return IRQ_NONE;
		} else if (ipc->ch[i].prop & IPCF_IRQ) {
			esca_ipc_handle_wait(ipc, i);
		}

		if (ipc->ch[i].is_master) {
			slave_esca = GET_ESCA_LAYER_BY_CH(ipc->ch[i].slave_ch_id);
			if (esca_ipc_rx_async(&slave_esca->ipc, ipc->ch[i].slave_ch_id & ESCA_IPC_CH_MASK))
				return IRQ_NONE;
		}
	}

	return IRQ_HANDLED;
}

static irqreturn_t esca_ipc_irq_handler_thread(int irq, void *data)
{
	return IRQ_HANDLED;
}

bool is_esca_ipc_busy(unsigned ch_id)
{
	struct esca_info *esca;
	unsigned int _ch_id;
	u32 val;

	esca = GET_ESCA_LAYER_BY_CH(ch_id);
	if (!esca || !esca->ipc.fw_info)
		return false;

	_ch_id = ch_id & ESCA_IPC_CH_MASK;
	if (_ch_id >= esca->ipc.fw_info->num_channels)
		return false;

	ESCA_FW_MEMCPY(&val, &esca->ipc.ch[_ch_id].fw_info->pend_req_cnt);	

	return !!val;
}
EXPORT_SYMBOL_GPL(is_esca_ipc_busy);

static int esca_ipc_die_handler(struct notifier_block *nb,
		unsigned long l, void *buf)
{
	int esca_stop_log_req = get_esca_stop_log_req();
	if (esca_stop_log_req)
		esca_stop_log();
	return NOTIFY_DONE;
}

static struct notifier_block nb_die_block = {
	.notifier_call = esca_ipc_die_handler,
};

static struct notifier_block nb_panic_block = {
	.notifier_call = esca_ipc_die_handler,
	.priority = INT_MAX,
};

static s32 esca_ipc_hw_init(struct esca_info *esca)
{
	s32 ret = 0;
	struct device_node *np = esca->dev->of_node;
	struct esca_ipc_info *ipc = &esca->ipc;
	struct esca_ipc_hw *hw = &ipc->hw;
	/* ESCA FW data */
	FW_IPC_INFO *fw_ipc;
	FW_IPC_DOMAIN *fw_ipcd;
	u32 fw_val = 0;
	
	hw->irq = irq_of_parse_and_map(np, 0);
	if (!hw->irq) {
		ret = -1;
		goto err;
	}
	ret = devm_request_threaded_irq(esca->dev, hw->irq,
					esca_ipc_irq_handler,
					esca_ipc_irq_handler_thread,
					IRQF_ONESHOT, dev_name(esca->dev), ipc);
	if (ret < 0) {
		ret = -2;
		goto err;
	}

	esca->sec_size = get_esca_secure_size(esca->layer);
	esca->nsec_size = get_esca_nonsecure_size(esca->layer);

	if (esca_fw_get_addr(esca, &fw_val, &esca->initdata->ipc)) {
		ret = -3;
		goto err;
	}
	fw_ipc = (FW_IPC_INFO *)(esca->sram_base + fw_val);

	if (esca_fw_get_addr(esca, &fw_val, &fw_ipc->domains)) {
		ret = -4;
		goto err;
	}
	fw_ipcd = (FW_IPC_DOMAIN *)(esca->sram_base + fw_val);
	fw_ipcd = &fw_ipcd[ESCA_IPC_DOMID__AP];
	ipc->fw_info = fw_ipcd;

	ESCA_FW_MEMCPY(&hw->payload_size, &fw_ipcd->payload_size);
	esca_ipc_hw_get_fwinfo(&hw->fw_info, &fw_ipcd->hw);

	hw->fw_info.polarity = !hw->fw_info.polarity;
	hw->fw_info.base_addr -= GREBE_REMAP_OFFSET; //changed APM side window to AP window
	hw->base = devm_ioremap(esca->dev, hw->fw_info.base_addr, SZ_4K);
	if (IS_ERR(hw->base)) {
		ret = -5;
		goto err;
	}

	spin_lock_init(&hw->lock);

err:
	if (ret)
		dev_err(esca->dev, "%s) ret : %d\n", __func__, ret);

	return ret;
}

static s32 esca_ipc_ch_init(struct esca_info *esca)
{
	s32 ret = 0;
	struct esca_ipc_info *ipc = &esca->ipc;
	/* ESCA FW data */
	FW_IPC_CH *fw_ipc_ch;
	FW_IPC_RQ *rq;
	u32 fw_val = 0, fw_rq_addr = 0;

	if (esca_fw_get_addr(esca, &fw_val, &ipc->fw_info->channels)) {
		ret = -1;
		goto err;
	}
	fw_ipc_ch = (FW_IPC_CH *)(esca->sram_base + fw_val);
	ESCA_FW_MEMCPY(&ipc->num_ch, &ipc->fw_info->num_channels);
	ipc->ch = devm_kzalloc(esca->dev,
				sizeof(struct esca_ipc_ch) * ipc->num_ch,
				GFP_KERNEL);
	if (!ipc->ch) {
		ret = -2;
		goto err;
	}

	for (int i = 0; i < ipc->num_ch; i++) {
		ipc->ch[i].fw_info = &fw_ipc_ch[i];
		ESCA_FW_MEMCPY(&ipc->ch[i].prop, &fw_ipc_ch[i].flag);

		spin_lock_init(&ipc->ch[i].lock);
		INIT_LIST_HEAD(&ipc->ch[i].wait_list);

		if (!esca_fw_get_addr(esca, &fw_rq_addr, &ipc->ch[i].fw_info->queue)) {
			rq = (FW_IPC_RQ *)(esca->sram_base + fw_rq_addr);
			ipc->ch[i].resps = devm_kzalloc(esca->dev,
					sizeof(FW_IPC_RESP) * rq->max_entries,
					GFP_KERNEL);
			if (!ipc->ch[i].resps) {
				dev_err(esca->dev, "%s) ch_id(%d) resps alloc error\n", __func__, i);
				ret = -3;
				goto err;
			}

			ipc->ch[i].p_resps = devm_kzalloc(esca->dev,
					sizeof(FW_IPC_RESP *) * rq->max_entries,
					GFP_KERNEL);
			if (!ipc->ch[i].p_resps) {
				dev_err(esca->dev, "%s) ch_id(%d) p_resps alloc error\n", __func__, i);
				ret = -4;
				goto err;
			}

		}

		esca_ipc_hw_clr_irq(&ipc->hw, (1 << i));
	}

err:
	if (ret)
		dev_err(esca->dev, "%s) ret : %d\n", __func__, ret);

	return ret;
}

static s32 esca_ipc_misc_init(struct esca_info *esca)
{
	s32 ret = 0;
	u32 task_info_addr = 0;
	struct esca_ipc_info *ipc = &esca->ipc;
	struct task_info *task_info;

	if (esca->layer == ESCA_MBOX__PHY) {
		register_die_notifier(&nb_die_block);
		atomic_notifier_chain_register(&panic_notifier_list, &nb_panic_block);
		exynos_reboot_register_esca_ops(exynos_esca_reboot);
	}

	if (esca_fw_get_addr(esca, &task_info_addr, &esca->initdata->task_info)) {
		ret = -1;
		goto err;
	}
	task_info = (struct task_info *)(esca->sram_base + task_info_addr);
	if (task_info->dl_warn_us)
		ipc->timeout = task_info->dl_warn_us * 2000;
	else
		ipc->timeout = IPC_TIMEOUT;
err:
	if (ret)
		dev_err(esca->dev, "%s) ret : %d\n", __func__, ret);

	return ret;
}

int esca_ipc_init(struct platform_device *pdev)
{
	int ret = 0;
	struct device_node *np = pdev->dev.of_node;
	struct esca_info *esca;
	struct timespec64 ts;
	const __be32 *prop;
	unsigned int len, val;

	prop = of_get_property(np, "esca-layer", &len);
	if (!prop) {
		dev_err(&pdev->dev, "esca-layer property is missing\n");
		return -ENODEV;
	}
	val = be32_to_cpup(prop);
	esca = get_exynos_esca(val);

	if (esca->layer == ESCA_LAYER__APP)
		ESCA_MBOX__APP = esca->layer;
	else
		ESCA_MBOX__PHY = esca->layer;

	ret = esca_ipc_hw_init(esca);
	if (ret) {
		ret = -1;
		goto err;
	}

	ret = esca_ipc_ch_init(esca);
	if (ret) {
		ret = -2;
		goto err;
	}

	ret = esca_ipc_misc_init(esca);
	if (ret) {
		ret = -3;
	}

	if (esca->layer == ESCA_MBOX__PHY && !esca_ap_magic.value) {
		ktime_get_real_ts64(&ts);
		esca_ap_magic.value = hash_32((u32)(ts.tv_sec ^ ts.tv_nsec ^ current->pid), 32);

		snprintf(esca_ap_magic.msg, sizeof(esca_ap_magic.msg), "ESCA_AP_MAGIG 0x%08x VER", esca_ap_magic.value);
		snprintf(esca->initdata->esca_ap_magic, sizeof(esca_ap_magic.msg), "ESCA_AP_MAGIC 0x%08x VER", esca_ap_magic.value);
	}

err:
	if (ret)
		dev_err(esca->dev, "%s) ret: %d\n", __func__, ret);

	return ret;
}
