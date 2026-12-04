// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2018-2019, Samsung Electronics.
 *
 */

#include <asm/cacheflush.h>
#include <net/ip.h>
#include <net/ipv6.h>
#include <net/ip6_checksum.h>
#include <net/udp.h>
#include <net/tcp.h>
#include <soc/samsung/shm_ipc.h>
#include "modem_prj.h"
#include "modem_utils.h"
#include "modem_ctrl.h"
#include "link_device_memory.h"
#include <soc/samsung/exynos-hsi-iommu-exp.h>
#include "link_device_pcie_iommu.h"
#include <linux/of.h>
#include <linux/of_platform.h>
#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
#include <soc/samsung/exynos-cpif-iommu.h>
#endif
#if IS_ENABLED(CONFIG_CPIF_DINET)
#include <soc/samsung/cpif_dinet.h>
#endif

static bool pktproc_check_hw_checksum(u8 status)
{
	if (unlikely(status & PKTPROC_STATUS_IGNR))
		return false;
	if (unlikely(!(status & PKTPROC_STATUS_IPCS) || !(status & PKTPROC_STATUS_TCPC)))
		return false;
	if (unlikely((status & PKTPROC_STATUS_IPCSF) || (status & PKTPROC_STATUS_TCPCF)))
		return false;

	return true;
}

static void pktproc_set_pktgen_checksum(struct pktproc_queue *q, u8 *data)
{
	unsigned int off;
	struct udphdr *uh;

	switch (data[0] & 0xF0) {
	case 0x40:
		off = sizeof(struct iphdr);
		break;
	case 0x60:
		off = sizeof(struct ipv6hdr);
		break;
	default:
		return;
	}

	uh = (struct udphdr *)(data + off);
	uh->check = htons(0x1234);
}

static ssize_t pktgen_gro_store(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	struct modem_ctl *mc = dev_get_drvdata(dev);
	struct link_device *ld = get_current_link(mc->iod);
	struct mem_link_device *mld = to_mem_link_device(ld);
	struct pktproc_adaptor *ppa = &mld->pktproc;
	unsigned int gro;
	int ret;

	ret = kstrtoint(buf, 0, &gro);
	if (ret)
		return -EINVAL;

	ppa->pktgen_gro = (gro > 0 ? true : false);

	return count;
}

static ssize_t pktgen_gro_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct modem_ctl *mc = dev_get_drvdata(dev);
	struct link_device *ld = get_current_link(mc->iod);
	struct mem_link_device *mld = to_mem_link_device(ld);
	struct pktproc_adaptor *ppa = &mld->pktproc;
	ssize_t count = 0;

	count += scnprintf(&buf[count], PAGE_SIZE - count, "pktgen gro:%d\n", ppa->pktgen_gro);

	return count;
}

#if IS_ENABLED(CONFIG_CPIF_DINET)
static ssize_t perftest_dinet_store(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	struct modem_ctl *mc = dev_get_drvdata(dev);
	struct link_device *ld = get_current_link(mc->iod);
	struct mem_link_device *mld = to_mem_link_device(ld);
	struct pktproc_adaptor *ppa = &mld->pktproc;
	unsigned int val;
	int ret;
	struct dinet_ctrl *dinet_ctl = get_dinet_ctrl();
	struct dinet_tuple_key tup_key;
	struct dinet_tuple *tup, *inv_tup = NULL;

	ret = kstrtoint(buf, 0, &val);
	if (ret || !dinet_ctl) {
		mif_err("failed to set dinet sysfs\n");
		return -EINVAL;
	}

	dinet_set_neigh_user(dinet_ctl);
	if (!dinet_ctl->neigh_user) {
		mif_info_limited("dinet neighbour not initialized\n");
		return -EINVAL;
	}

	tup_key.source = htons(5001);
	tup_key.dest = htons(5000);
	tup_key.src.addr = *(__be32 *) dinet_ctl->neigh_user->primary_key;
	tup_key.dst.addr = htonl(0xC0A80103);
	tup_key.protocol = IPPROTO_UDP;

	if (val > 0 && !ppa->perftest_dinet) {
		// Add perftest tuple
		tup = alloc_new_tuple(tup_key, 0x4);
	} else if (val == 0 && ppa->perftest_dinet) {
		// Delete perftest tuple
		tup = get_tuple_from_htable(tup_key);
		tup_key.source = tup_key.dest;
		tup_key.dest = htons(5001);
		tup_key.src.addr = tup_key.dst.addr;
		tup_key.dst.addr = *(__be32 *) dinet_ctl->neigh_user->primary_key;
		inv_tup = get_tuple_from_htable(tup_key);

		if (likely(tup && inv_tup)) {
			delete_dinet_tuple(tup);
			delete_dinet_tuple(inv_tup);
		}
	}

	ppa->perftest_dinet = (val > 0 ? true : false);
	return count;
}

static ssize_t perftest_dinet_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct modem_ctl *mc = dev_get_drvdata(dev);
	struct link_device *ld = get_current_link(mc->iod);
	struct mem_link_device *mld = to_mem_link_device(ld);
	struct pktproc_adaptor *ppa = &mld->pktproc;
	ssize_t count = 0;

	count += scnprintf(&buf[count], PAGE_SIZE - count, "perftest dinet:%d\n", ppa->perftest_dinet);

	return count;
}
#endif

#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
/*
 * Get a packet : On 32bit region
 */
static int pktproc_clear_data_addr(struct pktproc_queue *q)
{
	struct pktproc_desc *desc = q->desc;
	struct pktproc_adaptor *ppa = q->ppa;
	u32 fore;
	unsigned long flags;

	if (!ppa->use_netrx_mng) {
		mif_err_limited("Buffer manager is not set\n");
		return -EPERM;
	}
	spin_lock_irqsave(&q->lock, flags);

	fore = *q->fore_ptr;

	mif_info("Unmap buffer from %d to %d\n", q->done_ptr, fore);

	while (fore != q->done_ptr) {
		if (ppa->buff_rgn_cached && !ppa->use_hw_iocc && q->dma_addr[q->done_ptr]) {
			dma_unmap_single_attrs(ppa->dev, q->dma_addr[q->done_ptr],
					ppa->max_packet_size, DMA_FROM_DEVICE, 0);
			q->dma_addr[q->done_ptr] = 0;
		}
		desc[q->done_ptr].cp_data_paddr = 0;
		q->done_ptr = circ_new_ptr(q->num_desc, q->done_ptr, 1);
	}

	memset(desc, 0, q->desc_size);

	cpif_init_netrx_mng(q->manager);

	spin_unlock_irqrestore(&q->lock, flags);

	return 0;
}

#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
static u64 cpif_pcie_convert_cp_addr(u64 from, u64 from_base, u64 to_base)
{
	return to_base + (from - from_base);
}
#endif

static int pktproc_fill_data_addr(struct pktproc_queue *q)
{
	struct pktproc_desc *desc = q->desc;
	struct pktproc_adaptor *ppa = q->ppa;
	u32 space;
	u32 fore;
	int i, ret = 0;
	unsigned long flags;

	if (!ppa->use_netrx_mng) {
		mif_err_limited("Buffer manager is not set\n");
		return -EPERM;
	}

	spin_lock_irqsave(&q->lock, flags);

	fore = *q->fore_ptr;
	space = circ_get_space(q->num_desc, fore, q->done_ptr);
	pp_debug("Q%d:%d/%d/%d Space:%d\n",
		q->q_idx, fore, *q->rear_ptr, q->done_ptr, space);

	// If use pdesc mode, set_pageref should be true
	if (!(q->manager->data_pool->page_alloc_complete))
		cpif_page_pool_continue(NETRX_POOL_PAGE_SIZE, q->manager->data_pool, false);

	for (i = 0; i < space; i++) {
		struct cpif_addr_pair *addrpair = cpif_map_rx_buf(q->manager, fore);

		if (unlikely(!addrpair)) {
			mif_err_limited("skb alloc error due to no memory\n");
			q->stat.err_bm_nomem++;
			ret = -ENOMEM;
			goto done;
		}

#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
		/* convert cp_addr from pcie base to cp base */
		addrpair->cp_addr = cpif_pcie_convert_cp_addr(addrpair->cp_addr,
				ppa->buff_pbase, q->cp_buff_pbase);
#endif

		if (ppa->buff_rgn_cached && !ppa->use_hw_iocc) {
			q->dma_addr[fore] = dma_map_single_attrs(ppa->dev,
					(u8 *)addrpair->ap_addr + ppa->skb_padding_size,
					ppa->max_packet_size, DMA_FROM_DEVICE, 0);
			if (dma_mapping_error(ppa->dev, q->dma_addr[fore])) {
				mif_err_limited("dma_map_single_attrs() failed\n");
				q->dma_addr[fore] = 0;
				ret = -ENOMEM;
				goto done;
			}
		}

		desc[fore].cp_data_paddr = addrpair->cp_addr + ppa->skb_padding_size;

		if (fore == 0)
			desc[fore].control |= (1 << 7);	/* HEAD */

		if (fore == (q->num_desc - 1))
			desc[fore].control |= (1 << 3);	/* RINGEND */

		if (unlikely(desc[fore].reserved0 != 0)) { /* W/A to detect mem poison */
			mif_err("mem poison:0x%llX r0:%d c:%d s:%d l%d cl%d r1:%d\n",
					desc[fore].cp_data_paddr, desc[fore].reserved0,
					desc[fore].control, desc[fore].status,
					desc[fore].lro, desc[fore].clat, desc[fore].reserved1);
			panic("memory poison\n");
		}
		fore = circ_new_ptr(q->num_desc, fore, 1);
	}

	pp_debug("Q:%d fore/rear/done:%d/%d/%d\n",
			q->q_idx, fore, *q->rear_ptr, q->done_ptr);

done:
	*q->fore_ptr = fore;
	spin_unlock_irqrestore(&q->lock, flags);

	return ret;
}
#endif /* end of !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC) */

