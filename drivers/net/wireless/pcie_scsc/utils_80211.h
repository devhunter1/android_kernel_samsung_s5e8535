/* SPDX-License-Identifier: <SPDX License Expression> */
/*****************************************************************************
 *
 * Copyright (c) 2012 - 2024 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/

#ifndef __SLSI_UTILS_80211_H__
#define __SLSI_UTILS_80211_H__

#define SLSI_WLAN_AKM_SUITE_SAE_EXT_KEY       SUITE(0x000FAC, 24)
#define SLSI_WLAN_AKM_SUITE_FT_SAE_EXT_KEY    SUITE(0x000FAC, 25)

#if (LINUX_VERSION_CODE < KERNEL_VERSION(5, 7, 0))
#define WLAN_AKM_SUITE_OWE                    SUITE(0x000FAC, 18)
#define WLAN_AKM_SUITE_FT_PSK_SHA384            SUITE(0x000FAC, 19)
#define WLAN_AKM_SUITE_PSK_SHA384               SUITE(0x000FAC, 20)

#endif

#if (LINUX_VERSION_CODE < KERNEL_VERSION(4, 12, 0))
#define WLAN_AKM_SUITE_FILS_SHA256            SUITE(0x000FAC, 14)
#define WLAN_AKM_SUITE_FILS_SHA384            SUITE(0x000FAC, 15)
#define WLAN_AKM_SUITE_FT_FILS_SHA256         SUITE(0x000FAC, 16)
#define WLAN_AKM_SUITE_FT_FILS_SHA384         SUITE(0x000FAC, 17)
#endif

#define SLSI_RSN_SELECTOR(a, b, c, d) \
	                ((((u32) (a)) << 24) | (((u32) (b)) << 16) | (((u32) (c)) << 8) |  (u32) (d))

#define SLSI_RSN_AUTH_KEY_MGMT_PASN SLSI_RSN_SELECTOR(0x00, 0x0f, 0xac, 21)
#define SLSI_RSN_AUTH_KEY_MGMT_FT_802_1X_SHA384_UNRESTRICTED \
	                SLSI_RSN_SELECTOR(0x00, 0x0f, 0xac, 22)
#define SLSI_RSN_AUTH_KEY_MGMT_802_1X_SHA384 SLSI_RSN_SELECTOR(0x00, 0x0f, 0xac, 23)

#define SLSI_RSNE_OVERRIDE_IE_VENDOR_TYPE 0x29
#define SLSI_RSNE_OVERRIDE_2_IE_VENDOR_TYPE 0x2a
#define SLSI_RSNXE_OVERRIDE_IE_VENDOR_TYPE 0x2b
#define SLSI_RSN_SELECTION_IE_VENDOR_TYPE 0x2c
#define SLSI_RSN_SELECTION_IE_LEN 5

/* Calculate the position of AKM suite count in RSNIE
 * RSNIE TAG(1 byte) + length(1 byte) + version(2 byte) + Group cipher suite(4 bytes)
 * Pairwise Cipher Suite Count(2) + pairwise suite count * 4.
 */
#define SLSI_RSNIE_MIN_LEN	10
#define SLSI_RSNIE_AKM_OFFSET	8

/* Calculate the position of AKM suite in RSNE Override element
 * ELEMENT ID (dd)(1 byte) + length(1 byte) + vendor oui(4 bytes)+
 * version(2 byte) + Group cipher suite(4 bytes) +
 * pairwise suite count(2 byte) + pairwise suite count * 4 + AKM suite count(2 byte)
 * pos is the array index not length
 */
#define SLSI_RSNO_MIN_LEN	12
#define SLSI_RSNO_AKM_OFFSET	12
#define SLSI_RSNIE_MIN_HDR_LEN	2
#define SLSI_RSNIE_LEN_POS	1

