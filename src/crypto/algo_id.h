// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_ALGO_ID_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_ALGO_ID_H_

#include <cstdint>
#include <map>

namespace cubenet {
namespace mycrypto {

enum class KeyType : std::uint16_t {
    UNKNOWN                         = 0,

    KEY_ECCK1_PKCS8                 = 1,
    KEY_PKCS8_START                 = KEY_ECCK1_PKCS8,
    KEY_ECCR1_PKCS8                 = 2,
    KEY_SM2_PKCS8                   = 3,
    KEY_RSA2048_PKCS8               = 4,
    KEY_PKCS8_END                   = KEY_RSA2048_PKCS8,
};

enum class AlgoId : std::uint16_t {
    UNKNOWN                         = 0,

    SIGNER_ECCK1_LOCAL_V0           = 1,   /* classic signer, No internal hash, message should be a digest*/
    SIGNER_ECCR1_LOCAL_V1           = 2,   /* No internal hash, message should be a digest */
    SIGNER_SM2_LOCAL_V1             = 3,
    SIGNER_RSA_LOCAL_V1             = 4,   /* No hash in */

    PKEY_CIPHER_RSA_OAEP_LOCAL_V0   = 100,
    PKEY_CIPHER_ECCK1_LOCAL_V1      = 101,
    PKEY_CIPHER_SM2_LOCAL_V1        = 102,
    PKEY_CIPHER_RSA_OAEP_LOCAL_V1   = 103,
    PKEY_CIPHER_ECCR1_LOCAL_V1      = 104, /* 0x0064 */


    CIPHER_AES_GCM_LOCAL_V1         = 201,
    CIPHER_SM4_CBC_LOCAL_V1         = 202,  /* openssl have no SM4-GCM support */
    CIPHER_SM4_GCM_LOCAL_V1         = 203,

    ENVELOPE_RSA_LOCAL_SGX          = 300,
    ENVELOPE_ECCK1_LOCAL_V1         = 301,
    ENVELOPE_RSA_LOCAL_V1           = 302,
    ENVELOPE_SM2_LOCAL_V1           = 303,
    ENVELOPE_ECCK1_LOCAL_SGX        = 304,
    ENVELOPE_ECCR1_LOCAL_V1         = 305,
    ENVELOPE_SM2_LOCAL_SGX          = 306,

    // CRYPTOX
    SIGNER_ECCK1_CRYPTOX_V0           = 1001,
    SIGNER_ECCR1_CRYPTOX_V1           = 1002,
    SIGNER_SM2_CRYPTOX_V1             = 1003,
    SIGNER_RSA_CRYPTOX_V1             = 1004,

    PKEY_CIPHER_RSA_OAEP_CRYPTOX_V0   = 1100,
    PKEY_CIPHER_ECCK1_CRYPTOX_V1      = 1101,
    PKEY_CIPHER_SM2_CRYPTOX_V1        = 1102,
    PKEY_CIPHER_RSA_OAEP_CRYPTOX_V1   = 1103,
    PKEY_CIPHER_ECCR1_CRYPTOX_V1      = 1104,

    CIPHER_AES_GCM_CRYPTOX_V1         = 1201,
    CIPHER_SM4_CBC_CRYPTOX_V1         = 1202,
    CIPHER_SM4_GCM_CRYPTOX_V1         = 1203,

    ENVELOPE_RSA_CRYPTOX_SGX          = 1300,
    ENVELOPE_ECCK1_CRYPTOX_V1         = 1301,
    ENVELOPE_RSA_CRYPTOX_V1           = 1302,
    ENVELOPE_SM2_CRYPTOX_V1           = 1303,
    ENVELOPE_ECCK1_CRYPTOX_SGX        = 1304,
    ENVELOPE_ECCR1_CRYPTOX_V1         = 1305,
};

enum class DigestType : std::uint16_t {
    UNKNOWN                         = 0,

    SHA256                          = 1,
    SM3                             = 2,
    KECCAK256                       = 3,

    DEDAULT                         = 16,
};

class KeyAlgoMap {
public:
    static AlgoId GetSignerAlgoByKeyType(KeyType kt);
    static AlgoId GetPkeyCipherAlgoByKeyType(KeyType kt);
    static AlgoId GetEnvelopeAlgoByKeyType(KeyType kt);

private:
    static std::map<KeyType, AlgoId> key_signer_mapping;
    static std::map<KeyType, AlgoId> key_pkey_cipher_mapping;
    static std::map<KeyType, AlgoId> key_envelope_mapping;
};
}  // namespace mycrypto
}  // namespace cubenet

#endif  // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_ALGO_ID_H_