static int pktproc_update_fore_ptr(struct pktproc_queue *q, u32 count)
{
	int ret = 0;
	unsigned long flags;

	if (!count)
		return 0;
#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	if (q->ppa->buff_rgn_cached) {
		ret = q->alloc_rx_buf(q);
		if (ret)
			mif_err_limited("alloc_rx_buf() error %d Q%d\n", ret, q->q_idx);
	} else {
		spin_lock_irqsave(&q->lock, flags);
		*q->fore_ptr = circ_new_ptr(q->num_desc, *q->fore_ptr, count);
		spin_unlock_irqrestore(&q->lock, flags);
	}
#else
	spin_lock_irqsave(&q->lock, flags);
	*q->fore_ptr = circ_new_ptr(q->num_desc, *q->fore_ptr, count);
	spin_unlock_irqrestore(&q->lock, flags);
#endif


	return ret;
}

static bool is_desc_valid(struct pktproc_queue *q, struct pktproc_desc *desc)
{
	if (desc->length > q->ppa->max_packet_size) {
		mif_err_limited("Length is invalid:%d\n", desc->length);
		q->stat.err_len++;
		return false;
	}

	return true;
}

#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
static u8 *get_packet_vaddr(struct pktproc_queue *q, struct pktproc_desc *desc, u32 idx)
{
	u8 *ret;
	struct pktproc_adaptor *ppa = q->ppa;
	struct link_device *ld = &q->mld->link_dev;

	if (q->manager) {
		if (desc->cp_data_paddr !=
				(q->manager->apair_arr[idx].cp_addr + ppa->skb_padding_size)) {
			mif_err("address miss: cp_paddr: 0x%llx, address_pair_cp: 0x%llx idx: %u\n",
				desc->cp_data_paddr, q->manager->apair_arr[idx].cp_addr, idx);
			ld->link_trigger_cp_crash(q->mld, CRASH_REASON_MIF_RX_BAD_DATA,
				"PKTPROC_DL cp_paddr region broken");
			q->stat.err_addr++;
			return NULL;
		}

#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
		/* convert cp base to pcie base for iommu unmap */
		q->manager->apair_arr[idx].cp_addr =
			cpif_pcie_convert_cp_addr(q->manager->apair_arr[idx].cp_addr,
					q->cp_buff_pbase, ppa->buff_pbase);
#endif

		ret = (u8 *)cpif_unmap_rx_buf(q->manager, idx);
		if (!ret) {
			mif_err_limited("invalid data address. null given\n");
			q->stat.err_addr++;
			return NULL;
		}
	} else {
#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
		unsigned long src_paddr = desc->cp_data_paddr - q->cp_buff_pbase +
				q->q_buff_pbase - ppa->skb_padding_size;

		ret = (u8 *)q->ioc.pf_buf[q->done_ptr];
		cpif_pcie_iommu_try_ummap_va(q, src_paddr, ret, q->done_ptr);
#else
		ret = desc->cp_data_paddr - q->cp_buff_pbase +
				q->q_buff_vbase - ppa->skb_padding_size;

		if ((ret < q->q_buff_vbase) || (ret > q->q_buff_vbase + q->q_buff_size)) {
			mif_err_limited("Data address is invalid:%pK data:%pK size:0x%08x\n",
					ret, q->q_buff_vbase, q->q_buff_size);
			q->stat.err_addr++;
			return NULL;
		}
#endif
	}

	ret += ppa->skb_padding_size;

	if (ppa->buff_rgn_cached && !ppa->use_hw_iocc && q->dma_addr[q->done_ptr]) {
		dma_unmap_single_attrs(ppa->dev, q->dma_addr[q->done_ptr],
					ppa->max_packet_size, DMA_FROM_DEVICE, 0);
		q->dma_addr[q->done_ptr] = 0;
	}

	return ret;
}
#endif /* end of !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC) */

static struct sk_buff *cpif_build_skb(struct pktproc_queue *q, u8 *src, u16 len, u16 front_pad_size)
{
	struct sk_buff *skb;

	if (q->manager) {
		skb = napi_build_skb(src - front_pad_size, SKB_DATA_ALIGN(front_pad_size + len)
					+ SKB_DATA_ALIGN(sizeof(struct skb_shared_info)));
		if (unlikely(!skb))
			goto error;

		skb_reserve(skb, front_pad_size);
	} else {
#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
		skb = napi_build_skb(src - front_pad_size, SKB_DATA_ALIGN(len +
					front_pad_size + SKB_DATA_ALIGN(sizeof(struct skb_shared_info))));
		if (unlikely(!skb))
			goto error;

		skb_reserve(skb, front_pad_size);
#elif IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
		skb = napi_build_skb(src - front_pad_size, q->ppa->true_packet_size);
		if (unlikely(!skb))
			goto error;

		skb_reserve(skb, front_pad_size);
#else
		skb = napi_alloc_skb(q->napi_ptr, len);
		if (unlikely(!skb))
			goto error;

		skb_copy_to_linear_data(skb, src, len);
#endif
	}

	skb_put(skb, len);

	return skb;

error:
	mif_err_limited("getting skb failed\n");

	q->stat.err_nomem++;
	if (q->manager && !q->manager->already_retrieved)
		q->manager->already_retrieved = src;

	return NULL;
}

#if IS_ENABLED(CONFIG_CP_PKTPROC_LRO)
static u32 cpif_get_headlen(struct sk_buff *skb)
{
	u32 headlen;
	struct iphdr *iph = (struct iphdr *)skb->data;
	struct ipv6hdr *ipv6h;
	struct tcphdr *th = NULL;

	if (iph->version == 6) {
		ipv6h = (struct ipv6hdr *)skb->data;
		headlen = sizeof(struct ipv6hdr);
		if (ipv6h->nexthdr == NEXTHDR_TCP) {
			th = (struct tcphdr *)(skb->data + headlen);
			headlen += th->doff * 4;
		} else /* UDP */
			headlen += sizeof(struct udphdr);
	} else { /* ipv4 */
		headlen = sizeof(struct iphdr);
		if (iph->protocol == IPPROTO_TCP) {
			th = (struct tcphdr *)(skb->data + headlen);
			headlen += th->doff * 4;
		} else
			headlen += sizeof(struct udphdr);
	}

	return headlen;
}

