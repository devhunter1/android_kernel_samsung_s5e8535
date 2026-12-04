/******************************************************************************
 *
 * Copyright (c) 2022 Samsung Electronics Co., Ltd. All rights reserved
 *
 * Bluetooth Driver Unittest for KUNIT
 *
 ******************************************************************************/

#include <kunit/test.h>

/******************************************************************************
 * Test target code
 ******************************************************************************/
#include "../scsc_avdtp_detect.c"


extern int test_common_scsc_bt_module_init_probe(struct kunit *test);
extern void test_common_scsc_bt_module_remove_exit(struct kunit *test);
extern void test_common_scsc_bt_module_normal_open(struct kunit *test);
extern void test_common_scsc_bt_module_normal_close(struct kunit *test);


/* ==================== Helper Functions ==================== */

static int prepare_l2cap_connect_req(u8 *packet, u8 id, u16 psm, u16 scid)
{
/*
	L2CAP Connection request format:
		2bytes   PDU Length         0x0008
		2bytes   Channel ID         0x0001 (Signaling)
		1byte    Code               0x02
		1byte    Identifier         0xXX
		2bytes   Command Length     0x0004
		2bytes   PSM                0xXXXX, 0x0019 for AVDTP
		2Bytes   Source CID			0xXXXX
	Total Lenght = 12
*/
	packet[0] = 0x08; packet[1] = 0x00;
	packet[2] = 0x01; packet[3] = 0x00;
	packet[4] = L2CAP_CODE_CONNECT_REQ;
	packet[5] = id;
	packet[6] = 0x04; packet[7] = 0x00;
	packet[8]  = (u8)(psm & 0xFF);
	packet[9]  = (u8)((psm >> 8) & 0xFF);
	packet[10] = (u8)(scid & 0xFF);
	packet[11] = (u8)((scid >> 8) & 0xFF);

	return 12;
}

static void helper_send_l2cap_connect_avdtp_req(u16 hci_handle, u8 id, u16 src_cid, bool is_tx)
{
	u8 packet[12] = {0};
	uint16_t length = prepare_l2cap_connect_req(packet, id, L2CAP_AVDTP_PSM, src_cid);
	scsc_avdtp_detect_rxtx(hci_handle, packet, length, is_tx);
}

static int prepare_l2cap_connect_rsp(u8 *packet, u8 id, u16 dst_cid, u16 src_cid)
{
/* 
	L2CAP Connection response Format
		2bytes   PDU Length         0x000C
		2bytes   Channel ID         0x0001 (Signaling)
		1byte    Code               0x03
		1byte    Identifier         0xXX
		2bytes   Command Length     0x0008
		2bytes   Distination CID    0xXXXX
		2Bytes   Source CID			0xXXXX
		2bytes   Result				0x0000 for successful
		2bytes   Status				0x0000 for successful
	Total Length = 12
*/
	packet[0] = 0x0C; packet[1] = 0x00;
	packet[2] = 0x01; packet[3] = 0x00;
	packet[4] = L2CAP_CODE_CONNECT_RSP;
	packet[5] = id;
	packet[6] = 0x08; packet[7] = 0x00;
	packet[8]  = (u8)(dst_cid & 0xFF);
	packet[9]  = (u8)((dst_cid >> 8) & 0xFF);
	packet[10] = (u8)(src_cid & 0xFF);
	packet[11] = (u8)((src_cid >> 8) & 0xFF);
	packet[12] = 0x00; packet[13] = 0x00;
	packet[14] = 0x00; packet[15] = 0x00;

	return 16;
}

static void helper_send_l2cap_connect_rsp(u16 hci_handle, u8 id, u16 dst_cid, u16 src_cid, bool is_tx)
{
	u8 packet[16] = {0};
	uint16_t length = prepare_l2cap_connect_rsp(packet, id, dst_cid, src_cid);
	scsc_avdtp_detect_rxtx(hci_handle, packet, length, is_tx);
}

