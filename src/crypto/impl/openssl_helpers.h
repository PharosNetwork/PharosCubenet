// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OPENSSL_HELPERS_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OPENSSL_HELPERS_H_

#include <memory>
#include <string>

#include <openssl/bio.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/x509.h>

#include <boost/core/ignore_unused.hpp>

#include "include/cubenet/common/type_define.h"
#include "src/crypto/crypto_status.h"

namespace cubenet {
namespace mycrypto {

template <typename T, void (*FreeFunc)(T*)> struct OsslObjectDeleter {
    void operator()(T* p) { FreeFunc(p); }
};

#define DEFINE_OPENSSL_OBJECT_POINTER(name)                                                     \
    typedef OsslObjectDeleter<name, name##_free> name##_Delete;                                 \
    typedef std::unique_ptr<name, name##_Delete> name##_Ptr;

// DEFINE_OPENSSL_OBJECT_POINTER(BIGNUM)  // sometimes we use BN_CTX
// DEFINE_OPENSSL_OBJECT_POINTER(BIO)  // BIO_free returns int
DEFINE_OPENSSL_OBJECT_POINTER(BN_CTX)
DEFINE_OPENSSL_OBJECT_POINTER(EC_GROUP)
DEFINE_OPENSSL_OBJECT_POINTER(EC_KEY)
DEFINE_OPENSSL_OBJECT_POINTER(EC_POINT)
DEFINE_OPENSSL_OBJECT_POINTER(EVP_PKEY)
DEFINE_OPENSSL_OBJECT_POINTER(EVP_MD_CTX)
DEFINE_OPENSSL_OBJECT_POINTER(EVP_CIPHER_CTX)
DEFINE_OPENSSL_OBJECT_POINTER(EVP_PKEY_CTX)
DEFINE_OPENSSL_OBJECT_POINTER(PKCS8_PRIV_KEY_INFO)
DEFINE_OPENSSL_OBJECT_POINTER(X509)
DEFINE_OPENSSL_OBJECT_POINTER(X509_SIG)
DEFINE_OPENSSL_OBJECT_POINTER(RSA)

struct OsslBignumDeleter {
    void operator()(BIGNUM *bn) { BN_free(bn); }
};
typedef std::unique_ptr<BIGNUM, OsslBignumDeleter> BIGNUM_Ptr;

struct OsslBioDeleter {
    void operator()(BIO *bn) { int ret = BIO_free(bn); boost::ignore_unused(ret); }
};
typedef std::unique_ptr<BIO, OsslBioDeleter> BIO_Ptr;

enum class OpensslKeyType {
    UNKNOWN = 0,
    RSA,
    SECP256K1,
    PRIME256V1,  // aka secp256r1
    SM2,
    ED25519,
};

OpensslKeyType GetOpensslKeyType(std::string const& path, std::string const& passwd);

#define DEFAULT_AES_IV_LEN 12
#define DEFAULT_SM4_IV_LEN 16
#define DEFAULT_AES_GCM_TAG_LEN 16

EC_GROUP* GetCurveByName(int nid);
EC_POINT* EcMultiply(const BIGNUM *bn, int nid);
EC_POINT* Bytes2EcPoint(bytes const &pubkey, int nid);
Status EcPoint2Bytes(EC_POINT const* ec_point, int nid, bytes& out);
Status Bignum2Bytes(const BIGNUM *bn, bytes& out, size_t len);
Status RsaEvpPkey2Bytes(EVP_PKEY* evp_pkey, bytes& key_bytes, bool is_public);
EVP_PKEY* EccKeyBytes2EvpPkey(bytes const& key, int nid, bool is_public);
EVP_PKEY* RsaKeyBytes2EvpPkey(bytes const& key, bool is_public);
EC_KEY *GenerateEcKey(int nid);
BIGNUM* GetEcInverseModOrder(int nid, BIGNUM *bn);

Status OsslAesGcmEncrypt(bytes const& plaintext,
                          bytes const& iv,
                          bytes const& key,
                          bytes& ciphertext,
                          bytes& authtag,
                          int authtag_len);

Status OsslAesGcmDecrypt(bytes const& ciphertext,
                          bytes const& iv,
                          bytes const& authtag,
                          bytes const& key,
                          bytes& plaintext);

Status OsslSm4CbcEncrypt(bytes const& plaintext,
                         bytes const& iv,
                         bytes const& key,
                         bytes& ciphertext);

Status OsslSm4CbcDecrypt(bytes const& ciphertext,
                         bytes const& iv,
                         bytes const& key,
                         bytes& plaintext);

std::string GetOsslError();
}  // namespace mycrypto
}  // namespace cubenet

#endif // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OPENSSL_HELPERS_H_