static void finish_up_lro(struct sk_buff *skb)
{
	u32 headlen;
	struct iphdr *iph = (struct iphdr *)skb->data;
	struct ipv6hdr *ipv6h;
	struct tcphdr *th = NULL;
	struct udphdr *uh = NULL;
	int net_len;

	if (iph->version == 6) {
		ipv6h = (struct ipv6hdr *)skb->data;
		headlen = sizeof(struct ipv6hdr);
		net_len = ntohs(ipv6h->payload_len);
		if (ipv6h->nexthdr == NEXTHDR_TCP) {
			th = (struct tcphdr *)(skb->data + headlen);
			th->check = ~tcp_v6_check(net_len, &ipv6h->saddr, &ipv6h->daddr, 0);
			skb_shinfo(skb)->gso_type |= SKB_GSO_TCPV6;
		} else { /* UDP */
			uh = (struct udphdr *)(skb->data + headlen);
			uh->check = ~udp_v6_check(net_len, &ipv6h->saddr, &ipv6h->daddr, 0);
			skb_shinfo(skb)->gso_type |= SKB_GSO_UDP_L4;
		}
	} else { /* ipv4 */
		headlen = sizeof(struct iphdr);
		net_len = ntohs(iph->tot_len) - headlen;
		if (iph->protocol == IPPROTO_TCP) {
			th = (struct tcphdr *)(skb->data + headlen);
			th->check = ~tcp_v4_check(net_len, iph->saddr, iph->daddr, 0);
			skb_shinfo(skb)->gso_type |= SKB_GSO_TCPV4;
		} else {
			uh = (struct udphdr *)(skb->data +headlen);
			uh->check = ~udp_v4_check(net_len, iph->saddr, iph->daddr, 0);
			skb_shinfo(skb)->gso_type |= SKB_GSO_UDP_L4;
		}
	}

	if (th) {
		skb->csum_start = (unsigned char *)th - skb->head;
	        skb->csum_offset = offsetof(struct tcphdr, check);

	} else { /* uh */
		skb->csum_start = (unsigned char *)uh - skb->head;
		skb->csum_offset = offsetof(struct udphdr, check);
	}

	skb->ip_summed = CHECKSUM_PARTIAL;
}

static void modify_lro_len(u32 target_len, unsigned char *src)
{
	struct iphdr *iph = (struct iphdr *)src;
	struct ipv6hdr *ipv6h;
	struct udphdr *uh = NULL;
	u32 headlen;
	int net_len;

	if (iph->version == 4) {
		headlen = sizeof(struct iphdr);
		net_len = target_len - headlen;
		iph->tot_len = htons(target_len);
		if (iph->protocol == IPPROTO_UDP) {
			uh = (struct udphdr *)(src + sizeof(struct iphdr));
			uh->len = htons(net_len);
		}
	} else { /* ip version 6 */
		ipv6h = (struct ipv6hdr *)src;
		headlen = sizeof(struct ipv6hdr);
		net_len = target_len - headlen;
		ipv6h->payload_len = htons(net_len);
		if (ipv6h->nexthdr == NEXTHDR_UDP) {
			uh = (struct udphdr *)(src + headlen);
			uh->len = htons(net_len);
		}
	}
}
#endif /* end of CONFIG_CP_PKTPROC_LRO */

static int pktproc_get_pkt(struct pktproc_queue *q, struct sk_buff **new_skb)
{
	int ret = 0;
	u16 len = 0;
	u8 ch_id;
	/* It will be the start of skb->data */
	u8 *src = 0;
#if IS_ENABLED(CONFIG_CP_PKTPROC_LRO)
	struct iphdr *iph;
	struct sk_buff *skb_head;
	struct skb_shared_info *pinfo_head;
	struct pktproc_lro_stream *stream;
	bool continue_lro = false;
#endif
	struct pktproc_adaptor *ppa = q->ppa;
	struct sk_buff *skb = NULL;
	struct pktproc_desc desc_done_ptr = q->desc[q->done_ptr];
	struct link_device *ld = &q->mld->link_dev;
	bool csum = false;
#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	int page_idx = 0;
#endif
	bool need_page_ref_dec = false;

	if (!pktproc_check_active(ppa, q->q_idx)) {
		mif_err_limited("Queue %d not activated\n", q->q_idx);
		return -EACCES;
	}

	if (!is_desc_valid(q, &desc_done_ptr)) {
		ret = -EINVAL;
		goto rx_error_on_desc;
	}

#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	src = (u8 *)get_ap_vaddr(ppa->pmanager, desc_done_ptr.cp_data_paddr, true, &page_idx,
			q->done_ptr);
#else
	src = get_packet_vaddr(q, &desc_done_ptr, q->done_ptr);
#endif
	if (!src) {
		ret = -EINVAL;
		goto rx_error_on_desc;
	}

	if (desc_done_ptr.itg == 1) {
		q->stat.err_itg++;
		need_page_ref_dec = true;
		goto rx_error_drop;
	}

	len = desc_done_ptr.length;
	ch_id = desc_done_ptr.channel_id;
	csum = pktproc_check_hw_checksum(desc_done_ptr.status);
	if (!csum)
		q->stat.err_csum++;
	if (unlikely(ppa->pktgen_gro)) {
		pktproc_set_pktgen_checksum(q, src);
		csum = true;
	}

	pp_debug("Q:%d done_ptr:%d len:%d ch_id:%d src:%pK csum:%d\n",
			q->q_idx, q->done_ptr, len, ch_id, src, csum);

#ifdef PKTPROC_DEBUG_PKT
	pr_buffer("desc", (char *)&desc_done_ptr, (size_t)sizeof(struct pktproc_desc),
			(size_t)sizeof(struct pktproc_desc));
	pr_buffer("pktproc", (char *)src, (size_t)len, (size_t)40);
#endif

#if IS_ENABLED(CONFIG_CP_PKTPROC_LRO)
	/* guaranteed that only TCP/IP, UDP/IP in this case */
	if (desc_done_ptr.lro == (LRO_MODE_ON | LRO_PACKET | LRO_FIRST_SEG)) {
		/* the first segment of LRO packet */
		u32 hdr_len;

		stream = &q->lro_stream[desc_done_ptr.lro_q_idx];

		if (!stream->empty) { /* SW W/A for HW bug caused by duplicate pkt */
			struct iphdr *iph;

			skb_head = stream->skb;
			iph = (struct iphdr *)skb_head->data;
			mif_err("stream %u is not empty: skb_len: %u protocol: %u\n",
					desc_done_ptr.lro_q_idx, stream->skb->len,
					iph->protocol);
			/* HW couldn't change header, SW fix instead */
			modify_lro_len(skb_head->len, skb_head->data);
			pinfo_head = skb_shinfo(skb_head);
			stream->bypass_lro = true;
			continue_lro = true;
			goto flush; /* need to flush LRO first */
		}
restart_lro:
		skb = cpif_build_skb(q, src, len, ppa->skb_padding_size);
		if (unlikely(!skb)) {
			ret = -ENOMEM;
			goto rx_error;
		}

		hdr_len = cpif_get_headlen(skb);
		skb_shinfo(skb)->gso_size = skb->len - hdr_len;
		skb_shinfo(skb)->gso_segs = 1;
		skb_frag_list_init(skb);
		skb->csum_level = 1;

		stream->empty = false;
		stream->skb = skb;
		stream->bypass_lro = false;
		skb = NULL;
	} else if (desc_done_ptr.lro & (LRO_MID_SEG | LRO_LAST_SEG)){
		/* turns out to be the middle or last of LRO packet*/
		struct skb_shared_info *pinfo;

		stream = &q->lro_stream[desc_done_ptr.lro_q_idx];

		if (stream->bypass_lro) /* should bypass since gathering broked*/
			goto non_lro;

		skb_head = stream->skb;
		if (!skb_head) {
			mif_err("skb_head is null\n");
			need_page_ref_dec = true;
			goto rx_error_drop;
		}
		pinfo_head = skb_shinfo(skb_head);

		if (stream->empty) {
			mif_err("stream#%d is empty.\n", desc_done_ptr.lro_q_idx);
			ret = -EINVAL;
			need_page_ref_dec = true;
			goto rx_error_drop;
		}

		src += desc_done_ptr.lro_head_offset;
		len -= desc_done_ptr.lro_head_offset;

		if (pinfo_head->gso_size != len) {
			stream->bypass_lro = true;
			src -= desc_done_ptr.lro_head_offset;
			len += desc_done_ptr.lro_head_offset;
			modify_lro_len(skb_head->len, skb_head->data);
			goto flush; /* need to flush LRO first */
		}
		if (stream->last)
			skb = stream->last;
		else /* no skb in frag_list yet */
			skb = skb_head;

		pinfo = skb_shinfo(skb);
		if (pinfo->nr_frags < MAX_SKB_FRAGS) {
			struct page *page;
			skb_frag_t *frag = &pinfo->frags[pinfo->nr_frags];

			page = virt_to_head_page(src);

			skb_frag_fill_page_desc(frag, page,
				src - (u8 *)page_address(page), len);
			pinfo->nr_frags++;
			if(skb != skb_head) {
				skb->truesize += len;
				skb->data_len += len;
				skb->len += len;
			}
			skb_head->truesize += len;
			skb_head->data_len += len;
			skb_head->len += len;
			skb_shinfo(skb_head)->gso_segs += 1;
		} else { /* need to generate new skb, and put it to fraglist */
			skb = cpif_build_skb(q, src, len,
					q->ppa->skb_padding_size +
					desc_done_ptr.lro_head_offset);
			if (unlikely(!skb)) {
				ret = -ENOMEM;
				goto rx_error;
			}

			if (stream->last) { /* fraglist already exists */
				stream->last->next = skb;
			} else /* skb is the first one to put in frag_list of LRO packet */
				skb_shinfo(skb_head)->frag_list = skb;
			stream->last = skb;
			skb_head->data_len += skb->len;
			skb_head->truesize += skb->truesize;
			skb_head->len += skb->len;
			skb_shinfo(skb_head)->gso_segs += 1;
		}

		if (desc_done_ptr.lro & LRO_LAST_SEG) {
flush:
			if (pinfo_head->gso_segs != 1)
				finish_up_lro(skb_head);
			iph = (struct iphdr *)skb_head->data;
			if (iph->version == 4) /* ipv4 checksum will be done in kernel */ {
				iph->check = 0;
				if (likely(iph->ihl <= sizeof(struct iphdr) + MAX_IPOPTLEN))
					iph->check = ip_fast_csum((unsigned char *)iph, iph->ihl);
			}
			csum = true; /* regardless of pktproc csums status, its always true */
			skb = skb_head;
			stream->empty = true;
			stream->skb = NULL;
			stream->last = NULL;
			q->stat.lro_cnt++;
			if (stream->bypass_lro) {
				if (pinfo_head->gso_segs == 1) { /* disable LRO */
					skb_shinfo(skb)->gso_size = 0;
					skb_shinfo(skb)->gso_segs = 0;
				}

				if (ppa->use_exclusive_irq)
					skb_record_rx_queue(skb, q->q_idx);

				/* Set priv */
				skbpriv(skb)->lnk_hdr = 0;
				skbpriv(skb)->sipc_ch = ch_id;
				skbpriv(skb)->iod = link_get_iod_with_channel(ld, ch_id);
				skbpriv(skb)->ld = ld;
				skbpriv(skb)->napi = q->napi_ptr;

				ret++;
				q->mld->pass_skb_to_net(q->mld, skb);
				if (continue_lro)
					goto restart_lro;
				else
					goto non_lro;
			}

		} else
			skb = NULL;
	} else {
non_lro:
		skb = cpif_build_skb(q, src, len, ppa->skb_padding_size);
		if (unlikely(!skb)) {
			ret = -ENOMEM;
			goto rx_error;
		}
	}
