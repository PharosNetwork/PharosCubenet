// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifdef ENABLE_BABASSL

#include <fcntl.h>
#include <errno.h>
#include <pthread.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdint.h>

#include "src/crypto/impl/local/tass_pcie_api.h"

#include "include/cubenet/utils/utils.h"
#include "include/cubenet/log/logging.h"

#define POLL_INTERNAL_SM2 30000
#define POLL_INTERNAL_SM2_KEYEX 300000
#define POLL_INTERNAL_SM3 30000
#define POLL_INTERNAL_SM4 8000
#define POLL_INTERNAL_RANDOM 10000
#define POLL_INTERNAL_MANAGE 100000

#define release_hanle_mark(fd) ioctl(fd, 0x800A, NULL)

struct CMDLIST{
	CMD_TYPE index_cmd;
	uint32_t task_cmd;
	uint32_t poll_internal;
};

static CMDLIST st_cmdlist[CMD_NUM] = {
	{CMD_RANDOM_GEN, 0x0000c10d, POLL_INTERNAL_RANDOM},
	{CMD_SM2_GEN_KEY, 0x0000c10e, POLL_INTERNAL_SM2},
	{CMD_SM2_SIGN, 0x0000c112, POLL_INTERNAL_SM2},
	{CMD_SM2_VERIFY, 0x0000c113, POLL_INTERNAL_SM2},
	{CMD_SM2_ENCRYPT, 0x0000c114, POLL_INTERNAL_SM2},
	{CMD_SM2_DECRYPT, 0x0000c115, POLL_INTERNAL_SM2},
	{CMD_SM2_KEY_EX, 0x0000c117, POLL_INTERNAL_SM2_KEYEX},
	{CMD_SM2_GETPUB_FROMPRIV, 0x0000c11e, POLL_INTERNAL_SM2},
	{CMD_SM4_GEN_KEY, 0x0000c10f, POLL_INTERNAL_MANAGE},
	{CMD_SM4_ECB_ENCRYPT, 0x00009000, POLL_INTERNAL_SM4},
	{CMD_SM4_ECB_DECRYPT, 0x00009100, POLL_INTERNAL_SM4},
	{CMD_SM4_CBC_ENCRYPT, 0x00009010, POLL_INTERNAL_SM4},
	{CMD_SM4_CBC_DECRYPT, 0x00009110, POLL_INTERNAL_SM4},
	{CMD_SM4_GEN_MAC, 0x00009111, POLL_INTERNAL_SM4},
	{CMD_SM3_ONE_PACK, 0x00008000, POLL_INTERNAL_SM3},
	{CMD_SM3_INIT, 0x00008100, POLL_INTERNAL_SM3},
	{CMD_SM3_UPDATE, 0x00008200, POLL_INTERNAL_SM3},
	{CMD_SM3_FINAL, 0x00008300, POLL_INTERNAL_SM3},
	{CMD_SSL_GEN_MASTERKEY, 0x0000c127, POLL_INTERNAL_SM3},
	{CMD_SSL_GEN_WORKEY, 0x0000c128, POLL_INTERNAL_SM3}
};

struct CARD_INFO{
	char name[264];	// device name
};

static CARD_INFO g_card_info;
static bool g_init_flg = false;

void tass_sm2_trans_input(CMD_TYPE index_cmd, uint8_t* in, int inl) {
	if ((index_cmd == CMD_SM2_ENCRYPT) || (index_cmd == CMD_SM2_DECRYPT)) {
		uint8_t tmp[2048] = {};
		int dlen = 0, i, loop, offset;

		offset = (index_cmd == CMD_SM2_ENCRYPT)? 80:144;

		if (inl > offset) {
			dlen = inl-offset;
			loop = dlen>>5;
			memcpy(tmp, in+offset, dlen);

			for (i=0; i<loop; i++) {
				memcpy(reinterpret_cast<uint8_t *>(in+offset+(i*32)), tmp+dlen-(i+1)*32, 32);
			}
			memcpy(reinterpret_cast<uint8_t *>(in+offset+(i*32)), tmp, dlen & 0x1f);
		}
	}
}

void tass_sm2_trans_output(CMD_TYPE index_cmd, uint8_t *out, int *outl) {
	if ( (index_cmd == CMD_SM2_ENCRYPT) || (index_cmd == CMD_SM2_DECRYPT) || (index_cmd == CMD_SM2_KEY_EX) ) {
		uint8_t tmp[2048] = {0};
		int dlen = 0, i, loop, offset;
		offset = (index_cmd == CMD_SM2_ENCRYPT)? 112:16;

		if (*outl > offset) {
			dlen = (*outl)-offset;
			loop = dlen>>5;
			memcpy(tmp, out+offset, dlen);
			for (i=0; i<loop;i++) {
				memcpy(out+(*outl)-(i+1)*32, tmp+(i*32), 32);
			}
			memcpy(out+offset, tmp+(i*32), dlen & 0x1f);
		}
	}
}

