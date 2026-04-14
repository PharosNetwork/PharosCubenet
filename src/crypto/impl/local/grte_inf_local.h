// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_GRTE_INF_LOCAL_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_GRTE_INF_LOCAL_H_

#include <map>
#include <memory>

#include <pthread.h>
#include <stdint.h>

#include "src/crypto/impl/local/tass_pcie_api.h"
#include "src/crypto/impl/local/fapp_ssl_server_pub.h"

namespace cubenet {
namespace mycrypto {

class GrteInfLocal {
public:
	GrteInfLocal();
	~GrteInfLocal();

	bool _cmd_run(CMD_TYPE index_cmd, uint32_t timeout, uint8_t* in, int inl, uint8_t* out, int* outl, bool async);
	int _close_fd(void);
	int _open_fd(void);

	int fd_card;
};
using GrteInfLocalPtr = std::shared_ptr<GrteInfLocal>;

}  // namespace mycrypto
}  // namespace cubenet

#endif    // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_GRTE_INF_LOCAL_H_