static int prepare_l2cap_data_packet(u8 *packet, u16 l2cap_cid, const u8 *payload, u16 payload_len)
{
/*
	L2CAP data Format
		2bytes   PDU Length
		2bytes   Channel ID
		Nbytes   payload
	Total length = 4 + PDU Length
*/
	packet[0] = (u8)(payload_len & 0xFF);
	packet[1] = (u8)((payload_len >> 8) & 0xFF);
	packet[2] = (u8)(l2cap_cid & 0xFF);
	packet[3] = (u8)((l2cap_cid >> 8) & 0xFF);
	memcpy(&packet[4], payload, payload_len);
	return 4 + payload_len;
}

#if 0  //not used for telos
static struct scsc_bt_avdtp_detect_hci_connection *get_unlocked_avdtp_hci(u16 hci_handle)
{
	struct scsc_bt_avdtp_detect_hci_connection *avdtp_hci;
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(hci_handle, true);
	if (avdtp_hci) {
		spin_unlock(&avdtp_hci->lock);
	}
	return avdtp_hci;
}
#endif

static struct scsc_bt_avdtp_detect_hci_connection *helper_establish_crossing_signaling(struct kunit *test, u16 hci_handle)
{
	helper_send_l2cap_connect_avdtp_req(hci_handle, 0x11, 0x0040, true);
	helper_send_l2cap_connect_avdtp_req(hci_handle, 0x22, 0x0050, false);
	helper_send_l2cap_connect_rsp(hci_handle, 0x11, 0x0060, 0x0040, false);
	helper_send_l2cap_connect_rsp(hci_handle, 0x22, 0x0070, 0x0050, true);

	struct scsc_bt_avdtp_detect_hci_connection *conn =
		scsc_avdtp_detect_search_hci_connection(hci_handle);
	KUNIT_ASSERT_NOT_NULL(test, conn);
	KUNIT_ASSERT_EQ(test, conn->signal.state, BT_AVDTP_STATE_COMPLETE_SIGNALING);
	return conn;
}

#if 0  //not used for telos
static int prepare_L2CAP_disconnect(u8 *packet, u8 id, u16 dst_cid, u16 src_cid)
{
/*
	Format LSB - MSB
		2bytes   PDU Length         0x0008
		2bytes   Channel ID         0x0001
		1byte    Code               0x06
		1byte    Identifier         0xXX
		2Bytes   command Length     0x0004
		2Bytes   Destination CID	0xXXXX
		2Bytes   Source CID			0xXXXX
	Total Length = 12
*/
	packet[0] = 0x08; packet[1] = 0x00;				// PDU Length
	packet[2] = 0x01; packet[3] = 0x00;				// Channel ID
	packet[4] = L2CAP_CODE_DISCONNECT_REQ;			// Code
	packet[5] = id;									// Identifier
	packet[6] = 0x04; packet[7] = 0x00;				// command Length
	packet[8]  = (u8)(dst_cid & 0xFF);				// Destination CID
	packet[9]  = (u8)((dst_cid >> 8) & 0xFF);
	packet[10] = (u8)(src_cid & 0xFF);				// Source CID
	packet[11] = (u8)((src_cid >> 8) & 0xFF);
	return 12;
}

static void helper_send_L2CAP_disconnect(struct scsc_bt_avdtp_detect_hci_connection *conn,
                                                     u16 hci_handle, u8 id, bool is_tx)
{
	u8 packet[12] = {0};
	uint16_t length = prepare_L2CAP_disconnect(packet, id, conn->signal.dst_cid, conn->signal.src_cid);
	scsc_avdtp_detect_rxtx(hci_handle, packet, length, is_tx);
}
#endif

