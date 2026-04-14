// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/crypto_utils.h"

#include "./openssl_helpers.h"

#include <string>
#include <utility>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/utils/utils.h"

#include <openssl/ec.h>  // for ec scalar mul
#include <openssl/pem.h>  // for i2d_PUBKEY
#include <openssl/rsa.h>  // for RSA_public_decrypt
#include <openssl/x509.h>

namespace cubenet {
namespace mycrypto {

// const int EccSigDerMinLen = 70; // asn.1 encode
const int EccSigDerMaxLen = 72; // asn.1 encode
const int Secp256K1DerPuklicKeyLen = 88; // 24 + 64
const int Secp256R1DerPuklicKeyLen = 91; // 27 + 64
const int SM2DerPuklicKeyLen = 91; // 27 + 64

// const int Secp256K1PublicKeyPrefixLen = 24;
const bytes Secp256K1PublicKeyPrefix = {0x30, 0x56, 0x30, 0x10, 0x06, 0x07, 0x2a, 0x86,
                                        0x48, 0xce, 0x3d, 0x02, 0x01, 0x06, 0x05, 0x2b,
                                        0x81, 0x04, 0x00, 0x0a, 0x03, 0x42, 0x00, 0x04};

// const int Secp256R1PublicKeyPrefixLen = 27;
const bytes Secp256R1PublicKeyPrefix = {0x30, 0x59, 0x30, 0x13, 0x06, 0x07, 0x2a, 0x86, 0x48,
                                        0xce, 0x3d, 0x02, 0x01, 0x06, 0x08, 0x2a, 0x86, 0x48,
                                        0xce, 0x3d, 0x03, 0x01, 0x07, 0x03, 0x42, 0x00, 0x04};

const int SM2PublicKeyPrefixLen = 27;
const bytes SM2PublicKeyPrefix = {0x30, 0x59, 0x30, 0x13, 0x06, 0x07, 0x2a, 0x86, 0x48,
                                  0xce, 0x3d, 0x02, 0x01, 0x06, 0x08, 0x2a, 0x81, 0x1c,
                                  0xcf, 0x55, 0x01, 0x82, 0x2d, 0x03, 0x42, 0x00, 0x04};

const int SM2DefaultIdLen = 16;
const bytes SM2DefaultId = {0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38,
                            0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38};


static size_t calcDecodeLength(bytesConstRef data) {
    size_t len = data.size();
    size_t padding = 0;

    if (data[len - 1] == '=' && data[len - 2] == '=')
        padding = 2;
    else if (data[len - 1] == '=')
        padding = 1;

    return (len * 3) / 4 - padding;
}

bool Base64Decode(bytesConstRef pem, bytes &der) {
    if (pem.size() < 4)
        return false;
    size_t decode_len = calcDecodeLength(pem);
    der.resize(decode_len);
    BIO *bio = BIO_new_mem_buf(pem.data(), static_cast<int>(pem.size()));
    if (bio == nullptr)
        return false;
    BIO *b64 = BIO_new(BIO_f_base64());
    if (b64 == nullptr) {
        BIO_free(bio);
        return false;
    }
    bio = BIO_push(b64, bio);
    BIO_set_flags(bio, BIO_FLAGS_BASE64_NO_NL);
    int len = BIO_read(bio, der.data(), static_cast<int>(der.size()));
    if (static_cast<int>(decode_len) != len) {
        BIO_free_all(bio);
        return false;
    }

    BIO_free_all(bio);
    return true;
}

bool Base64Encode(bytesConstRef input, bytes &pem) {
    BIO *bio, *b64;
    BUF_MEM *bufferPtr;
    int ret;

    if (input.size() == 0)
        return false;
    b64 = BIO_new(BIO_f_base64());
    if (b64 == nullptr)
        return false;
    bio = BIO_new(BIO_s_mem());
    if (bio == nullptr) {
        BIO_free(b64);
        return false;
    }
    bio = BIO_push(b64, bio);

    // Ignore newlines - write everything in one line
    BIO_set_flags(bio, BIO_FLAGS_BASE64_NO_NL);
    ret = BIO_write(bio, input.data(), input.size());
    if (ret < 0) {
        BIO_free_all(bio);
        return false;
    }
    ret = BIO_flush(bio);
    if (ret != 1) {
        BIO_free_all(bio);
        return false;
    }
    BIO_get_mem_ptr(bio, &bufferPtr);

    // no need to set BIO_NOCLOSE
    pem.resize(bufferPtr->length);
    std::copy_n(bufferPtr->data, bufferPtr->length, pem.data());
    BIO_free_all(bio);

    return true;
}

bool Verify_RSA(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef msg, uint16_t digest_type) {
    const EVP_MD* ossl_md = nullptr;
    const byte *pubkey_ptr = pubkey.data();

    if (digest_type == 1) // SHA256
        ossl_md = EVP_sha256();
    else if (digest_type == 4)
        ossl_md = EVP_sha1();
    else
        return false;

    // DER decode
    EVP_PKEY_Ptr evp_pkey_ptr(d2i_PUBKEY(nullptr, &pubkey_ptr, static_cast<int64_t>(pubkey.size())));
    if (evp_pkey_ptr == nullptr) {
        return false;
    }


    int ret;

    EVP_MD_CTX_Ptr evp_md_ctx_ptr(EVP_MD_CTX_new());
    if (evp_md_ctx_ptr == nullptr) {
        return false;
    }

    ret = EVP_VerifyInit_ex(evp_md_ctx_ptr.get(), ossl_md, nullptr);
    if (1 != ret) {
        return false;
    }

    ret = EVP_VerifyUpdate(evp_md_ctx_ptr.get(), msg.data(), msg.size());
    if (1 != ret) {
        return false;
    }

    ret = EVP_VerifyFinal(evp_md_ctx_ptr.get(), sig.data(), static_cast<unsigned int>(sig.size()), evp_pkey_ptr.get());
    if (1 != ret) {
        return false;
    }

    return true;
}

// shortcut for RSAwithSHA256
bool Verify_RSA_HL(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef msg) {
    return Verify_RSA(pubkey, sig, msg, 1);
}

bool Verify_Hash_ECCK1(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef hash) {
    // Note : if use sha3-512 sha512 and so on,should adapt to the new size
    // Now it's just for 160/256
    if (32 != hash.size() && 20 != hash.size()) {
        return false;
    }
    // ASN.1 encode
    if (EccSigDerMaxLen < sig.size()) {
        return false;
    }

    bytes pubkey_raw(65);
    if (!DecodeEccPubKey(pubkey, pubkey_raw, EcCurve::SECP256K1)) {
        return false;
    }

    int ret;
    EC_GROUP_Ptr ec_group_ptr(EC_GROUP_new_by_curve_name(NID_secp256k1));
    if (!ec_group_ptr)
        return false;
    EC_KEY_Ptr ec_key_ptr(EC_KEY_new());
    if (!ec_key_ptr)
        return false;
    ret = EC_KEY_set_group(ec_key_ptr.get(), ec_group_ptr.get());
    if (ret != 1)
        return false;
    ret = EC_KEY_oct2key(ec_key_ptr.get(), pubkey_raw.data(), pubkey_raw.size(), nullptr);
    if (ret != 1)
        return false;

//    EVP_PKEY_Ptr evp_pkey_ptr(EVP_PKEY_new());
//    if (!ec_key_ptr)
//        return false;
//
//    ret = EVP_PKEY_set1_EC_KEY(evp_pkey_ptr.get(), ec_key_ptr.get());
//    if (ret != 1)
//        return false;

    ret = ECDSA_verify(0, hash.data(), 32, sig.data(), sig.size(), ec_key_ptr.get());
    if (1 != ret) {
        return false;
    }

    return true;
}

bool Verify_Message_ECCK1(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef msg, uint16_t digest_type) {
    bytes hash;
    if (digest_type == 1) {
        hash.resize(32);
        SHA256(msg.data(), msg.size(), hash.data());
    } else if (digest_type == 4) {
        hash.resize(20);
        SHA1(msg.data(), msg.size(), hash.data());
    } else {
        return false;
    }


    return Verify_Hash_ECCK1(pubkey, sig, bytesConstRef(hash));
}


bool Verify_Hash_ECCR1(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef hash) {
    // Note : if use sha3-512 sha512 and so on,should adapt to the new size
    // Now it's just for 160/256
    if (32 != hash.size() && 20 != hash.size()) {
        return false;
    }
    // ASN.1 encode
    if (EccSigDerMaxLen < sig.size()) {
        return false;
    }
    bytes pubkey_raw(65);
    if (!DecodeEccPubKey(pubkey, pubkey_raw, EcCurve::SECP256R1)) {
        return false;
    }

    int ret;
    EC_GROUP_Ptr ec_group_ptr(EC_GROUP_new_by_curve_name(NID_X9_62_prime256v1));
    if (!ec_group_ptr)
        return false;
    EC_KEY_Ptr ec_key_ptr(EC_KEY_new());
    if (!ec_key_ptr)
        return false;
    ret = EC_KEY_set_group(ec_key_ptr.get(), ec_group_ptr.get());
    if (ret != 1)
        return false;
    ret = EC_KEY_oct2key(ec_key_ptr.get(), pubkey_raw.data(), pubkey_raw.size(), nullptr);
    if (ret != 1)
        return false;

    ret = ECDSA_verify(0, hash.data(), 32, sig.data(), sig.size(), ec_key_ptr.get());
    if (1 != ret) {
        return false;
    }

    return true;
}

bool Verify_Message_ECCR1(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef msg, uint16_t digest_type) {
    bytes hash;
    if (digest_type == 1) {
        hash.resize(32);
        SHA256(msg.data(), msg.size(), hash.data());
    } else if (digest_type == 4) {
        hash.resize(20);
        SHA1(msg.data(), msg.size(), hash.data());
    } else {
        return false;
    }


    return Verify_Hash_ECCR1(pubkey, sig, bytesConstRef(hash));
}

bool Verify_Hash_SM2(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef hash) {
    // for sm2, the hash here may also be the message
    // ASN.1 encode
    if (EccSigDerMaxLen < sig.size()) {
        return false;
    }


    int ret;
    EC_GROUP_Ptr ec_group_ptr(EC_GROUP_new_by_curve_name(NID_sm2));
    if (!ec_group_ptr)
        return false;
    EC_KEY_Ptr ec_key_ptr(EC_KEY_new());
    if (!ec_key_ptr)
        return false;
    ret = EC_KEY_set_group(ec_key_ptr.get(), ec_group_ptr.get());
    if (ret != 1)
        return false;

    if (65 == pubkey.size()) {
        ret = EC_KEY_oct2key(ec_key_ptr.get(), pubkey.data(), pubkey.size(), nullptr);
        if (ret != 1)
            return false;
    } else if (SM2DerPuklicKeyLen == pubkey.size()) {
        if (!std::equal(pubkey.begin(), pubkey.begin() + SM2PublicKeyPrefixLen, SM2PublicKeyPrefix.begin())) {
            return false;
        }

        ret = EC_KEY_oct2key(ec_key_ptr.get(), pubkey.end() - 65, 65, nullptr);
        if (ret != 1) {
            return false;
        }

    } else {
        return false;
    }

    EVP_PKEY_Ptr evp_pkey_ptr(EVP_PKEY_new());
    if (!evp_pkey_ptr)
        return false;

    ret = EVP_PKEY_set1_EC_KEY(evp_pkey_ptr.get(), ec_key_ptr.get());
    if (ret != 1)
        return false;

    ret = EVP_PKEY_set_alias_type(evp_pkey_ptr.get(), EVP_PKEY_SM2);
    if (ret != 1)
        return false;

     EVP_MD_CTX_Ptr md_ctx(EVP_MD_CTX_new());
     if (nullptr == md_ctx) {
         return false;
     }

     EVP_PKEY_CTX_Ptr sctx(EVP_PKEY_CTX_new(evp_pkey_ptr.get(), nullptr));
     if (nullptr == sctx) {
         return false;
     }

     ret = EVP_PKEY_CTX_set1_id(sctx.get(), SM2DefaultId.data(), SM2DefaultIdLen);
     if (1 != ret) {
         return false;
     }
     EVP_MD_CTX_set_pkey_ctx(md_ctx.get(), sctx.get());

     ret = EVP_DigestVerifyInit(md_ctx.get(), nullptr, EVP_sm3(), nullptr, evp_pkey_ptr.get());
     if (1 != ret) {
         return false;
     }
    // adapt for raw sig
    if (64 == sig.size()) {
        bytes sig_encoded;
        sig_encoded = EncodeEccSigature(sig);
        ret = EVP_DigestVerify(md_ctx.get(), sig_encoded.data(), sig_encoded.size(), hash.data(), hash.size());
        return (1 == ret);
    }

    ret = EVP_DigestVerify(md_ctx.get(), sig.data(), sig.size(), hash.data(), hash.size());
    return (1 == ret);
}

bool Verify_Message_SM2(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef msg, uint16_t digest_type) {
    bytes hash;
    if (digest_type == 1) {
        hash.resize(32);
        SHA256(msg.data(), msg.size(), hash.data());
    } else if (digest_type == 4) {
        hash.resize(20);
        SHA1(msg.data(), msg.size(), hash.data());
    } else if (digest_type == 2) {
        hash.resize(32);
        EVP_Digest(msg.data(), msg.size(), hash.data(), nullptr, EVP_sm3(), nullptr);
    } else if (digest_type == 0) {
        return Verify_Hash_SM2(pubkey, sig, msg);
    } else {
        return false;
    }

    return Verify_Hash_SM2(pubkey, sig, bytesConstRef(hash));
}

bool DecodeEccPubKey(bytesConstRef in, bytes& pubkey, EcCurve curve) {
    if (65 == in.size()) {
        in.copyTo(pubkey);
        return true;
    }
    bytes asn1_prefix;
    // include "0x04"
    if (curve == EcCurve::SECP256K1) {
        // k1
        if (Secp256K1DerPuklicKeyLen != in.size()) {
            return false;
        }
        asn1_prefix = Secp256K1PublicKeyPrefix;
    } else if (curve == EcCurve::SECP256R1) {
        // r1
        if (Secp256R1DerPuklicKeyLen != in.size()) {
            return false;
        }
        asn1_prefix = Secp256R1PublicKeyPrefix;
    } else if (curve == EcCurve::SM2) {
        if (SM2DerPuklicKeyLen != in.size()) {
            return false;
        }
        asn1_prefix = SM2PublicKeyPrefix;
    } else {
        return false;
    }

    if (!std::equal(in.begin(), in.begin() + asn1_prefix.size(), asn1_prefix.begin())) {
        return false;
    }
    pubkey.resize(65);
    std::copy_n(in.end() - 65, 65, pubkey.begin());
    return true;
}

bytes EncodeEccSigature(bytesConstRef in) {
    if (64 != in.size()) {
        return bytes();
    }

    bytes sig(EccSigDerMaxLen);
    int offset = 0;
    sig[0] = 0x30;
    sig[2] = 0x02;
    offset = 3;
    int i;
    for (i = 0; i < 32; i ++) {
        if (in[i]) {
            break;
        }
    }
    sig[offset ++] =  32 - i;
    if (in[i] & 0x80) {
        sig[offset - 1]++;
        sig[offset++] = 0x00;
    }
    std::copy_n(in.begin() + i, 32 - i, sig.begin() + offset);

    offset += (32 - i);
    sig[offset ++] = 0x02;
    for (i = 0; i < 32; i ++) {
        if (in[i + 32]) {
            break;
        }
    }

    sig[offset ++] = 32 - i;
    if (in[32 + i] & 0x80) {
        sig[offset - 1]++;
        sig[offset++] = 0x00;
    }
    sig.resize(offset + 32 - i);
    sig[1] = offset + 32 - i - 2;
    std::copy_n(in.begin() + 32 + i, 32 - i, sig.begin() + offset);
    return sig;

}


bool GetX509CertificateSN(const std::string& cert_file, bytes& sn_bytes) {
    BIO_Ptr bio_ptr(::BIO_new_file(cert_file.c_str(), "r"));
    if (bio_ptr == nullptr) {
        return false;
    }
    X509_Ptr cert_ptr(::PEM_read_bio_X509_AUX(bio_ptr.get(), nullptr, nullptr, nullptr));
    if (cert_ptr == nullptr) {
        return false;
    }
    // by tom.sh
    ASN1_INTEGER* sn_number = ::X509_get_serialNumber(cert_ptr.get());
    sn_bytes.resize(sn_number->length);
    memcpy(sn_bytes.data(), sn_number->data, sn_number->length);
    return true;
}

bool GetPubkeyFromPrivkey(const bytes& privkey, bytes& pubkey, uint16_t keytype) {
    int nid = 0;

    // unknown type
    if (keytype == 0 || keytype > 3) {
        return false;
    }

    // map ecc keytype --> nid
    if (keytype == 1) {
        nid = NID_secp256k1;
    }

    if (keytype == 2) {
        nid = NID_X9_62_prime256v1;
    }

    if (keytype == 3) {
        nid = NID_sm2;
    }

    if (privkey.size() != 32) {
        return false;
    }

    BIGNUM_Ptr privkey_bn(BN_new());
    if (!privkey_bn)
        return false;
    if (nullptr == BN_bin2bn(privkey.data(), 32, privkey_bn.get())) {
        return false;
    }

    EC_GROUP *curve_ptr = EC_GROUP_new_by_curve_name(nid);
    if (curve_ptr == nullptr) {
        return false;
    }

    EC_POINT_Ptr pubkey_pt(EC_POINT_new(curve_ptr));
    if (pubkey_pt == nullptr) {
        return false;
    }

    if (!EC_POINT_mul(curve_ptr, pubkey_pt.get(), privkey_bn.get(), nullptr, nullptr, nullptr)) {
        // CUBE_LOG_ERROR("failed to do ec point multiply");
        return false;
    }

    if (!pubkey_pt) {
        return false;
    }

    bytes pubkey_recovered(65);

    size_t len = EC_POINT_point2oct(curve_ptr, pubkey_pt.get(), POINT_CONVERSION_UNCOMPRESSED, pubkey_recovered.data(), 65, nullptr);
    if (65 != len) {
        return false;
    }

    if (keytype == 1) {
        pubkey.resize(64);
        pubkey.assign(pubkey_recovered.begin()+1, pubkey_recovered.end());
    } else {
        pubkey = std::move(pubkey_recovered);
    }

    return true;
}

}  // namespace mycrypto
}  // namespace cubenet
