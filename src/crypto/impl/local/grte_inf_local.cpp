// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifdef ENABLE_BABASSL

#include "src/crypto/impl/local/tass_pcie_api.h"
#include "src/crypto/impl/local/grte_inf_local.h"

#include "include/cubenet/utils/utils.h"
#include "include/cubenet/log/logging.h"

namespace cubenet {
namespace mycrypto {

GrteInfLocal::GrteInfLocal() {
	fd_card = -1;
	if(false == tass_pcie_card_init()) {
		CUBE_LOG_ERROR("tass_pcie_card_init failed\n");
	}
}

GrteInfLocal::~GrteInfLocal() {
	if(0 <= fd_card) {
		_close_fd();
	}
}

int GrteInfLocal::_open_fd(void) {
	fd_card = tass_pcie_open_fd();
	return fd_card;
}

int GrteInfLocal::_close_fd(void) {
	auto ret = tass_pcie_close_fd(fd_card);
	fd_card = -1;
	return ret;
}

bool GrteInfLocal::_cmd_run(CMD_TYPE index_cmd, uint32_t timeout,
							uint8_t* in, int inl, uint8_t* out, int* outl, bool async) {
	return tass_pcie_cmd_run(fd_card, index_cmd, timeout, in, inl, out, outl);
}

} // namespace mycrypto
} // namespace cubenet

#endif // ENABLE_BABASSL
