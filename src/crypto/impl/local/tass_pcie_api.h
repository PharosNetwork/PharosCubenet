// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#ifndef _TASS_PCIE_API_H_
#define _TASS_PCIE_API_H_

#include <stdint.h>

typedef enum eCMD_TYPE {
	CMD_RANDOM_GEN = 0,
	CMD_SM2_GEN_KEY,
	CMD_SM2_SIGN,
	CMD_SM2_VERIFY,
	CMD_SM2_ENCRYPT,
	CMD_SM2_DECRYPT,
	CMD_SM2_KEY_EX,
	CMD_SM2_GETPUB_FROMPRIV,
	CMD_SM4_GEN_KEY,
	CMD_SM4_ECB_ENCRYPT,
	CMD_SM4_ECB_DECRYPT,
	CMD_SM4_CBC_ENCRYPT,
	CMD_SM4_CBC_DECRYPT,
	CMD_SM4_GEN_MAC,
	CMD_SM3_ONE_PACK,
	CMD_SM3_INIT,
	CMD_SM3_UPDATE,
	CMD_SM3_FINAL,
	CMD_SSL_GEN_MASTERKEY,
	CMD_SSL_GEN_WORKEY,
	CMD_NUM
} CMD_TYPE;

void tass_sm2_trans_input(CMD_TYPE index_cmd, uint8_t* in, int inl);
void tass_sm2_trans_output(CMD_TYPE index_cmd, uint8_t *out, int *outl);

bool tass_pcie_card_init(void);
int tass_pcie_open_fd(void);
int tass_pcie_close_fd(int fd);
bool tass_pcie_cmd_run(int fd, CMD_TYPE index_cmd, uint32_t timeout,
	uint8_t* in, int inl,
	uint8_t* out, int* outl);

#endif