static inline bool slsi_check_akm(const u8 *rsnie, size_t len, int min_len,
				   int akm_pos_offset, const u32 *akm_suites, size_t n_akm_suites)
{
	int pos, rsn_akm_count, rsn_len;
	int i;
	u32 rsn_akm;
	size_t t;

	if (!rsnie)
		return false;

	if (len < SLSI_RSNIE_MIN_HDR_LEN || len < rsnie[SLSI_RSNIE_LEN_POS])
		return false;

	if (rsnie[SLSI_RSNIE_LEN_POS] < min_len)
		return false;

	pos = akm_pos_offset + 2 + ((rsnie[akm_pos_offset] | (rsnie[akm_pos_offset + 1] << 8)) * 4);
	if ((pos + 2) > (rsnie[SLSI_RSNIE_LEN_POS] + 2))
		return false;

	rsn_akm_count = rsnie[pos] | (rsnie[pos + 1] << 8);
	rsn_len = pos + rsn_akm_count * 4;
	if (rsn_len > (rsnie[SLSI_RSNIE_LEN_POS] + 2))
		return false;

	pos += 2;
	for (i = 0; i < rsn_akm_count; i++) {
		rsn_akm = __cpu_to_be32(*(u32 *)&rsnie[pos]);

		for (t = 0; t < n_akm_suites; t++) {
			if (rsn_akm == akm_suites[t])
				return true;
		}
		pos += 4;
	}
	return false;
}

static inline bool slsi_is_wpa3_support(const u8 *rsnie, size_t len)
{
	const u32 wpa3_suites[] = {
		WLAN_AKM_SUITE_SAE,
		WLAN_AKM_SUITE_FT_OVER_SAE,
		SLSI_WLAN_AKM_SUITE_SAE_EXT_KEY,
		SLSI_WLAN_AKM_SUITE_FT_SAE_EXT_KEY,
	};

	return slsi_check_akm(rsnie, len, SLSI_RSNIE_MIN_LEN, SLSI_RSNIE_AKM_OFFSET, wpa3_suites,
			      ARRAY_SIZE(wpa3_suites));
}

static inline bool slsi_is_owe_support(const u8 *rsnie, int len)
{
	const u32 owe_suite[] = {WLAN_AKM_SUITE_OWE};

	return slsi_check_akm(rsnie, len, SLSI_RSNIE_MIN_LEN, SLSI_RSNIE_AKM_OFFSET, owe_suite,
			      ARRAY_SIZE(owe_suite));
}

static inline bool slsi_is_fils_akm(const u8 *rsnie, int len, enum nl80211_auth_type auth_type)
{
	const u32 fils_suite[] = {
		WLAN_AKM_SUITE_FILS_SHA256,
		WLAN_AKM_SUITE_FT_FILS_SHA256,
		WLAN_AKM_SUITE_FILS_SHA384,
		WLAN_AKM_SUITE_FT_FILS_SHA384
	};

	if (auth_type == NL80211_AUTHTYPE_FILS_SK ||
	    auth_type == NL80211_AUTHTYPE_FILS_SK_PFS ||
	    auth_type == NL80211_AUTHTYPE_FILS_PK)
		return true;

	return slsi_check_akm(rsnie, len, SLSI_RSNIE_MIN_LEN, SLSI_RSNIE_AKM_OFFSET, fils_suite,
			      ARRAY_SIZE(fils_suite));
}

#ifdef CONFIG_SCSC_WLAN_EHT
static inline bool slsi_is_rsno_wpa3_owe_support(const u8 *rsnie, int len)
{
	const u32 wpa3_owe_suite[] = {
		WLAN_AKM_SUITE_SAE,
		WLAN_AKM_SUITE_FT_OVER_SAE,
		SLSI_WLAN_AKM_SUITE_SAE_EXT_KEY,
		SLSI_WLAN_AKM_SUITE_FT_SAE_EXT_KEY,
		WLAN_AKM_SUITE_OWE
	};

	return slsi_check_akm(rsnie, len, SLSI_RSNO_MIN_LEN, SLSI_RSNO_AKM_OFFSET, wpa3_owe_suite,
			      ARRAY_SIZE(wpa3_owe_suite));
}
#endif
#endif
