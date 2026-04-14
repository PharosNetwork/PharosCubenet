// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_CRYPTO_UTILS_H
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_CRYPTO_UTILS_H

#include <string>

#include "include/cubenet/common/type_define.h"

namespace cubenet {
namespace mycrypto {
enum class EcCurve : std::uint16_t {
    SECP256K1                      = 1,
    SECP256R1                      = 2,
    PRIME256V1                     = SECP256R1,
    SM2                            = 4,

};
// pubkey      : DER encoded public key (294 bytes?)
// sig         : PKCS#1 encoded signature (256 bytes?)
// msg         : original message (not hash) (32 bytes?)
bool Verify_RSA(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef hash, uint16_t digest_type);

// shortcut for SHA256
bool Verify_RSA_HL(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef msg);

// pubkey      : asn1 ECC pubkey;
// sig         : ASN.1 encoded (70 - 72 bytes);
// msg         : original message;
// digest_type : digest_type == 1:SHA256; digest_type == 4:SHA1;
bool Verify_Message_ECCK1(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef msg, uint16_t digest_type);
// pubkey      : adaptive : asn1 ECC pubkey/65 bytes compress format;
// sig         : ASN.1 encoded (70 - 72 bytes);
// hash        : a digest of the original message (32 bytes);
bool Verify_Hash_ECCK1(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef hash);

// pubkey      : adaptive : asn1 ECC pubkey/65 bytes compress format;
// sig         : ASN.1 encoded (70 - 72 bytes);
// msg         : original message;
// digest_type : digest_type == 1:SHA256; digest_type == 4:SHA1;
bool Verify_Message_ECCR1(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef msg, uint16_t digest_type);
// pubkey      : adaptive : asn1 ECC pubkey/65 bytes compress format;
// sig         : ASN.1 encoded (70 - 72 bytes);
// hash        : a digest of the original message (32 bytes);
bool Verify_Hash_ECCR1(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef hash);

// pubkey      : asn1 ECC pubkey;
// sig         : (r, s, v) (65 bytes) or ASN.1 encoded (70 - 72 bytes);
// msg         : original message;
// digest_type : digest_type == 1:SHA256; digest_type == 4:SHA1; digest_type == 2:SM3; digest_type == 0:no hash;
bool Verify_Message_SM2(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef msg, uint16_t digest_type);
// pubkey      : common public key(with prefix "0x04", a no-compressed point of SM2) (65 bytes);
// sig         : ASN.1 encoded(70 - 72 bytes);
// hash        : original message or digest of the original message; Note :  this is different due to the algorithm reasons ;
bool Verify_Hash_SM2(bytesConstRef pubkey, bytesConstRef sig, bytesConstRef hash);

bool DecodeEccPubKey(bytesConstRef in, bytes& pubkey, EcCurve curve);
// encode ecdsa raw signature((r, s) : 64 bytes) to asn1 ecdsa signature;
bytes EncodeEccSigature(bytesConstRef in);

// PEM -> DER
bool Base64Decode(bytesConstRef pem, bytes& der);

bool Base64Encode(bytesConstRef input, bytes& pem);

bool GetX509CertificateSN(const std::string& cert_file, bytes& serial_number);

// keytype == 1:secp256k1; keytype == 2:secp256r1; keytype == 3:sm2;
bool GetPubkeyFromPrivkey(const bytes& privkey, bytes& pubkey, uint16_t keytype);

} // namespace mycrypto
} // namespace cubenet

#endif // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_CRYPTO_UTILS_H