#else
	skb = cpif_build_skb(q, src, len, ppa->skb_padding_size);
	if (unlikely(!skb)) {
		ret = -ENOMEM;
		goto rx_error;
	}
#endif

	if (skb) {
		if (csum && skb->ip_summed != CHECKSUM_PARTIAL)
			skb->ip_summed = CHECKSUM_UNNECESSARY;

		if (ppa->use_exclusive_irq)
			skb_record_rx_queue(skb, q->q_idx);

		/* Set priv */
		skbpriv(skb)->lnk_hdr = 0;
		skbpriv(skb)->sipc_ch = ch_id;
		skbpriv(skb)->iod = link_get_iod_with_channel(ld, ch_id);
		skbpriv(skb)->ld = ld;
		skbpriv(skb)->napi = q->napi_ptr;

		*new_skb = skb;
		ret++;
	}

	q->stat.pass_cnt++;
	q->done_ptr = circ_new_ptr(q->num_desc, q->done_ptr, 1);

	return ret;

rx_error_on_desc:
	if (src && len) {
		pr_buffer("desc", (char *)&desc_done_ptr, (size_t)sizeof(struct pktproc_desc),
			(size_t)sizeof(struct pktproc_desc));
		pr_buffer("pktproc", (char *)src, (size_t)len, (size_t)40);
	}
	mif_err("Skip invalid descriptor at %d and crash\n", q->done_ptr);
	ld->link_trigger_cp_crash(q->mld, CRASH_REASON_MIF_RX_BAD_DATA,
				"invalid descriptor given");
rx_error_drop:
#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	if (!skb && need_page_ref_dec)
		page_ref_dec(virt_to_page(src));
#else
	if (!skb && q->manager && need_page_ref_dec)
		page_ref_dec(q->manager->apair_arr[q->done_ptr].page);
#endif

	q->done_ptr = circ_new_ptr(q->num_desc, q->done_ptr, 1);

	if (skb)
		dev_kfree_skb_any(skb);

	return ret;

rx_error:
#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
	/* re-convert cp_addr from pcie base to cp base */
	/* cp_addr has been overwritten with pcie base addr */
	q->manager->apair_arr[q->done_ptr].cp_addr =
		cpif_pcie_convert_cp_addr(q->manager->apair_arr[q->done_ptr].cp_addr,
				ppa->buff_pbase, q->cp_buff_pbase);
#endif
	if (skb)
		dev_kfree_skb_any(skb);

	return ret;
}

/*
 * Clean RX ring
 */
int pktproc_get_usage(struct pktproc_queue *q)
{
	u32 usage = 0;

	usage = circ_get_usage(q->num_desc, *q->rear_ptr, q->done_ptr);

	return usage;
}

int pktproc_get_usage_fore_rear(struct pktproc_queue *q)
{
	u32 usage = 0;

	usage = circ_get_usage(q->num_desc, *q->rear_ptr, *q->fore_ptr);

	return usage;
}

static int pktproc_clean_rx_ring(struct pktproc_queue *q, int budget, int *work_done)
{
	int ret = 0;
	u32 num_frames = 0;
	u32 rcvd_total = 0;
	u32 budget_used = 0;

	if (!pktproc_check_active(q->ppa, q->q_idx))
		return -EACCES;

	num_frames = pktproc_get_usage(q);

	if (!num_frames) {
		ret = q->alloc_rx_buf(q);
		if (ret)
			mif_err_limited("alloc_rx_buf() error %d Q%d\n", ret, q->q_idx);
		return ret;
	}
#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	ret = cpif_update_pdsc_arr(q->ppa->pmanager);
	if (ret) {
		mif_err("clean_rx_ring fails. try next\n");
		return -ENOMEM;
	}
#endif

	pp_debug("Q%d num_frames:%d fore/rear/done: %d/%d/%d\n",
			q->q_idx, num_frames,
			*q->fore_ptr, *q->rear_ptr, q->done_ptr);

	while (rcvd_total < num_frames && budget_used < budget) {
		struct sk_buff *skb = NULL;

		ret = q->get_packet(q, &skb);
		if (unlikely(ret < 0)) {
			mif_err_limited("get_packet() error %d\n", ret);
			break;
		}
		rcvd_total++;
		if (skb)
			budget_used += ret;
		else /* LRO packet is processed or itg failed */
			continue;
		ret = q->mld->pass_skb_to_net(q->mld, skb);
		if (ret < 0)
			break;
	}

#if IS_ENABLED(CONFIG_CPIF_TP_MONITOR)
	if (rcvd_total)
		tpmon_start();
#endif

	q->update_fore_ptr(q, rcvd_total);

	*work_done = rcvd_total;

	return ret;
}

/*
 * NAPI
 */
static int pktproc_poll(struct napi_struct *napi, int budget)
{
	struct pktproc_queue *q = container_of(napi, struct pktproc_queue, napi);
	struct mem_link_device *mld = q->mld;
	struct link_device *ld = &mld->link_dev;
	struct modem_ctl *mc = ld->mc;

	int ret;
	u32 rcvd = 0;

	if (unlikely(!cp_online(mc)))
		goto poll_exit;

	if (!pktproc_check_active(q->ppa, q->q_idx))
		goto poll_exit;

	ret = q->clean_rx_ring(q, budget, &rcvd);
	if ((ret == -EBUSY) || (ret == -ENOMEM))
		goto poll_retry;

	if (atomic_read(&q->stop_napi_poll)) {
		atomic_set(&q->stop_napi_poll, 0);
		goto poll_exit;
	}

	if (rcvd < budget) {
		napi_complete_done(napi, rcvd);
		return rcvd;
	}

poll_retry:
	return budget;

poll_exit:
	napi_complete(napi);

	return 0;
}

