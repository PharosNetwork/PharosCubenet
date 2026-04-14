// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_GRTE_PKCS8_KEY_OPERATOR_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_GRTE_PKCS8_KEY_OPERATOR_H_

#include <memory>
#include <string>

#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"
#include "src/crypto/impl/local/grte_inf_local.h"
#include "src/crypto/crypto_engine_info.h"
namespace cubenet {
namespace mycrypto {

class GrtePkcs8KeyOperator : public KeyOperator {
public:
	~GrtePkcs8KeyOperator(void) override;
	GrtePkcs8KeyOperator(void);
	GrtePkcs8KeyOperator(GrtePkcs8KeyOperator const& k) = default;

	Status Generate(KeyType type, Keypair& keypair) override;
	Status Load(std::string const& arg1, std::string const& arg2, Keypair& keypair) override;
	Status Save(Keypair const& keypair, std::string const& arg1, std::string const& arg2) override;
	Status LoadFromPubkey(bytes const& pubkey_bytes, Keypair& keypair) override;
	Status LoadFromPrivkey(bytes const& privkey_bytes, Keypair& keypair) override;
	Status GetPubkeyFromFile(std::string const& path, bytes &pubkey_bytes) override;// only for sgx
	Status FromBytes(bytes const &in, bool is_public, Keypair& keypair);
	Status GetPubkeyFromPrivkey_raw1(bytes const &in, KeyType type, bytes& out);

private:
	EVP_PKEY* Sm2KeyBytes2EvpPkey(bytes const& privkey, int nid, bytes const& pubkey);
};
using GrtePkcs8KeyOperatorPtr = std::shared_ptr<GrtePkcs8KeyOperator>;

} // namespace mycrypto
} // namespace cubenet

#endif // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_GRTE_PKCS8_KEY_OPERATOR_H_
