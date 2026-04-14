// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include <iostream>
#include <memory>

#include "src/crypto/impl/local/init.h"
#include "src/crypto/impl/algo_registry.h"

#include "src/crypto/impl/local/ossl_ecck1_signer_v1.h"
#include "src/crypto/impl/local/ossl_eccr1_signer_v1.h"
#include "src/crypto/impl/local/ossl_rsa_signer_v1.h"

#include "src/crypto/impl/local/ossl_aes_gcm_cipher_v1.h"
#include "src/crypto/impl/local/ossl_sm4_cbc_cipher_v1.h"

#include "src/crypto/impl/local/ossl_ecck1_pkey_cipher_v1.h"
#include "src/crypto/impl/local/ossl_eccr1_pkey_cipher_v1.h"
#include "src/crypto/impl/local/ossl_sm2_pkey_cipher_v1.h"
#include "src/crypto/impl/local/ossl_rsa_pkey_cipher_v1.h"

#include "src/crypto/impl/local/ossl_ecc_envelope_v1.h"
#include "src/crypto/impl/local/ossl_eccr1_envelope_v1.h"
#include "src/crypto/impl/local/ossl_ecck1_envelope_sgx.h"
#include "src/crypto/impl/local/ossl_rsa_envelope_v1.h"
#include "src/crypto/impl/local/ossl_rsa_envelope_sgx.h"
#include "src/crypto/impl/local/ossl_sm2_envelope_sgx.h"
#include "src/crypto/impl/local/ossl_sm2_envelope_v1.h"

#ifdef  ENABLE_BABASSL
    #include "src/crypto/impl/local/grte_pkcs8_key_operator.h"
    #include "src/crypto/impl/local/grte_sm2_signer_v1.h"
#else
    #include "src/crypto/impl/local/pkcs8_key_operator.h"
    #include "src/crypto/impl/local/ossl_sm2_signer_v1.h"
#endif

namespace cubenet {
namespace mycrypto {

bool MyCryptoLocalInit() {
    REGISTER_ALGORITHM(SignerBase, OsslEccK1SignerV1, AlgoId::SIGNER_ECCK1_LOCAL_V0)
    REGISTER_ALGORITHM(SignerBase, OsslEccR1SignerV1, AlgoId::SIGNER_ECCR1_LOCAL_V1)
#ifndef TEE_T
    #ifdef ENABLE_BABASSL
        REGISTER_ALGORITHM(SignerBase, GrteSm2SignerV1, AlgoId::SIGNER_SM2_LOCAL_V1)
    #else
        REGISTER_ALGORITHM(SignerBase, OsslSm2SignerV1, AlgoId::SIGNER_SM2_LOCAL_V1)
    #endif
#endif
    REGISTER_ALGORITHM(SignerBase, OsslRsaKeypairV1, AlgoId::SIGNER_RSA_LOCAL_V1)

#ifndef TEE_T
    REGISTER_ALGORITHM(CipherBase, OsslAesGcmCipherV1, AlgoId::CIPHER_AES_GCM_LOCAL_V1)
    REGISTER_ALGORITHM(CipherBase, OsslSm4CbcCipherV1, AlgoId::CIPHER_SM4_CBC_LOCAL_V1)

    REGISTER_ALGORITHM(PkeyCipherBase, OsslEccK1PkeyCipherV1, AlgoId::PKEY_CIPHER_ECCK1_LOCAL_V1)
    REGISTER_ALGORITHM(PkeyCipherBase, OsslEccR1PkeyCipherV1, AlgoId::PKEY_CIPHER_ECCR1_LOCAL_V1)
    REGISTER_ALGORITHM(PkeyCipherBase, OsslSm2PkeyCipherV1, AlgoId::PKEY_CIPHER_SM2_LOCAL_V1)
    REGISTER_ALGORITHM(PkeyCipherBase, OsslRsaPkeyCipherV1, AlgoId::PKEY_CIPHER_RSA_OAEP_LOCAL_V1)

    REGISTER_ALGORITHM(EnvelopeBase, OsslEccEnvelopeV1, AlgoId::ENVELOPE_ECCK1_LOCAL_V1)
    REGISTER_ALGORITHM(EnvelopeBase, OsslEccR1EnvelopeV1, AlgoId::ENVELOPE_ECCR1_LOCAL_V1)
    REGISTER_ALGORITHM(EnvelopeBase, OsslSm2EnvelopeV1, AlgoId::ENVELOPE_SM2_LOCAL_V1)
    REGISTER_ALGORITHM(EnvelopeBase, OsslRsaEnvelopeSGX, AlgoId::ENVELOPE_RSA_LOCAL_SGX)
    REGISTER_ALGORITHM(EnvelopeBase, OsslRsaEnvelopeV1, AlgoId::ENVELOPE_RSA_LOCAL_V1)
    REGISTER_ALGORITHM(EnvelopeBase, OsslEccK1EnvelopeSGX, AlgoId::ENVELOPE_ECCK1_LOCAL_SGX)
    REGISTER_ALGORITHM(EnvelopeBase, OsslSm2EnvelopeSGX, AlgoId::ENVELOPE_SM2_LOCAL_SGX)
#endif

    // implement in next version
    // REGISTER_ALGORITHM(EnvelopeBase, OsslSm2EnvelopeV1, AlgoId::ENVELOPE_SM2_LOCAL_V1)
    // REGISTER_ALGORITHM(EnvelopeBase, OsslRsaEnvelopeV1, AlgoId::ENVELOPE_SM2_LOCAL_V1)
    // REGISTER_ALGORITHM(SignerBase, OsslEccR1KeypairV1, AlgoId::SIGNER_ECCR1_LOCAL_V1)

    return true;
}

void MyCryptoLocalCleanup() {

}

}  // namespace mycrypto
}  // namespace cubenet