/*
 * IRQ handler
 */
static irqreturn_t pktproc_irq_handler(int irq, void *arg)
{
	struct pktproc_queue *q = (struct pktproc_queue *)arg;

	if (!q) {
		mif_err_limited("q is null\n");
		return IRQ_HANDLED;
	}

	if (!pktproc_get_usage(q))
		return IRQ_HANDLED;

#if IS_ENABLED(CONFIG_CPIF_TP_MONITOR)
	tpmon_start();
#endif

	napi_schedule(q->napi_ptr);

	return IRQ_HANDLED;
}

/*
 * Debug
 */
static ssize_t region_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct modem_ctl *mc = dev_get_drvdata(dev);
	struct link_device *ld = get_current_link(mc->iod);
	struct mem_link_device *mld = to_mem_link_device(ld);
	struct pktproc_adaptor *ppa = &mld->pktproc;
	ssize_t count = 0;
	int i;

	count += scnprintf(&buf[count], PAGE_SIZE - count, "CP base:0x%08llx\n", ppa->cp_base);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "Num of queue:%d\n", ppa->num_queue);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "NetRX manager:%d\n",
		ppa->use_netrx_mng);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "Exclusive interrupt:%d\n",
		ppa->use_exclusive_irq);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "HW cache coherency:%d\n",
		ppa->use_hw_iocc);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "Max packet size:%d\n",
		ppa->max_packet_size);
	if (ppa->true_packet_size != ppa->max_packet_size) {
		count += scnprintf(&buf[count], PAGE_SIZE - count, "True packet size:%d\n",
			ppa->true_packet_size);
	}
	count += scnprintf(&buf[count], PAGE_SIZE - count, "Padding size:%d\n",
		ppa->skb_padding_size);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "Dedicated BAAW:%d\n",
		ppa->use_dedicated_baaw);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "info:%s desc:%s/buff:%s\n",
		ppa->info_rgn_cached ? "C" : "NC",
		ppa->desc_rgn_cached ? "C" : "NC",
		ppa->buff_rgn_cached ? "C" : "NC");
	count += scnprintf(&buf[count], PAGE_SIZE - count, "\n");
#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	count += scnprintf(&buf[count], PAGE_SIZE - count, "pdsc:%s\n",
			ppa->pdsc_rgn_cached ? "C" : "NC");

	count += scnprintf(&buf[count], PAGE_SIZE - count, "Page Descriptor Mode\n");
	count += scnprintf(&buf[count], PAGE_SIZE - count, "  num_pdsc: %d num_pages: %d\n",
			ppa->pmanager->pinfo->num_pdsc, ppa->pmanager->page_pool->rpage_arr_len);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "  cp_pdsc_pbase: 0x%llx (ap: 0x%llx)\n",
			ppa->pmanager->pdsc_cp_base, (u64)ppa->pmanager->pdsc_ap_pbase);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "  pg_size: %llu cp_page_base: 0x%llx\n",
			ppa->pmanager->page_pool->page_size, ppa->pmanager->page_cp_base);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "  f_pd: %d r_pd: %d algn: %d\n",
			ppa->pmanager->pinfo->front_padding_size,
			ppa->pmanager->pinfo->end_padding_size, ppa->pmanager->pinfo->align);
#endif

	for (i = 0; i < ppa->num_queue; i++) {
		struct pktproc_queue *q = ppa->q[i];

		if (!pktproc_check_active(ppa, q->q_idx)) {
			count += scnprintf(&buf[count], PAGE_SIZE - count,
				"Queue %d is not active\n", i);
			continue;
		}

		count += scnprintf(&buf[count], PAGE_SIZE - count, "Queue%d\n", i);
		count += scnprintf(&buf[count], PAGE_SIZE - count, "  num_desc:%d(0x%08x)\n",
			q->q_info_ptr->num_desc, q->q_info_ptr->num_desc);
		count += scnprintf(&buf[count], PAGE_SIZE - count, "  cp_desc_pbase:0x%08x\n",
			q->q_info_ptr->cp_desc_pbase);
		count += scnprintf(&buf[count], PAGE_SIZE - count, "  desc_size:0x%08x\n",
			q->desc_size);
#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
		count += scnprintf(&buf[count], PAGE_SIZE - count, "  cp_buff_pbase:0x%08x\n",
			q->q_info_ptr->cp_buff_pbase);
		count += scnprintf(&buf[count], PAGE_SIZE - count, "  q_buff_size:0x%08x\n",
			q->q_buff_size);

		if (q->manager) {
			count += scnprintf(&buf[count], PAGE_SIZE - count,
					"Buffer manager\n");
			count += scnprintf(&buf[count], PAGE_SIZE - count,
					"  total number of packets:%llu\n",
				q->manager->num_packet);
			count += scnprintf(&buf[count], PAGE_SIZE - count,
					"  frag size:%llu\n",
				q->manager->frag_size);
			count += scnprintf(&buf[count], PAGE_SIZE - count, "\n");
		}
#endif
	}

	return count;
}

static ssize_t status_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct modem_ctl *mc = dev_get_drvdata(dev);
	struct link_device *ld = get_current_link(mc->iod);
	struct mem_link_device *mld = to_mem_link_device(ld);
	struct pktproc_adaptor *ppa = &mld->pktproc;
	ssize_t count = 0;
	int i;

#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	count += scnprintf(&buf[count], PAGE_SIZE - count, "Page Descriptor Mode\n");
	count += scnprintf(&buf[count], PAGE_SIZE - count, "  fore/rear: %d/%d\n",
			ppa->pmanager->pinfo->fore_ptr, ppa->pmanager->pinfo->rear_ptr);

#endif

	for (i = 0; i < ppa->num_queue; i++) {
		struct pktproc_queue *q = ppa->q[i];

		if (!pktproc_check_active(ppa, q->q_idx)) {
			count += scnprintf(&buf[count], PAGE_SIZE - count,
				"Queue %d is not active\n", i);
			continue;
		}

		count += scnprintf(&buf[count], PAGE_SIZE - count, "Queue%d\n", i);
		count += scnprintf(&buf[count], PAGE_SIZE - count, "  num_desc:%d\n",
			q->num_desc);
		count += scnprintf(&buf[count], PAGE_SIZE - count,
			"  fore/rear/done:%d/%d/%d\n",
			*q->fore_ptr, *q->rear_ptr, q->done_ptr);
		count += scnprintf(&buf[count], PAGE_SIZE - count,
			"  fore~rear:%d rear~done:%d rear~fore:%d\n",
			circ_get_usage(q->num_desc, *q->fore_ptr, *q->rear_ptr),
			circ_get_usage(q->num_desc, *q->rear_ptr, q->done_ptr),
			circ_get_usage(q->num_desc, *q->rear_ptr, *q->fore_ptr));
#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
		count += scnprintf(&buf[count], PAGE_SIZE - count,
			"  iommu_mapped cnt:%u size:0x%llX\n",
			q->ioc.mapped_cnt, q->ioc.mapped_size);
#endif
		count += scnprintf(&buf[count], PAGE_SIZE - count, "  pass:%lld lro:%lld\n",
			q->stat.pass_cnt, q->stat.lro_cnt);
		count += scnprintf(&buf[count], PAGE_SIZE - count,
			"  fail:len%lld chid%lld addr%lld nomem%lld bmnomem%lld csum%lld itg%lld\n",
			q->stat.err_len, q->stat.err_chid, q->stat.err_addr,
			q->stat.err_nomem, q->stat.err_bm_nomem, q->stat.err_csum, q->stat.err_itg);
		if (q->manager && !q->manager->use_one_vmap) {
			count += scnprintf(&buf[count], PAGE_SIZE - count, "  temp map: in_idx%d out_idx%d\n",
				q->manager->temp_map->in_idx, q->manager->temp_map->out_idx);
		}
	}

	return count;
}

static DEVICE_ATTR_RO(region);
static DEVICE_ATTR_RO(status);
static DEVICE_ATTR_RW(perftest);
static DEVICE_ATTR_RW(pktgen_gro);
#if IS_ENABLED(CONFIG_CPIF_DINET)
static DEVICE_ATTR_RW(perftest_dinet);
#endif

