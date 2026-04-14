// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/algo_id.h"

#include <map>

namespace cubenet {
namespace mycrypto {

std::map<KeyType, AlgoId> KeyAlgoMap::key_signer_mapping = {
#ifdef ENABLE_BABASSL
        { KeyType::KEY_ECCK1_PKCS8, AlgoId::SIGNER_ECCK1_LOCAL_V0 },
        { KeyType::KEY_ECCR1_PKCS8, AlgoId::SIGNER_ECCR1_LOCAL_V1 },
        { KeyType::KEY_SM2_PKCS8, AlgoId::SIGNER_SM2_LOCAL_V1 },
#else
        { KeyType::KEY_ECCK1_PKCS8, AlgoId::SIGNER_ECCK1_CRYPTOX_V0 },
        { KeyType::KEY_ECCR1_PKCS8, AlgoId::SIGNER_ECCR1_CRYPTOX_V1 },
        { KeyType::KEY_SM2_PKCS8, AlgoId::SIGNER_SM2_CRYPTOX_V1 },
#endif
        { KeyType::KEY_RSA2048_PKCS8, AlgoId::SIGNER_RSA_LOCAL_V1 },
};

std::map<KeyType, AlgoId> KeyAlgoMap::key_pkey_cipher_mapping = {
#ifdef ENABLE_BABASSL
        { KeyType::KEY_ECCK1_PKCS8, AlgoId::PKEY_CIPHER_ECCK1_LOCAL_V1 },
        { KeyType::KEY_ECCR1_PKCS8, AlgoId::PKEY_CIPHER_ECCR1_LOCAL_V1 },
        { KeyType::KEY_SM2_PKCS8, AlgoId::PKEY_CIPHER_SM2_LOCAL_V1 },
#else
        { KeyType::KEY_ECCK1_PKCS8, AlgoId::PKEY_CIPHER_ECCK1_CRYPTOX_V1 },
        { KeyType::KEY_ECCR1_PKCS8, AlgoId::PKEY_CIPHER_ECCR1_CRYPTOX_V1 },
        { KeyType::KEY_SM2_PKCS8, AlgoId::PKEY_CIPHER_SM2_CRYPTOX_V1 },
#endif
        { KeyType::KEY_RSA2048_PKCS8, AlgoId::PKEY_CIPHER_RSA_OAEP_LOCAL_V1 },
};

std::map<KeyType, AlgoId> KeyAlgoMap::key_envelope_mapping = {
#ifdef ENABLE_BABASSL
        { KeyType::KEY_ECCK1_PKCS8, AlgoId::ENVELOPE_ECCK1_LOCAL_V1 },
        { KeyType::KEY_ECCR1_PKCS8, AlgoId::ENVELOPE_ECCR1_LOCAL_V1 },
        { KeyType::KEY_SM2_PKCS8, AlgoId::ENVELOPE_SM2_LOCAL_V1 },
#else
        { KeyType::KEY_ECCK1_PKCS8, AlgoId::ENVELOPE_ECCK1_CRYPTOX_V1 },
        { KeyType::KEY_ECCR1_PKCS8, AlgoId::ENVELOPE_ECCR1_CRYPTOX_V1 },
        { KeyType::KEY_SM2_PKCS8, AlgoId::ENVELOPE_SM2_CRYPTOX_V1 },
#endif
        { KeyType::KEY_RSA2048_PKCS8, AlgoId::ENVELOPE_RSA_LOCAL_V1 },
};

/* static */ AlgoId KeyAlgoMap::GetSignerAlgoByKeyType(KeyType kt) {
    auto it = key_signer_mapping.find(kt);
    if (it == key_signer_mapping.end())
        return AlgoId::UNKNOWN;
    else
        return it->second;
}

/* static */ AlgoId KeyAlgoMap::GetPkeyCipherAlgoByKeyType(KeyType kt) {
    auto it = key_pkey_cipher_mapping.find(kt);
    if (it == key_pkey_cipher_mapping.end())
        return AlgoId::UNKNOWN;
    else
        return it->second;
}

/* static */ AlgoId KeyAlgoMap::GetEnvelopeAlgoByKeyType(KeyType kt) {
    auto it = key_envelope_mapping.find(kt);
    if (it == key_envelope_mapping.end())
        return AlgoId::UNKNOWN;
    else
        return it->second;
}

}  // namespace mycrypto
}  // namespace cubenet