static void scsc_avdtp_detect_rxtx_test(struct kunit *test)
{
	static struct scsc_bt_avdtp_detect_hci_connection *avdtp_hci;
	char testdata[AVDTP_DETECT_MIN_DATA_LENGTH_CON_RSP] = { 0x00, };

	// prepare
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	kunit_info(test, "single cid\n");
	testdata[2] = L2CAP_SIGNALING_CID & 0xff;

	kunit_info(test, "  connect req\n");
	testdata[4] = L2CAP_CODE_CONNECT_REQ;
	testdata[8] = L2CAP_AVDTP_PSM & 0xff;	// Dest CID
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), true);

	kunit_info(test, "  connect res\n");
	testdata[4] = L2CAP_CODE_CONNECT_RSP;
	scsc_avdtp_detect_rxtx(0, testdata, AVDTP_DETECT_MIN_DATA_LENGTH, true);
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), true);
	testdata[10] = 1; // Source CID
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), true);
	testdata[12] = HCI_L2CAP_CON_RSP_RESULT_REFUSED;
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), true);

	kunit_info(test, "  disconnect req\n");
	testdata[4] = L2CAP_CODE_DISCONNECT_REQ;
	testdata[8] = 1;
	testdata[10] = 2;
	kunit_info(test, "    crossing_signal == true\n");
	kunit_info(test, "      signal\n");
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	//avdtp_hci->crossing_signal_conns = true;
	avdtp_hci->signal.dst_cid = testdata[8];
	avdtp_hci->signal.src_cid = testdata[10];
	avdtp_hci->ongoing.incoming_signal.state = BT_AVDTP_STATE_COMPLETE_SIGNALING;
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), true);
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	//avdtp_hci->crossing_signal_conns = true;
	avdtp_hci->signal.dst_cid = testdata[8];
	avdtp_hci->signal.src_cid = testdata[10];
	avdtp_hci->ongoing.incoming_signal.state = BT_AVDTP_STATE_IDLE_SIGNALING;
	avdtp_hci->ongoing.outgoing_signal.state = BT_AVDTP_STATE_COMPLETE_SIGNALING;
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), true);

	kunit_info(test, "      incoming_signal\n");
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	//avdtp_hci->crossing_signal_conns = true;
	avdtp_hci->ongoing.incoming_signal.dst_cid = testdata[8];
	avdtp_hci->ongoing.incoming_signal.src_cid = testdata[10];
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), true);

	kunit_info(test, "      outgoing_signal\n");
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	//avdtp_hci->crossing_signal_conns = true;
	avdtp_hci->ongoing.outgoing_signal.dst_cid = testdata[8];
	avdtp_hci->ongoing.outgoing_signal.src_cid = testdata[10];
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), true);

	kunit_info(test, "    crossing_signal == false\n");
	kunit_info(test, "      signal\n");
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	//avdtp_hci->crossing_signal_conns = false;
	avdtp_hci->signal.dst_cid = testdata[8];
	avdtp_hci->signal.src_cid = testdata[10];
	avdtp_hci->signal.state = BT_AVDTP_STATE_COMPLETE_SIGNALING;
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), true);
	//avdtp_hci->signal.state = BT_AVDTP_STATE_IDLE_SIGNALING;    //do not use avdtp after kfree

	kunit_info(test, "      stream\n");
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	//avdtp_hci->crossing_signal_conns = false;
	avdtp_hci->stream.dst_cid = testdata[8];
	avdtp_hci->stream.src_cid = testdata[10];
	avdtp_hci->stream.state = BT_AVDTP_STATE_COMPLETE_STREAMING;
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), true);

	kunit_info(test, "  short length\n");
	scsc_avdtp_detect_rxtx(0, testdata, AVDTP_DETECT_MIN_DATA_LENGTH-1, true);

	kunit_info(test, "not single cid\n");
	testdata[2] = 2;
	testdata[3] = 0;
	kunit_info(test, "  message type rsp accept\n");
	testdata[4] = AVDTP_MESSAGE_TYPE_RSP_ACCEPT;  // AVDTP_MESSAGE_TYPE_OFFSET
	testdata[8] = 2;
	testdata[10] = 2;
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	avdtp_hci->signal.state = BT_AVDTP_STATE_COMPLETE_SIGNALING;
	avdtp_hci->signal.dst_cid = testdata[8];
	avdtp_hci->signal.src_cid = testdata[10];

	testdata[5] = AVDTP_SIGNAL_ID_START;  //AVDTP_SIGNAL_ID_OFFSET
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), true);
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	avdtp_hci->signal.state = BT_AVDTP_STATE_COMPLETE_SIGNALING;
	avdtp_hci->signal.dst_cid = testdata[8];
	avdtp_hci->signal.src_cid = testdata[10];
	testdata[5] = AVDTP_SIGNAL_ID_OPEN;  //AVDTP_SIGNAL_ID_OFFSET
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), false);
	avdtp_hci->signal.state = BT_AVDTP_STATE_COMPLETE_SIGNALING;
	avdtp_hci->signal.dst_cid = testdata[8];
	avdtp_hci->signal.src_cid = testdata[10];
	testdata[5] = AVDTP_SIGNAL_ID_ABORT;  //AVDTP_SIGNAL_ID_OFFSET
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), false);
	avdtp_hci->signal.state = BT_AVDTP_STATE_COMPLETE_SIGNALING;
	avdtp_hci->signal.dst_cid = testdata[8];
	avdtp_hci->signal.src_cid = testdata[10];
	testdata[5] = AVDTP_SIGNAL_ID_DISCOVER;  //AVDTP_SIGNAL_ID_OFFSET
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), false);
	avdtp_hci->signal.state = BT_AVDTP_STATE_COMPLETE_SIGNALING;
	avdtp_hci->signal.dst_cid = testdata[8];
	avdtp_hci->signal.src_cid = testdata[10];
	testdata[5] = AVDTP_SIGNAL_ID_SET_CONF;  //AVDTP_SIGNAL_ID_OFFSET
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), false);

	kunit_info(test, "  message type rsp accept\n");
	testdata[4] = AVDTP_MESSAGE_TYPE_CMD;  // AVDTP_MESSAGE_TYPE_OFFSET
	testdata[5] = AVDTP_SIGNAL_ID_SET_CONF;  //AVDTP_SIGNAL_ID_OFFSET
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	avdtp_hci->signal.state = BT_AVDTP_STATE_COMPLETE_SIGNALING;
	avdtp_hci->signal.dst_cid = testdata[8];
	avdtp_hci->signal.src_cid = testdata[10];
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), true);
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	avdtp_hci->signal.state = BT_AVDTP_STATE_COMPLETE_SIGNALING;
	avdtp_hci->signal.dst_cid = testdata[8];
	avdtp_hci->signal.src_cid = testdata[10];
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), false);
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	avdtp_hci->signal.state = BT_AVDTP_STATE_COMPLETE_SIGNALING;
	avdtp_hci->signal.dst_cid = testdata[8];
	avdtp_hci->signal.src_cid = testdata[10];
	testdata[5] = AVDTP_SIGNAL_ID_ABORT;  //AVDTP_SIGNAL_ID_OFFSET
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), true);

	kunit_info(test, "  message type rsp reset\n");
	testdata[4] = AVDTP_MESSAGE_TYPE_RSP_REJECT;  // AVDTP_MESSAGE_TYPE_OFFSET
	testdata[5] = AVDTP_SIGNAL_ID_SET_CONF;  //AVDTP_SIGNAL_ID_OFFSET
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	avdtp_hci->signal.state = BT_AVDTP_STATE_COMPLETE_SIGNALING;
	avdtp_hci->signal.dst_cid = testdata[8];
	avdtp_hci->signal.src_cid = testdata[10];
	avdtp_hci->tsep_detect.remote_snk_seid_candidate = true;
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), true);
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	avdtp_hci->signal.state = BT_AVDTP_STATE_COMPLETE_SIGNALING;
	avdtp_hci->signal.dst_cid = testdata[8];
	avdtp_hci->signal.src_cid = testdata[10];
	avdtp_hci->tsep_detect.remote_snk_seid_candidate = true;
	scsc_avdtp_detect_rxtx(0, testdata, sizeof(testdata), false);

	KUNIT_SUCCEED(test);
	//KUNIT_FAIL(test, "check\n");
}

