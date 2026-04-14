// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef __FAPP_SSL_SERVER_PUB_H__
#define __FAPP_SSL_SERVER_PUB_H__
/* ============================================================ */
typedef struct {
	uint32_t uReqHead;
	uint32_t uTaskId;
	uint32_t uCmdCode;
	uint32_t uDGLen;
} GRTE_TC_CMD_HEAD;

typedef struct {
    GRTE_TC_CMD_HEAD tch;
} GRTE_TC_SM2_KEYGEN_IN;

typedef struct {
    GRTE_TC_CMD_HEAD tch;
	uint8_t ktype;
	uint8_t kVersion;
	uint8_t bsID[2];
	uint8_t oid[19];
	uint8_t unused[9];
	uint8_t pub[64];
	uint8_t d[32];
} GRTE_TC_SM2_KEYGEN_OUT;

typedef struct {
	GRTE_TC_CMD_HEAD tch;
	uint8_t key[32];
	uint8_t dgst[32];
} GRTE_TC_SM2_SIGN_IN;

typedef struct {
    GRTE_TC_CMD_HEAD tch;
	uint8_t r[32];
	uint8_t s[32];
} GRTE_TC_SM2_SIGN_OUT;

typedef struct {
    GRTE_TC_CMD_HEAD tch;
	uint8_t pub[64];
	uint8_t dgst[32];
	uint8_t sig[64];
} GRTE_TC_SM2_VERIFY_IN;;

typedef struct {
	GRTE_TC_CMD_HEAD tch;
} GRTE_TC_SM2_VERIFY_OUT;

typedef struct {
	GRTE_TC_CMD_HEAD tch;
	uint8_t pub[64];
	uint8_t msg[1280];
} GRTE_TC_SM2_ENC_IN;

typedef struct {
	GRTE_TC_CMD_HEAD tch;
	uint8_t C1[64];
	uint8_t C3[32];
	uint8_t C2[1280];
} GRTE_TC_SM2_ENC_OUT;

typedef struct {
	GRTE_TC_CMD_HEAD tch;
	uint8_t key[32];
	uint8_t C1[64];
	uint8_t C3[32];
	uint8_t C2[1280];
} GRTE_TC_SM2_DEC_IN;

typedef struct {
	GRTE_TC_CMD_HEAD tch;
	uint8_t msg[1280];
} GRTE_TC_SM2_DEC_OUT;

#endif
