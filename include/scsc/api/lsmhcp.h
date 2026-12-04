/****************************************************************************
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/

/****************************************************************************
 * FILE
 *      lsmhcp.h  -  LR-WPAN Shared Memory Host Controller Protocol
 *
 * DESCRIPTION
 *      This file specifies the layout of the LR-WPAN Shared Memory
 *      Host Controller Protocol
 */

#ifndef LSMHCP_H__
#define LSMHCP_H__

#define LSMHCP_TRANSFER_RING_SIZE               (16)
#define LSMHCP_BUFFER_SIZE                      (254)

#define LSMHCP_INCREASE_INDEX(index, limit) \
		((index) = ((index) + 1) % (limit))

#define LSMHCP_HAS_ROOM(write, read, limit) \
		((((write) + 1) % (limit)) != (read))


struct LSMHCP_TD_DATA {
	uint16_t length;
	uint8_t  data[LSMHCP_BUFFER_SIZE];
};

struct LSMHCP_HEADER {
	/* AP RW - FW RO - 64 octets */
	uint32_t                        magic_value;                  /* 0x00 */
	uint32_t                        mailbox_tx_write;             /* 0x04 */
	uint32_t                        mailbox_rx_read;              /* 0x08 */
	uint16_t                        ap_to_bg_int_src;             /* 0x0C */
	uint16_t                        bg_to_ap_int_src;             /* 0x0E */
	uint32_t                        btlog_enables0_low;           /* 0x10 */
	uint32_t                        btlog_enables0_high;          /* 0x14 */
	uint32_t                        btlog_enables1_low;           /* 0x18 */
	uint32_t                        btlog_enables1_high;          /* 0x1C */
	uint8_t                         unused_1[0x20];               /* 0x20 */

	/* AP RO - FW RW - 64 octets */
	uint32_t                        mailbox_tx_read;              /* 0x40 */
	uint32_t                        mailbox_rx_write;	      /* 0x44 */
	uint8_t                         unused_2[0x38];               /* 0x48 */
};

struct LSMHCP_PROTOCOL {
	/* header offset: 0x00000000 */
	volatile struct LSMHCP_HEADER header;

	/* from AP */
	struct LSMHCP_TD_DATA /* offset: 0x00000080 */
		tx_transfer_ring[LSMHCP_TRANSFER_RING_SIZE];

	/* Padding used to ensure minimum 32 octets between sections */
	uint8_t reserved[0x20]; /* offset: 0x00001080 */

	/* to AP */
	struct LSMHCP_TD_DATA /* offset: 0x000010A0 */
		rx_transfer_ring[LSMHCP_TRANSFER_RING_SIZE];

	/* Total: 0x000020A0 */
};

#define LSMHCP_PROTOCOL_MAGICVALUE \
		((LSMHCP_TRANSFER_RING_SIZE | \
		(offsetof(struct LSMHCP_PROTOCOL, tx_transfer_ring) << 15)) ^ \
		sizeof(struct LSMHCP_PROTOCOL))

#endif /* LSMHCP_H__ */