static void scsc_avdtp_detect_reset_connection_handle_test(struct kunit *test)
{
	static struct scsc_bt_avdtp_detect_hci_connection *avdtp_hci;
	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(0, true);
	spin_unlock(&avdtp_hci->lock);

	avdtp_hci = scsc_avdtp_detect_find_or_create_hci_connection(1, true);
	spin_unlock(&avdtp_hci->lock);
	scsc_avdtp_detect_reset_connection_handle(0);
	KUNIT_SUCCEED(test);
}

/* Case: START RSP_ACCEPT should mark inactive but keep signaling */
static void test_avdtp_start_active(struct kunit *test)
{
	u16 hci_handle = 0x0600;
	u8 packet[AVDTP_DETECT_MIN_DATA_LENGTH] = {0};
	int len;

	/* Step 1: Establish signaling */
	struct scsc_bt_avdtp_detect_hci_connection *conn =
		helper_establish_crossing_signaling(test, hci_handle);
	KUNIT_ASSERT_NOT_NULL(test, conn);

	/* Step 2: Send START RSP_ACCEPT (TX) */
	u8 start_rsp[2] = { AVDTP_MESSAGE_TYPE_RSP_ACCEPT, AVDTP_SIGNAL_ID_START };
	len = prepare_l2cap_data_packet(packet, conn->signal.dst_cid, start_rsp, sizeof(start_rsp));
	scsc_avdtp_detect_rxtx(hci_handle, packet, len, true);

	/* Step 3: Verify signaling still complete */
	conn = scsc_avdtp_detect_search_hci_connection(hci_handle);
	KUNIT_ASSERT_NOT_NULL(test, conn);
	KUNIT_EXPECT_EQ(test, conn->signal.state, BT_AVDTP_STATE_COMPLETE_SIGNALING);

	/* Cleanup */
	scsc_avdtp_detect_reset_connection_handle(hci_handle);
}