bool tass_pcie_card_init(void) {
	DIR	*dir;
	struct dirent entry, *ptr;

	if (g_init_flg) {
		return true;
	}
	memset(g_card_info.name, 0x0, sizeof(g_card_info.name));

	dir = opendir("/dev");
	ptr = NULL;
	for ( ; ; ) {
		readdir_r(dir, &entry, &ptr);
		if (NULL == ptr) {
			break;
		}
		if ('.' == entry.d_name[0]) {
			if ('\0' == entry.d_name[1]) {
				continue;
			}
			if (('.' == entry.d_name[1]) && ('\0' == entry.d_name[2])) {
				continue;
			}
		}
		if (0 == memcmp(entry.d_name, "tass_pci", 8)) {
			snprintf(g_card_info.name, sizeof(g_card_info.name)-1, "/dev/%s", entry.d_name);
            g_init_flg = true;
            break;
		}
	}
	closedir(dir);

	return g_init_flg;
}

int tass_pcie_open_fd(void) {
	if (!g_init_flg) {
		return -1;
	} else {
		return open(g_card_info.name, O_RDWR);
	}
}

int tass_pcie_close_fd(int fd) {
	return close(fd);
}

bool tass_pcie_cmd_run(int fd, CMD_TYPE index_cmd, uint32_t timeout,
	uint8_t* in, int inl, uint8_t* out, int* outl) {
	int len;
	uint64_t max_time = timeout * 1000;
	struct timeval t0;
	struct timeval t1;

	if (0 > fd) {
		return false;
	}

	if (index_cmd > CMD_NUM) {
		// index_cmd invalid
		return false;
	}

	if (!in) {
		// invalid in
		return false;
	}

	if (inl > 2048 || inl < 16) {
		// invalid inl
		return false;
	}

	if (!out || !outl || *outl < 1024) {
		// invalid out or outl
		if (outl) {
			// invalid outl
		}
		return false;
	}

	auto head32 = reinterpret_cast<uint32_t*>(in);
	if ((uint32_t)inl !=  head32[3]+16) {
		// inl wrong value
		return false;
	}

	if (st_cmdlist[index_cmd].task_cmd != (head32[2] & 0x0000ffff)) {
		// invalid task_cmd
		return false;
	}

	if (!g_init_flg) {
		return false;
	}

	tass_sm2_trans_input(index_cmd, reinterpret_cast<uint8_t *>(in), inl);

	struct timespec req_time = {};
	req_time.tv_nsec = st_cmdlist[index_cmd].poll_internal;
	gettimeofday(&t0, NULL);
	do {
		len = write(fd, in, inl);
		if ((0 >= len) && (EBUSY != errno)) {
			// write command %s to tass pcie hsm failed
			return errno;
		}

		gettimeofday(&t1, NULL);
	} while ((0 >= len) && (static_cast<uint64_t>(1000000 * (t1.tv_sec - t0.tv_sec) + (t1.tv_usec - t0.tv_usec)) < max_time));

	if (len < 0) {
		// len < 0, TPCIE_ERROR_TIMEOUT
		return false;
	}

	if (len != inl) {
		// len != inl, TPCIE_ERROR_WRITE_NOT_EQ
		return false;
	}

	do {
		nanosleep(&req_time, NULL);
		len = read(fd, out, *outl);
		if ((0 >= len) && (EAGAIN != errno)) {
			release_hanle_mark(fd);
			// read command %s from tass pcie hsm failed
			return false;
		}
		gettimeofday(&t1, NULL);
	} while ((0 >= len) && (static_cast<uint64_t>(1000000 * (t1.tv_sec - t0.tv_sec) + (t1.tv_usec - t0.tv_usec)) < max_time));

	// read success
	if (len > 0) {
		*outl = len;
		tass_sm2_trans_output(index_cmd, out, outl);

		head32 = reinterpret_cast<uint32_t *>(out);
		if (head32[2] != 0) {
			CUBE_LOG_ERROR("head32[2] != 0, %08X\r\n", head32[2]);
		}
		return true;
	} else {
		*outl = 0;
		release_hanle_mark(fd);
		// read command %s from tass pcie hsm timeout
		return false;
	}

	return true;
}

#endif // ENABLE_BABASSL
