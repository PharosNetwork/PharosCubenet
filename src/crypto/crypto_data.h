// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_CRYPTO_DATA_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_CRYPTO_DATA_H_

#include <string>
#include <map>
#include <set>
#include <utility>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/utils/utils.h"

#include "src/crypto/algo_id.h"
#include "src/crypto/crypto_status.h"

namespace cubenet {
namespace mycrypto {

// fingerprint : <pubkey, weight>
using PubkeyMap = std::map<bytes, std::set<std::pair<PublicKey, int>>>;

class Keypair {
public:
    Keypair();

public:
    Status SetPublicKey(bytes const& in);
    Status SetPrivateKey(bytes const &in);

    Status GetPublicKey(bytes& out);
    Status GetPrivateKey(bytes& out);

    bool IsPubkey();
    bool IsPrivkey();

public:
    Status FromBytes(bytes const& in, bool is_public);
    Status ToBytes(bytes& out, bool is_public);

public:
    KeyType type_ = KeyType::UNKNOWN;
    PrivateKey privkey_id_;  /* maybe private key identity, other than privkey itself */
    PublicKey pubkey_id_;
};

class PkeySignature {
public:
    PkeySignature();
    PkeySignature(AlgoId algo, const bytes& pubkey, const bytes& sig);

public:
//    bool FromBytes(bytes const& in);
    Status FromBytes(bytes const& in);
    bytes ToBytes();

    static bytes CalcPubkeyFingerprint(const PublicKey& pubkey);

public:
    AlgoId algo_ = AlgoId::UNKNOWN;     // 2 bytes
    bytes pubkeyfp_;                    // 4 bytes
    bytes sig_;                         // var len
};

class PkeyCiphertext {
public:
    PkeyCiphertext();
    PkeyCiphertext(AlgoId algo, const bytes& pubkey, const bytes& ciphertext);

public:
    Status FromBytes(bytes const& in);
    bytes ToBytes();

    static bytes CalcPubkeyFingerprint(const PublicKey& pubkey);

public:
    AlgoId algo_ = AlgoId::UNKNOWN;     // 2 bytes
    bytes pubkeyfp_;                    // 4 bytes
    bytes ciphertext_;                         // var len
};

class SymCiphertext {
public:
    SymCiphertext() = default;
    SymCiphertext(AlgoId algo, const bytes& iv, const bytes& tag, const bytes& encrypted);

public:
//    bool FromBytes(bytes const& in);
    Status FromBytes(bytes const& in);
    bytes ToBytes();
    static const size_t min_len_ = 2 + 12 + 16 + 1;

public:
    AlgoId algo_ = AlgoId::UNKNOWN;     // 2 bytes
    bytes iv_;                          // 12 bytes
    bytes tag_;                         // 16 bytes
    bytes encrypted_;                   // var len
};

}  // namespace mycrypto
}  // namespace cubenet

#endif // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_CRYPTO_DATA_H_