/* Case: RX SET_CONF CMD should update local candidate */
static void test_setconf_cmd_rx_local_candidate(struct kunit *test)
{
	u16 hci_handle = 0x0601;
	u8 packet[AVDTP_DETECT_MIN_DATA_LENGTH] = {0};
	int len;

	/* Step 1: Establish signaling */
	struct scsc_bt_avdtp_detect_hci_connection *conn =
		helper_establish_crossing_signaling(test, hci_handle);
	KUNIT_ASSERT_NOT_NULL(test, conn);
	conn->tsep_detect.local_snk_seid_candidate = 7U; /* initial value */

	/* Step 2: Send SET_CONF CMD (RX) with SEID=5 */
	u8 set_conf_cmd[3] = { AVDTP_MESSAGE_TYPE_CMD, AVDTP_SIGNAL_ID_SET_CONF, (u8)(5U << 2) };
	len = prepare_l2cap_data_packet(packet, conn->signal.src_cid, set_conf_cmd, sizeof(set_conf_cmd));
	scsc_avdtp_detect_rxtx(hci_handle, packet, len, false);

	/* Step 3: Verify local candidate updated to 5 */
	conn = scsc_avdtp_detect_search_hci_connection(hci_handle);
	KUNIT_EXPECT_EQ(test, conn->tsep_detect.local_snk_seid_candidate, 5U);

	/* Cleanup */
	scsc_avdtp_detect_reset_connection_handle(hci_handle);
}

