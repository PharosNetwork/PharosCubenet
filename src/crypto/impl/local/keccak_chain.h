// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_KECCAK_FIPS202_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_KECCAK_FIPS202_H_

#define __STDC_WANT_LIB_EXT1__ 1

#include <stdint.h>
#include <stdlib.h>

#define chain_decshake(bits) \
  int shake##bits(uint8_t*, size_t, const uint8_t*, size_t);

#define chain_decsha3(bits) \
  int sha3_##bits(uint8_t*, size_t, const uint8_t*, size_t);

#define chain_deckeccak(bits) \
  int keccak_##bits(uint8_t*, size_t, const uint8_t*, size_t);

namespace cubenet {
namespace mycrypto {

chain_decshake(128)
chain_decshake(256)

chain_decsha3(224)
chain_decsha3(256)
chain_decsha3(384)
chain_decsha3(512)

chain_deckeccak(224)
chain_deckeccak(256)
chain_deckeccak(384)
chain_deckeccak(512)

}  // namespace mycrypto
}  // namespace cubenet

#endif  // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_KECCAK_FIPS202_H_