static struct attribute *pktproc_attrs[] = {
	&dev_attr_region.attr,
	&dev_attr_status.attr,
	&dev_attr_perftest.attr,
	&dev_attr_pktgen_gro.attr,
#if IS_ENABLED(CONFIG_CPIF_DINET)
	&dev_attr_perftest_dinet.attr,
#endif
	NULL,
};

static const struct attribute_group pktproc_group = {
	.attrs = pktproc_attrs,
	.name = "pktproc",
};

/*
 * Initialize PktProc
 */
int pktproc_init(struct pktproc_adaptor *ppa)
{
	int i;
	struct mem_link_device *mld;
	int ret = 0;

	if (!ppa) {
		mif_err("ppa is null\n");
		return -EPERM;
	}

	if (!pktproc_check_support(ppa))
		return 0;

	mld = container_of(ppa, struct mem_link_device, pktproc);

	mif_info("cp_base:0x%08llx num_queue:%d\n",
		ppa->cp_base, ppa->num_queue);
	mif_info("interrupt:%d iocc:%d max_packet_size:%d\n",
		ppa->use_exclusive_irq, ppa->use_hw_iocc, ppa->max_packet_size);

#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	ret = cpif_init_pdsc_mng(ppa->pmanager);
	if (ret) {
		mif_err("failed to init pktproc dl due to pdsc manager\n");
		return ret;
	}
#endif
	for (i = 0; i < ppa->num_queue; i++) {
		struct pktproc_queue *q = ppa->q[i];
#if IS_ENABLED(CONFIG_CP_PKTPROC_LRO)
		int j;
#endif

		mif_info("Q%d\n", i);

		napi_synchronize(&q->napi);

#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
		if (pktproc_check_active(q->ppa, q->q_idx))
			q->clear_data_addr(q);
		if (q->manager)
			mif_info("num packets:%llu frag size:%llu\n",
				q->manager->num_packet,
				q->manager->frag_size);
#endif

#if IS_ENABLED(CONFIG_CP_PKTPROC_LRO)
		for (j = 0; j < MAX_NUM_LRO_STREAM; j++) {
			q->lro_stream[j].skb = NULL;
			q->lro_stream[j].last = NULL;
			q->lro_stream[j].empty = true;
			q->lro_stream[j].bypass_lro = false;

		}
#endif
		*q->fore_ptr = 0;
		*q->rear_ptr = 0;
		q->done_ptr = 0;

		if (mld->pktproc_use_36bit_addr) {
			q->q_info_ptr->cp_desc_pbase = q->cp_desc_pbase >> 4;
			q->q_info_ptr->cp_buff_pbase = q->cp_buff_pbase >> 4;
		} else {
			q->q_info_ptr->cp_desc_pbase = q->cp_desc_pbase;
			q->q_info_ptr->cp_buff_pbase = q->cp_buff_pbase;
		}

		q->q_info_ptr->num_desc = q->num_desc;

		memset(&q->stat, 0, sizeof(struct pktproc_statistics));

#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
		ret = q->alloc_rx_buf(q);
		if (ret) {
			mif_err("alloc_rx_buf() error %d Q%d\n", ret, q->q_idx);
			continue;
		}
#else
		memset(q->desc, 0, q->desc_size);
		q->desc[0].control |= (1 << 7); /* HEAD INIT */
		q->desc[q->num_desc - 1].control |= (1 << 3); /* TAIL INIT */
#endif /* end of CONFIG_CP_PKTPROC_DL_PDSC */

		mif_info("num_desc:0x%08x cp_desc_pbase:0x%08x desc_size:0x%08x\n",
				q->q_info_ptr->num_desc, q->q_info_ptr->cp_desc_pbase,
				q->desc_size);
#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
		mif_info("cp_buff_pbase:0x%08llx q_buff_size:0x%08x\n",
				q->cp_buff_pbase, q->q_buff_size);
#endif
		mif_info("fore:%d rear:%d done:%d\n",
				*q->fore_ptr, *q->rear_ptr, q->done_ptr);

		atomic_set(&q->active, 1);
	}

	return 0;
}

#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
/*
 * Create PktProc
 */
static int pktproc_create_buffer_manager(struct pktproc_queue *q, u64 ap_desc_pbase,
		struct iommu_domain *dom)
{
	struct pktproc_adaptor *ppa;
	unsigned int desc_total_size = 0;
	struct cpif_addr_pair desc_addr_pair;
	u64 frag_size = 0; /* size of fragmenting a page */
	u64 cp_buff_pbase;

	if (!q) {
		mif_err("q is null\n");
		return -EINVAL;
	}

	desc_total_size = q->num_desc * sizeof(struct pktproc_desc);
	ppa = q->ppa;
	if (!ppa) {
		mif_err("ppa is null\n");
		return -EINVAL;
	}

	if (!ppa->use_netrx_mng) {
		mif_err("use_netrx_mng is not set\n");
		return -EINVAL;
	}

	if (q->manager != NULL) {
		mif_info("buffer manager is already initialized\n");
		return 0;
	}

#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
	/* cp accesses to tralsated address by cp pcie atu */
	desc_addr_pair.cp_addr = ppa->desc_pbase;
	cp_buff_pbase = ppa->buff_pbase;
#else
	desc_addr_pair.cp_addr = q->cp_desc_pbase;
	cp_buff_pbase = q->cp_buff_pbase;
#endif
	desc_addr_pair.ap_addr = phys_to_virt(ap_desc_pbase);
	desc_addr_pair.is_tmp_alloc = ppa->use_one_vmap ? 1 : 0;

	frag_size = SKB_DATA_ALIGN(ppa->max_packet_size + ppa->skb_padding_size)
				+ SKB_DATA_ALIGN(sizeof(struct skb_shared_info));
	mif_info("about to init netrx mng: cp_addr: 0x%llX ap_addr: %pK frag_size: %llu\n",
			q->cp_desc_pbase, q->desc, frag_size);
	mif_info("desc_total_size:%d cp_buff_pbase: 0x%llX num_desc: %d\n",
			desc_total_size, cp_buff_pbase, q->num_desc);
	q->manager = cpif_create_netrx_mng(&desc_addr_pair, desc_total_size,
					cp_buff_pbase, frag_size,
					q->num_desc, dom);
	if (!q->manager) {
		mif_err("cpif_create_netrx_mng() error\n");
		return -ENOMEM;
	}

	return 0;
}
#endif

static void pktproc_adjust_size(struct pktproc_adaptor *ppa)
{
	ppa->skb_padding_size = SKB_FRONT_PADDING;
	ppa->true_packet_size = ppa->max_packet_size;
}