/* Case: TX SET_CONF RSP_REJECT should clear local candidate */
static void test_setconf_rsp_reject_tx(struct kunit *test)
{
	u16 hci_handle = 0x0602;
	u8 packet[AVDTP_DETECT_MIN_DATA_LENGTH] = {0};
	int len;

	/* Step 1: Establish signaling */
	struct scsc_bt_avdtp_detect_hci_connection *conn =
		helper_establish_crossing_signaling(test, hci_handle);
	KUNIT_ASSERT_NOT_NULL(test, conn);
	conn->tsep_detect.local_snk_seid_candidate = 9U;

	/* Step 2: Send SET_CONF RSP_REJECT (TX) */
	u8 rsp_rej[2] = { AVDTP_MESSAGE_TYPE_RSP_REJECT, AVDTP_SIGNAL_ID_SET_CONF };
	len = prepare_l2cap_data_packet(packet, conn->signal.dst_cid, rsp_rej, sizeof(rsp_rej));
	scsc_avdtp_detect_rxtx(hci_handle, packet, len, true);

	/* Step 3: Verify local candidate cleared */
	conn = scsc_avdtp_detect_search_hci_connection(hci_handle);
	KUNIT_EXPECT_EQ(test, conn->tsep_detect.local_snk_seid_candidate, 0U);

	/* Cleanup */
	scsc_avdtp_detect_reset_connection_handle(hci_handle);
}

/* Case: DISCOVER command in TX direction should store local SEID only after OPEN RSP */
static void test_discover_tx_local_seid(struct kunit *test)
{
	u16 hci_handle = 0x0603;
	u8 packet[32] = {0};
	int len;

	struct scsc_bt_avdtp_detect_hci_connection *conn =
		helper_establish_crossing_signaling(test, hci_handle);
	KUNIT_ASSERT_NOT_NULL(test, conn);

	u16 rx_sig_cid = conn->signal.src_cid;
	u16 tx_sig_cid = conn->signal.dst_cid;

	/* Step 1: Receive OPEN RSP (RX) -> opened=true */
	u8 open_rsp[2] = { AVDTP_MESSAGE_TYPE_RSP_ACCEPT, AVDTP_SIGNAL_ID_OPEN };
	len = prepare_l2cap_data_packet(packet, rx_sig_cid, open_rsp, sizeof(open_rsp));
	scsc_avdtp_detect_rxtx(hci_handle, packet, len, false);

	conn = scsc_avdtp_detect_search_hci_connection(hci_handle);
	//KUNIT_EXPECT_TRUE(test, conn->opened);  //not support for telos

	/* Step 2: Send DISCOVER RSP (TX, TSEP=SNK, SEID=4) */
	u8 discover_rsp[4] = { AVDTP_MESSAGE_TYPE_RSP_ACCEPT,
						   AVDTP_SIGNAL_ID_DISCOVER,
						   (u8)(4U << 2), 0x08 };
	len = prepare_l2cap_data_packet(packet, tx_sig_cid, discover_rsp, sizeof(discover_rsp));
	scsc_avdtp_detect_rxtx(hci_handle, packet, len, true);

	/* Step 3: Verify local_snk_seids updated */
	conn = scsc_avdtp_detect_search_hci_connection(hci_handle);
	KUNIT_ASSERT_NOT_NULL(test, conn);
	KUNIT_ASSERT_NOT_NULL(test, conn->tsep_detect.local_snk_seids);
	KUNIT_EXPECT_EQ(test, conn->tsep_detect.local_snk_seids->seid, 4U);

	/* Cleanup */
	scsc_avdtp_detect_reset_connection_handle(hci_handle);
}

/* Case: Search handle with invalid flag should return NULL */
static void test_search_handle_invalid_flag(struct kunit *test)
{
	u16 hci_handle = 0x0604;

	/* Step 1: Search with invalid flag */
	struct scsc_bt_avdtp_detect_hci_connection *conn =
		scsc_avdtp_detect_search_hci_connection(hci_handle | 0x8000);
	KUNIT_EXPECT_PTR_EQ(test, NULL, conn);

	/* No cleanup needed: nothing created */
}

