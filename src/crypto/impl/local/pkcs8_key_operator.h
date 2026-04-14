// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_PKCS8_KEY_OPERATOR_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_PKCS8_KEY_OPERATOR_H_

#include <memory>
#include <string>
#include "src/crypto/mycrypto.h"

namespace cubenet {
namespace mycrypto {

class Pkcs8KeyOperator : public KeyOperator {
public:
    ~Pkcs8KeyOperator() override = default;
    Pkcs8KeyOperator() = default;
    Pkcs8KeyOperator(Pkcs8KeyOperator const& k) = default;

//     SignerBasePtr CreateSigner(Keypair const& keypair) override;
//     PkeyCipherBasePtr CreatePkeyCipher(Keypair const& keypair) override;
//     EnvelopeBasePtr CreateEnvelope(Keypair const& keypair) override;

     Status Generate(KeyType type, Keypair& keypair) override;
     Status Load(std::string const& arg1, std::string const& arg2, Keypair& keypair) override;
     Status Save(Keypair const& keypair, std::string const& arg1, std::string const& arg2) override;
     Status LoadFromPubkey(bytes const& pubkey_bytes, Keypair& keypair) override;
     Status LoadFromPrivkey(bytes const& privkey_bytes, Keypair& keypair) override;
     Status GetPubkeyFromFile(std::string const& path, bytes &pubkey_bytes) override;// only for sgx
     Status FromBytes(bytes const &in, bool is_public, Keypair& keypair);
     Status GetPubkeyFromPrivkey_raw1(bytes const &in, KeyType type, bytes& out);

};
using Pkcs8KeyOperatorPtr = std::shared_ptr<Pkcs8KeyOperator>;

} // namespace mycrypto
} // namespace cubenet

#endif // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_PKCS8_KEY_OPERATOR_H_