static int pktproc_get_info(struct pktproc_adaptor *ppa, struct device_node *np)
{
	mif_dt_read_u64(np, "pktproc_cp_base", ppa->cp_base);

	mif_dt_read_u32(np, "pktproc_dl_num_queue", ppa->num_queue);

#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	ppa->use_netrx_mng = 0;
	ppa->netrx_capacity = 0;
#else
	mif_dt_read_u32(np, "pktproc_dl_use_netrx_mng", ppa->use_netrx_mng);
	mif_dt_read_u32(np, "pktproc_dl_netrx_capacity", ppa->netrx_capacity);
#endif
	mif_dt_read_u32(np, "pktproc_dl_use_exclusive_irq", ppa->use_exclusive_irq);
#if IS_ENABLED(CONFIG_MCU_IPC)
	if (ppa->use_exclusive_irq) {
		int ret;

		ret = of_property_read_u32_array(np, "pktproc_dl_exclusive_irq_idx",
						ppa->exclusive_irq_idx, ppa->num_queue);
		if (ret) {
			mif_err("pktproc_dl_exclusive_irq_idx error:%d\n", ret);
			return ret;
		}
	}
#endif

	mif_info("cp_base:0x%08llx num_queue:%d\n",
		ppa->cp_base, ppa->num_queue);
	mif_info("use_netrx_mng:%d netrx_capacity:%d exclusive_irq:%d\n",
		ppa->use_netrx_mng, ppa->netrx_capacity, ppa->use_exclusive_irq);

	mif_dt_read_u32(np, "pktproc_dl_use_hw_iocc", ppa->use_hw_iocc);
	mif_dt_read_u32(np, "pktproc_dl_max_packet_size", ppa->max_packet_size);
	mif_dt_read_u32(np, "pktproc_dl_use_dedicated_baaw", ppa->use_dedicated_baaw);
	mif_dt_read_u32(np, "pktproc_dl_use_one_vmap", ppa->use_one_vmap);
	mif_info("iocc:%d max_packet_size:%d baaw:%d one_vmap:%d\n",
		ppa->use_hw_iocc, ppa->max_packet_size, ppa->use_dedicated_baaw, ppa->use_one_vmap);

	mif_dt_read_u32(np, "pktproc_dl_info_rgn_offset", ppa->info_rgn_offset);
	mif_dt_read_u32(np, "pktproc_dl_info_rgn_size", ppa->info_rgn_size);
	mif_dt_read_u32(np, "pktproc_dl_desc_rgn_offset", ppa->desc_rgn_offset);
	mif_dt_read_u32(np, "pktproc_dl_desc_rgn_size", ppa->desc_rgn_size);
	mif_dt_read_u32(np, "pktproc_dl_buff_rgn_offset", ppa->buff_rgn_offset);
	mif_dt_read_u32(np, "pktproc_dl_buff_rgn_size", ppa->buff_rgn_size);

	mif_dt_read_u32(np, "pktproc_dl_info_rgn_cached", ppa->info_rgn_cached);
	mif_dt_read_u32(np, "pktproc_dl_desc_rgn_cached", ppa->desc_rgn_cached);
	mif_dt_read_u32(np, "pktproc_dl_buff_rgn_cached", ppa->buff_rgn_cached);
#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	ppa->buff_rgn_size = rounddown(ppa->buff_rgn_size, PDSC_PAGE_SIZE);
	mif_dt_read_u32(np, "pktproc_dl_pdsc_rgn_offset", ppa->pdsc_rgn_offset);
	mif_dt_read_u32(np, "pktproc_dl_pdsc_rgn_size", ppa->pdsc_rgn_size);
	mif_info("info_rgn 0x%08x 0x%08x desc_rgn 0x%08x 0x%08x pdesc_rgn 0x%08x 0x%08x buff_rgn 0x%08x 0x%08x\n",
			ppa->info_rgn_offset, ppa->info_rgn_size,
			ppa->desc_rgn_offset, ppa->desc_rgn_size,
			ppa->pdsc_rgn_offset, ppa->pdsc_rgn_size,
			ppa->buff_rgn_offset, ppa->buff_rgn_size);

	mif_dt_read_u32(np, "pktproc_dl_pdsc_rgn_cached", ppa->pdsc_rgn_cached);
	mif_info("cached:%d/%d/%d/%d\n", ppa->info_rgn_cached, ppa->desc_rgn_cached,
			ppa->pdsc_rgn_cached, ppa->buff_rgn_cached);
#else
	mif_info("info_rgn 0x%08x 0x%08x desc_rgn 0x%08x 0x%08x buff_rgn 0x%08x 0x%08x\n",
			ppa->info_rgn_offset, ppa->info_rgn_size,
			ppa->desc_rgn_offset, ppa->desc_rgn_size,
			ppa->buff_rgn_offset, ppa->buff_rgn_size);
	mif_info("cached:%d/%d/%d\n", ppa->info_rgn_cached, ppa->desc_rgn_cached,
			ppa->buff_rgn_cached);
#endif

	if (ppa->use_netrx_mng && !ppa->buff_rgn_cached) {
		mif_err("Buffer manager requires cached buff region\n");
		return -EINVAL;
	}
#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	if (!ppa->buff_rgn_cached) {
		mif_err("Buffer manager requires cached buff region\n");
		return -EINVAL;
	}
#endif

#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
	if (!ppa->use_netrx_mng || !ppa->buff_rgn_cached) {
		mif_err("not compatible with pcie iommu\n");
		return -EINVAL;
	}
#endif

	pktproc_adjust_size(ppa);

	return 0;
}

int pktproc_create(struct platform_device *pdev, struct mem_link_device *mld,
					unsigned long memaddr, u32 memsize)
{
	struct device_node *np = pdev->dev.of_node;
	struct pktproc_adaptor *ppa = &mld->pktproc;
	struct device_node *np_sysmmu;
	struct platform_device *pdev_sysmmu;
#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	u32 alloc_size,accum_buff_size;
#endif
	int i;
	int ret = 0;
	int vid = 0;

	if (!np) {
		mif_err("of_node is null\n");
		return -EINVAL;
	}
	if (!ppa) {
		mif_err("ppa is null\n");
		return -EINVAL;
	}

	ppa->dev = &pdev->dev;

	mif_dt_read_u32_noerr(np, "pktproc_dl_support", ppa->support);
	if (!ppa->support) {
		mif_info("pktproc_support is 0. Just return\n");
		return 0;
	}

	/* Get iommu domain */
	if (of_property_read_u32(np, "vid", &vid)) {
		mif_err("Failed to parse the sysmmu vid\n");
		return -EINVAL;
	}
#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
	np_sysmmu = of_parse_phandle(np, "sysmmu_pcie", 0);
#else
	np_sysmmu = of_parse_phandle(np, "sysmmu_cpif", 0);
#endif
	if (!np_sysmmu) {
		mif_err("Failed to get sysmmu device node\n");
		return -EINVAL;
	}
	pdev_sysmmu = of_find_device_by_node(np_sysmmu);
	if (!pdev_sysmmu) {
		mif_err("Failed to get sysmmu platform device\n");
		return -EINVAL;
	}
	mld->iommu_dom = hsi_sysmmu_get_domain_for_dev(&pdev_sysmmu->dev, vid);
	if (mld->iommu_dom == NULL) {
		mif_err("iommu_dom is null\n");
		return -EINVAL;
	}

	/* Get info */
	ret = pktproc_get_info(ppa, np);
	if (ret != 0) {
		mif_err("pktproc_get_dt() error %d\n", ret);
		return ret;
	}

	if (!ppa->use_hw_iocc && ppa->info_rgn_cached) {
		mif_err("cannot support sw iocc based caching on info region\n");
		return -EINVAL;
	}

	if (!ppa->use_hw_iocc && ppa->desc_rgn_cached) {
		mif_err("cannot support sw iocc based caching on desc region\n");
		return -EINVAL;
	}

#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	if (!ppa->use_hw_iocc && ppa->pdsc_rgn_cached) {
		mif_err("cannot support sw iocc based caching on pdsc region\n");
		return -EINVAL;
	}
#endif
	/* Get base addr */
	mif_info("memaddr:0x%lx memsize:0x%08x\n", memaddr, memsize);

	if (ppa->info_rgn_cached)
		ppa->info_vbase = phys_to_virt(memaddr + ppa->info_rgn_offset);
	else {
		ppa->info_vbase = cp_shmem_get_nc_region(memaddr + ppa->info_rgn_offset,
				ppa->info_rgn_size);
		if (!ppa->info_vbase) {
			mif_err("ppa->info_base error\n");
			return -ENOMEM;
		}
	}

	if (ppa->desc_rgn_cached)
		ppa->desc_vbase = phys_to_virt(memaddr + ppa->desc_rgn_offset);
	else {
		ppa->desc_vbase = cp_shmem_get_nc_region(memaddr + ppa->desc_rgn_offset,
				ppa->desc_rgn_size);
		if (!ppa->desc_vbase) {
			mif_err("ppa->desc_base error\n");
			return -ENOMEM;
		}
	}
#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	if (ppa->pdsc_rgn_cached)
		ppa->pdsc_vbase = phys_to_virt(memaddr + ppa->pdsc_rgn_offset);
	else {
		ppa->pdsc_vbase = cp_shmem_get_nc_region(memaddr + ppa->pdsc_rgn_offset,
				ppa->pdsc_rgn_size);
		if (!ppa->pdsc_vbase) {
			mif_err("ppa->pdsc_base error\n");
			return -ENOMEM;
		}
	}

	memset(ppa->pdsc_vbase, 0, ppa->pdsc_rgn_size);
#endif
	memset(ppa->info_vbase, 0, ppa->info_rgn_size);
	memset(ppa->desc_vbase, 0, ppa->desc_rgn_size);
	mif_info("info + desc size:0x%08x\n", ppa->info_rgn_size + ppa->desc_rgn_size);

#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	mld->sysmmu_fault_nb.notifier_call = cpif_sysmmu_fault_cb;
	hsi_sysmmu_add_fault_handler(mld->iommu_dom, &mld->sysmmu_fault_nb);
#endif