/* Case: Direct reset should remove detection object */
static void test_direct_reset_remove(struct kunit *test)
{
	u16 hci_handle = 0x0605;

	/* Step 1: Establish signaling */
	struct scsc_bt_avdtp_detect_hci_connection *conn =
		helper_establish_crossing_signaling(test, hci_handle);
	KUNIT_ASSERT_NOT_NULL(test, conn);

	/* Step 2: Direct reset */
	bool reset_result = scsc_avdtp_detect_reset_connection_handle(hci_handle);
	KUNIT_EXPECT_TRUE(test, reset_result);

	/* Step 3: Verify detection removed */
	conn = scsc_avdtp_detect_search_hci_connection(hci_handle);
	KUNIT_EXPECT_PTR_EQ(test, NULL, conn);
}

/* Case: Exit should clean up remaining connections */
static void test_avdtp_exit_cleanup(struct kunit *test)
{
	u16 hci_handle = 0x0700;

	/* Step 1: Establish signaling but do not reset */
	struct scsc_bt_avdtp_detect_hci_connection *conn =
		helper_establish_crossing_signaling(test, hci_handle);
	KUNIT_ASSERT_NOT_NULL(test, conn);

	/* Step 2: Call exit directly */
	scsc_avdtp_detect_exit();

	/* Step 3: Verify connections list is empty */
	struct scsc_bt_service *bt_svc = get_bt_service();
	KUNIT_EXPECT_PTR_EQ(test, NULL, bt_svc->avdtp_detect.connections);
}

/* Case: Crash when using handle=0 without handle_valid */
static void test_handle_zero_lock_crash(struct kunit *test)
{
	u16 hci_handle = 0x0000;
	struct scsc_bt_avdtp_detect_hci_connection *conn;

	/* First call: returns a memset-zeroed object, lock not initialized */
	conn = scsc_avdtp_detect_find_or_create_hci_connection(hci_handle, true);
	KUNIT_ASSERT_NOT_NULL(test, conn);

	/* Directly using lock will crash if handle_valid is removed,
	 * because spin_lock_init was never called.
	 */
	if (spin_is_locked(&conn->lock)) {
		spin_unlock(&conn->lock);
	}

	/* Cleanup */
	scsc_avdtp_detect_reset_connection_handle(hci_handle);
}

static int scsc_avdtp_detect_test_init(struct kunit_suite *suite)
{
	struct kunit dummy_test = {0};
	test_common_scsc_bt_module_init_probe(&dummy_test);
	test_common_scsc_bt_module_normal_open(&dummy_test);
	return 0;
}

static void scsc_avdtp_detect_test_exit(struct kunit_suite *suite)
{
	struct kunit dummy_test = {0};
	test_common_scsc_bt_module_normal_close(&dummy_test);
	test_common_scsc_bt_module_remove_exit(&dummy_test);
}


/******************************************************************************
 * Test Suite
 ******************************************************************************/
static struct kunit_case scsc_avdtp_detect_test_cases[] = {
	KUNIT_CASE(scsc_avdtp_detect_rxtx_test),
	KUNIT_CASE(scsc_avdtp_detect_reset_connection_handle_test),

	/* === Miscellaneous Tests === */
	KUNIT_CASE(test_avdtp_start_active),
	KUNIT_CASE(test_setconf_cmd_rx_local_candidate),
	KUNIT_CASE(test_setconf_rsp_reject_tx),
	KUNIT_CASE(test_discover_tx_local_seid),
	KUNIT_CASE(test_search_handle_invalid_flag),
	KUNIT_CASE(test_direct_reset_remove),
	KUNIT_CASE(test_avdtp_exit_cleanup),

	KUNIT_CASE(test_handle_zero_lock_crash),
	{}
};

static struct kunit_suite scsc_avdtp_detect_test_suite = {
	.name = "scsc_avdtp_detect_unittest",
	.test_cases = scsc_avdtp_detect_test_cases,
	.init = NULL,
	.exit = NULL,
	.suite_init = scsc_avdtp_detect_test_init,
	.suite_exit = scsc_avdtp_detect_test_exit,
};

kunit_test_suite(scsc_avdtp_detect_test_suite);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("SSCR");
MODULE_VERSION("development");
MODULE_DESCRIPTION("scsc_bt driver KUnit");