#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	cpif_sysmmu_enable(handle_cp_fault);
	ret = cpif_iommu_map(ppa->cp_base + ppa->desc_rgn_offset, memaddr + ppa->desc_rgn_offset,
			ppa->desc_rgn_size, DMA_BIDIRECTIONAL);
	if (unlikely(ret)) {
		mif_err("map on pkt dl desc region failed: cp_addr: 0x%llX ap_addr: 0x%lx size: %u\n",
				ppa->cp_base + ppa->desc_rgn_offset,
				memaddr + ppa->desc_rgn_offset,
				ppa->desc_rgn_size);
		goto create_error;

	}

	ppa->pmanager = cpif_create_pdsc_mng(&((struct pktproc_info *)(ppa->info_vbase))->pdsc_info,
			ppa->skb_padding_size, sizeof(struct skb_shared_info),
			ppa->pdsc_vbase, memaddr + ppa->pdsc_rgn_offset,
			(ppa->cp_base + ppa->pdsc_rgn_offset),
			(ppa->buff_rgn_size / PDSC_PAGE_SIZE),
			(ppa->cp_base + ppa->buff_rgn_offset),
			ppa->buff_rgn_size, ppa->use_hw_iocc, ppa->dev,
			mld->pktproc_use_36bit_addr);
	if (!ppa->pmanager) {
		mif_err("failed to create pdesc manager\n");
		ret = -ENOMEM;
		goto create_error;
	}
#else
	ppa->desc_pbase = memaddr + ppa->desc_rgn_offset;
	ppa->buff_pbase = memaddr + ppa->buff_rgn_offset;
	accum_buff_size = 0;
#endif

	/* Create queue */
	for (i = 0; i < ppa->num_queue; i++) {
		struct pktproc_queue *q;
#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
		u64 ap_desc_pbase;
#endif

		mif_info("Create queue %d\n", i);

		ppa->q[i] = kvzalloc(sizeof(struct pktproc_queue), GFP_ATOMIC);
		if (ppa->q[i] == NULL) {
			mif_err_limited("kvzalloc() error %d\n", i);
			ret = -ENOMEM;
			goto create_error;
		}
		q = ppa->q[i];
		q->ppa = ppa;

		atomic_set(&q->active, 0);
		atomic_set(&q->stop_napi_poll, 0);

		/* Info region */
		q->info = (struct pktproc_info *)ppa->info_vbase;
		q->info->num_queues = ppa->num_queue;
		q->info->irq_mode = ppa->use_exclusive_irq;
		q->info->max_packet_size = ppa->max_packet_size;
		q->q_info_ptr = &q->info->q_info[i];

#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
		/* Descriptor, data buffer region */
		q->num_desc = ppa->netrx_capacity;
		q->alloc_rx_buf = pktproc_fill_data_addr;
		q->clear_data_addr = pktproc_clear_data_addr;
		q->cp_buff_pbase = ppa->cp_base + ppa->buff_rgn_offset
			+ accum_buff_size;
		q->desc_size = sizeof(struct pktproc_desc) * q->num_desc;
#else
		q->desc_size = ppa->desc_rgn_size / ppa->num_queue;
		/* only number of descriptors required. PDESC manages a global buffer */
		q->num_desc = 10000;
		//q->num_desc = q->desc_size / sizeof(struct pktproc_desc);
#endif

		if (mld->pktproc_use_36bit_addr)
			q->q_info_ptr->cp_buff_pbase = q->cp_buff_pbase >> 4;
		else
			q->q_info_ptr->cp_buff_pbase = q->cp_buff_pbase;

		q->q_info_ptr->num_desc = q->num_desc;

		q->desc = ppa->desc_vbase +
				(i * sizeof(struct pktproc_desc) *
				 q->num_desc);
		q->cp_desc_pbase = ppa->cp_base + ppa->desc_rgn_offset +
				(i * sizeof(struct pktproc_desc) *
				 q->num_desc);
		if (mld->pktproc_use_36bit_addr)
			q->q_info_ptr->cp_desc_pbase = q->cp_desc_pbase >> 4;
		else
			q->q_info_ptr->cp_desc_pbase = q->cp_desc_pbase;

		mif_info("cp_desc_pbase - 36bit addr: 0x%08llx, 32bit addr: 0x%08x\n",
			q->cp_desc_pbase, q->q_info_ptr->cp_desc_pbase);

#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
		alloc_size = sizeof(dma_addr_t) * q->num_desc;
		q->dma_addr = kvzalloc(alloc_size, GFP_KERNEL);
		if (!q->dma_addr) {
			mif_err("kvzalloc() dma_addr failed\n");
			ret = -ENOMEM;
			goto create_error;
		}

		/* to make phys_to_virt macro operable */
		ap_desc_pbase = memaddr + ppa->desc_rgn_offset +
				(i * sizeof(struct pktproc_desc)
				 * q->num_desc);
		mif_info("create buffer manager\n");
		ret = pktproc_create_buffer_manager(q, ap_desc_pbase, mld->iommu_dom);
		if (ret < 0) {
			mif_err("failed to create netrx mng:%d\n", ret);
			goto create_error;
		}
		accum_buff_size += q->manager->total_buf_size;
#endif
		q->get_packet = pktproc_get_pkt;
		q->irq_handler = pktproc_irq_handler;
		q->update_fore_ptr = pktproc_update_fore_ptr;
#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
		if ((!q->manager) &&
				(q->cp_desc_pbase + q->desc_size) > q->cp_buff_pbase) {
			mif_err("Descriptor overflow:0x%08llx 0x%08x 0x%08llx\n",
				q->cp_desc_pbase, q->desc_size, q->cp_buff_pbase);
			ret = -EINVAL;
			goto create_error;
		}
#endif
		spin_lock_init(&q->lock);

		q->clean_rx_ring = pktproc_clean_rx_ring;

		q->q_idx = i;
		q->mld = mld;

		/* NAPI */
		if (ppa->use_exclusive_irq) {
			init_dummy_netdev(&q->netdev);
			netif_napi_add(&q->netdev, &q->napi, pktproc_poll);
			napi_enable(&q->napi);
			q->napi_ptr = &q->napi;
		} else {
			q->napi_ptr = &q->mld->mld_napi;
		}

		/* IRQ handler */
		if (ppa->use_exclusive_irq) {
#if IS_ENABLED(CONFIG_MCU_IPC)
			q->irq_idx = ppa->exclusive_irq_idx[q->q_idx];
			ret = cp_mbox_register_handler(q->irq_idx,
							mld->irq_cp2ap_msg, q->irq_handler, q);
			if (ret) {
				mif_err("cp_mbox_register_handler() error:%d\n", ret);
				goto create_error;
			}
#endif
#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE)
			/* Set by request_pcie_msi_int() */
#endif
		}

		q->q_info_ptr->fore_ptr = 0;
		q->q_info_ptr->rear_ptr = 0;

		q->fore_ptr = &q->q_info_ptr->fore_ptr;
		q->rear_ptr = &q->q_info_ptr->rear_ptr;
		q->done_ptr = *q->rear_ptr;

		mif_info("num_desc:%d cp_desc_pbase:0x%08llx desc_size:0x%08x\n",
			q->num_desc, q->cp_desc_pbase, q->desc_size);
#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
		if (!q->manager)
			mif_info("cp_buff_pbase:0x%08llx buff_size:0x%08x\n",
				q->cp_buff_pbase, q->q_buff_size);
#endif
	}

	/* Debug */
	ret = sysfs_create_group(&pdev->dev.kobj, &pktproc_group);
	if (ret != 0) {
		mif_err("sysfs_create_group() error %d\n", ret);
		goto create_error;
	}

	return 0;

create_error:
	for (i = 0; i < ppa->num_queue; i++) {
		if (!ppa->q[i])
			continue;

		if (ppa->q[i]->manager)
			cpif_exit_netrx_mng(ppa->q[i]->manager);

		kfree(ppa->q[i]->dma_addr);
		kfree(ppa->q[i]);
	}

	if (!ppa->info_rgn_cached && ppa->info_vbase)
		vunmap(ppa->info_vbase);
	if (!ppa->desc_rgn_cached && ppa->desc_vbase)
		vunmap(ppa->desc_vbase);
#if IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC)
	if (!ppa->pdsc_rgn_cached && ppa->pdsc_vbase)
		vunmap(ppa->pdsc_vbase);
#endif
	if (!ppa->buff_rgn_cached && ppa->buff_vbase)
		vunmap(ppa->buff_vbase);

	return ret;
}
