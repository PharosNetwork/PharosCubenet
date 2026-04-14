// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifdef ENABLE_BABASSL

#include "src/crypto/impl/local/grte_pkcs8_key_operator.h"

#include "include/cubenet/log/logging.h"

#include <utility>
#include <string>
#include <ifaddrs.h>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/utils/utils.h"
#include "src/crypto/mycrypto.h"
namespace cubenet {
namespace mycrypto {

GrtePkcs8KeyOperator::GrtePkcs8KeyOperator(void) {
}

GrtePkcs8KeyOperator::~GrtePkcs8KeyOperator(void) {
}

Status GrtePkcs8KeyOperator::Generate(KeyType type, Keypair& keypair) {
    auto ec_nid = 0;
    keypair.type_ = type;

	if (CryptoEngineInfo::Name::AntCard_V1 == CryptoEngineInfo::GetName()) {
		if (type == KeyType::KEY_ECCK1_PKCS8) {
	        ec_nid = NID_secp256k1;
        } else if (type == KeyType::KEY_ECCR1_PKCS8) {
	        ec_nid = NID_X9_62_prime256v1;
        } else {}

        if (ec_nid > 0) {
            EC_KEY_Ptr ec_key_ptr(GenerateEcKey(ec_nid));
            keypair.privkey_id_.resize(32);
            Status ms = Bignum2Bytes(EC_KEY_get0_private_key(ec_key_ptr.get()), keypair.privkey_id_, 32);
            if (!ms.ok()) {
                return STACKED_STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, ms);
            }
            keypair.pubkey_id_.resize(65);
            ms = EcPoint2Bytes(EC_KEY_get0_public_key(ec_key_ptr.get()), ec_nid, keypair.pubkey_id_);
            if (!ms.ok()) {
                return STACKED_STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, ms);
            }
            if (type == KeyType::KEY_ECCK1_PKCS8) {
                // remove prefix for k1 public key
                keypair.pubkey_id_.erase(keypair.pubkey_id_.begin());
            }
        } else if (type == KeyType::KEY_RSA2048_PKCS8) {
            RSA_Ptr rsa_ptr(RSA_new());
            if (rsa_ptr == nullptr)
                return Status::UNKNOWN;

            BIGNUM_Ptr e_bn(BN_new());
            if (e_bn == nullptr) {
                return Status::UNKNOWN;
            }
            BN_set_word(e_bn.get(), 0x10001);

            auto ret = RSA_generate_key_ex(rsa_ptr.get(), 2048, e_bn.get(), nullptr);
            if (ret != 1) {
                return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed to generate RSA key");
            }

            EVP_PKEY_Ptr evp_pkey_ptr(EVP_PKEY_new());
            if (evp_pkey_ptr == nullptr) {
                return Status::UNKNOWN;
            }

            ret = EVP_PKEY_set1_RSA(evp_pkey_ptr.get(), rsa_ptr.get());
            if (ret != 1) {
                return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed to bind RSA key");
            }
            rsa_ptr.release();
            Status ms = RsaEvpPkey2Bytes(evp_pkey_ptr.get(), keypair.privkey_id_, false);
            if (!ms.ok()) {
                return ms;
            }
            ms = RsaEvpPkey2Bytes(evp_pkey_ptr.get(), keypair.pubkey_id_, true);
            if (!ms.ok()) {
                return ms;
            }
        } else if (type == KeyType::KEY_SM2_PKCS8) {
            std::unique_ptr<GrteInfLocal> grteInfLocal(new GrteInfLocal());

            GRTE_TC_SM2_KEYGEN_IN req;
            GRTE_TC_SM2_KEYGEN_OUT *res;
            int wlen, rlen;
            uint8_t Buffer[1024];
            memset(&req, 0, sizeof(GRTE_TC_SM2_KEYGEN_IN));
            req.tch.uReqHead = 0x22222222;
            req.tch.uCmdCode = 0x0001C10E;
            req.tch.uTaskId = 0;
            req.tch.uDGLen = 0;
            wlen = static_cast<int>(sizeof(GRTE_TC_CMD_HEAD));

            rlen = static_cast<int>(sizeof(Buffer));
            res = reinterpret_cast<GRTE_TC_SM2_KEYGEN_OUT*>(Buffer);
            grteInfLocal->_open_fd();
            if (!grteInfLocal->_cmd_run(CMD_SM2_GEN_KEY, 20, reinterpret_cast<uint8_t*>(&req), wlen, Buffer, &rlen, false)) {
                if (res->tch.uCmdCode != 0) {
                    CUBE_LOG_ERROR("tch.uCmdCode [%08x] != 0\n", res->tch.uCmdCode);
                }
                return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
            }

            keypair.privkey_id_.resize(32);
            keypair.pubkey_id_.resize(65);
            keypair.type_ = type;
            keypair.pubkey_id_[0] = 0x04;
            memcpy(keypair.privkey_id_.data(), res->d, sizeof(res->d));
            memcpy(keypair.pubkey_id_.data() + 1, res->pub, sizeof(res->pub));
        } else {
            return STATUS(ErrorCode::CRYPTO_INVALID_KEYTYPE, "key type not supported by PKCS8 key operator");
        }
	} else if (CryptoEngineInfo::Name::Soft == CryptoEngineInfo::GetName()) {
	    if (type == KeyType::KEY_SM2_PKCS8) {
	        ec_nid = NID_sm2;
        } else if (type == KeyType::KEY_ECCK1_PKCS8) {
	        ec_nid = NID_secp256k1;
        } else if (type == KeyType::KEY_ECCR1_PKCS8) {
	        ec_nid = NID_X9_62_prime256v1;
        } else {
		    CUBE_LOG_ERROR("unexpected type");
        }

        if (ec_nid > 0) {
            EC_KEY_Ptr ec_key_ptr(GenerateEcKey(ec_nid));
            keypair.privkey_id_.resize(32);
            Status ms = Bignum2Bytes(EC_KEY_get0_private_key(ec_key_ptr.get()), keypair.privkey_id_, 32);
            if (!ms.ok()) {
                return STACKED_STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, ms);
            }
            keypair.pubkey_id_.resize(65);
            ms = EcPoint2Bytes(EC_KEY_get0_public_key(ec_key_ptr.get()), ec_nid, keypair.pubkey_id_);
            if (!ms.ok()) {
                return STACKED_STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, ms);
            }
            if (type == KeyType::KEY_ECCK1_PKCS8) {
                // remove prefix for k1 public key
                keypair.pubkey_id_.erase(keypair.pubkey_id_.begin());
            }
        } else if (type == KeyType::KEY_RSA2048_PKCS8) {
            RSA_Ptr rsa_ptr(RSA_new());
            if (rsa_ptr == nullptr)
                return Status::UNKNOWN;

            BIGNUM_Ptr e_bn(BN_new());
            if (e_bn == nullptr) {
                return Status::UNKNOWN;
            }
            BN_set_word(e_bn.get(), 0x10001);

            auto ret = RSA_generate_key_ex(rsa_ptr.get(), 2048, e_bn.get(), nullptr);
            if (ret != 1) {
                return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed to generate RSA key");
            }

            EVP_PKEY_Ptr evp_pkey_ptr(EVP_PKEY_new());
            if (evp_pkey_ptr == nullptr) {
                return Status::UNKNOWN;
            }

            // EVP_PKEY will own this RSA
            ret = EVP_PKEY_set1_RSA(evp_pkey_ptr.get(), rsa_ptr.get());
            if (ret != 1) {
                return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed to bind RSA key");
            }
            rsa_ptr.release();
            Status ms = RsaEvpPkey2Bytes(evp_pkey_ptr.get(), keypair.privkey_id_, false);
            if (!ms.ok()) {
                return ms;
            }
            ms = RsaEvpPkey2Bytes(evp_pkey_ptr.get(), keypair.pubkey_id_, true);
            if (!ms.ok()) {
                return ms;
            }
        } else {
            return STATUS(ErrorCode::CRYPTO_INVALID_KEYTYPE, "key type not supported by PKCS8 key operator");
        }
	} else {
		CUBE_LOG_ERROR("unexpected crypto engine name\n");
	}

    return Status::OK;
}

Status GrtePkcs8KeyOperator::Load(std::string const& path, std::string const& passwd, Keypair& keypair) {
    if (!FileExists(path)) {
        return STATUS(ErrorCode::CRYPTO_INVALID_KEYFILE, "file not exist;");
    }

    BIO_Ptr bio_ptr(BIO_new_file(path.c_str(), "r"));
    if (bio_ptr == nullptr) {
        return STATUS(ErrorCode::CRYPTO_INVALID_KEYFILE, "failed to read key file");
    }

    EVP_PKEY_Ptr pkey_ptr(
            PEM_read_bio_PrivateKey(bio_ptr.get(), nullptr, nullptr, const_cast<char *>(passwd.data())));
    if (pkey_ptr == nullptr) {
        return STATUS(ErrorCode::CRYPTO_INVALID_KEYFILE, "failed to covert key file");
    }

    auto ossl_key_type = EVP_PKEY_id((pkey_ptr.get()));
    auto type = KeyType::UNKNOWN;

    if (ossl_key_type == EVP_PKEY_RSA) {
        type = KeyType::KEY_RSA2048_PKCS8;
        keypair.type_ = type;
        Status ms = RsaEvpPkey2Bytes(pkey_ptr.get(), keypair.privkey_id_, false);
        if (!ms.ok()) {
            return ms;
        }
        ms = RsaEvpPkey2Bytes(pkey_ptr.get(), keypair.pubkey_id_, true);
        if (!ms.ok()) {
            return ms;
        }
    } else if (ossl_key_type == EVP_PKEY_EC) {
        auto ec_key_ptr = EVP_PKEY_get0_EC_KEY(pkey_ptr.get());
        auto ec_nid = EC_GROUP_get_curve_name(EC_KEY_get0_group(ec_key_ptr));

        if (ec_nid == NID_secp256k1) {
            type = KeyType::KEY_ECCK1_PKCS8;
        } else if (ec_nid == NID_X9_62_prime256v1) {
            type = KeyType::KEY_ECCR1_PKCS8;
        } else if (ec_nid == NID_sm2) {
            type = KeyType::KEY_SM2_PKCS8;
        } else {
            return STATUS(ErrorCode::CRYPTO_INVALID_KEYFILE, "ec key type not supported");
        }

        keypair.type_ = type;
        keypair.privkey_id_.resize(32);
        if (BN_bn2binpad(EC_KEY_get0_private_key(ec_key_ptr), keypair.privkey_id_.data(), keypair.privkey_id_.size()) != 32) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed to convert bignumber to binary");
        }
        keypair.pubkey_id_.resize(65);
        Status ms = EcPoint2Bytes(EC_KEY_get0_public_key(ec_key_ptr), ec_nid, keypair.pubkey_id_);
        if (!ms.ok()) {
            // failed to convert BN to bytes
            return ms;
        }
        if (type == KeyType::KEY_ECCK1_PKCS8) {
            // remove prefix for k1 public key
            keypair.pubkey_id_.erase(keypair.pubkey_id_.begin());
        }
    } else {
        return STATUS(ErrorCode::CRYPTO_INVALID_KEYFILE, "key type not supported");
    }
    return Status::OK;
}

EVP_PKEY* GrtePkcs8KeyOperator::Sm2KeyBytes2EvpPkey(bytes const& privkey, int nid, bytes const& pubkey) {
    auto group = GetCurveByName(nid);
    if (nullptr == group) {
		// GetCurveByName failed
        return nullptr;
    }

	EC_POINT_Ptr point(EC_POINT_new(group));
    if (!point) {
		// EC_POINT_new failed
		return nullptr;
    }

    EC_KEY_Ptr ec_key_ptr(EC_KEY_new());
    if (nullptr == ec_key_ptr) {
		// EC_KEY_new failed
        return nullptr;
    }

    auto ret = EC_KEY_set_group(ec_key_ptr.get(), group);
    if (1 != ret) {
		// EC_KEY_set_group failed
        return nullptr;
    }

    if (!EC_POINT_oct2point(group, point.get(), pubkey.data(), pubkey.size(), NULL)) {
		// EC_POINT_oct2point failed
		return nullptr;
    }
    if (!EC_KEY_set_public_key(ec_key_ptr.get(), (const EC_POINT *)point.get())) {
		// EC_KEY_set_public_key failed
		return nullptr;
    }

	BIGNUM_Ptr priv(BN_bin2bn(privkey.data(), privkey.size(), NULL));
    if (!priv) {
		return nullptr;
    }
    if (!EC_KEY_set_private_key(ec_key_ptr.get(), (const BIGNUM *)priv.get())) {
		// EC_KEY_set_private_key failed
		return nullptr;
    }

	EVP_PKEY_Ptr evp_pkey_ptr(EVP_PKEY_new());
    if (nullptr == evp_pkey_ptr) {
		// EVP_PKEY_new failed
        return nullptr;
    }
    ret = EVP_PKEY_set1_EC_KEY(evp_pkey_ptr.get(), ec_key_ptr.get());
    if (1 != ret) {
		// EVP_PKEY_set1_EC_KEY failed
        return nullptr;
    }

    return evp_pkey_ptr.release();
}

Status GrtePkcs8KeyOperator::Save(Keypair const& keypair, std::string const& path, std::string const& passwd) {
	BIO_Ptr bio_ptr(BIO_new_file(path.c_str(), "w"));
    if (bio_ptr == nullptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed to create new key file");
    }

    int nid = -1;
    KeyType type = keypair.type_;
    if (keypair.privkey_id_.empty()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "privkey is empty");
    }

    if (type == KeyType::KEY_SM2_PKCS8)
        nid = NID_sm2;
    else if (type == KeyType::KEY_ECCK1_PKCS8)
        nid = NID_secp256k1;
    else if (type == KeyType::KEY_ECCR1_PKCS8)
        nid = NID_X9_62_prime256v1;
    else if (type == KeyType::KEY_RSA2048_PKCS8)
        nid = NID_rsa;
    else
        return STATUS(ErrorCode::CRYPTO_INVALID_KEYTYPE, "Key Type not supported");

    EVP_PKEY_Ptr evp_pkey_ptr;

	if (CryptoEngineInfo::Name::AntCard_V1 == CryptoEngineInfo::GetName()) {
        if (nid == NID_rsa) {
            evp_pkey_ptr.reset(RsaKeyBytes2EvpPkey(keypair.privkey_id_, false));
        } else if (nid == NID_sm2) {
            evp_pkey_ptr.reset(Sm2KeyBytes2EvpPkey(keypair.privkey_id_, nid, keypair.pubkey_id_));
        } else {
            evp_pkey_ptr.reset(EccKeyBytes2EvpPkey(keypair.privkey_id_, nid, false));
        }
	} else if (CryptoEngineInfo::Name::Soft == CryptoEngineInfo::GetName()) {
        if (nid == NID_rsa) {
            evp_pkey_ptr.reset(RsaKeyBytes2EvpPkey(keypair.privkey_id_, false));
        } else {
            evp_pkey_ptr.reset(EccKeyBytes2EvpPkey(keypair.privkey_id_, nid, false));
        }
	} else {
		CUBE_LOG_ERROR("unexpected crypto engine name\n");
	}

    if (!evp_pkey_ptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed to covert key");
    }

	// NID_pbe_WithSHA1And3_Key_TripleDES_CBC = 146
	if (!PEM_write_bio_PKCS8PrivateKey_nid(bio_ptr.get(),
			evp_pkey_ptr.get(), NID_pbe_WithSHA1And3_Key_TripleDES_CBC,
			nullptr, 0, nullptr, const_cast<char*>(passwd.data()))) {
		return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed to write key file");
	}
    return Status::OK;
}

Status GrtePkcs8KeyOperator::LoadFromPubkey(bytes const& pubkey_bytes, Keypair& keypair) {
	return GrtePkcs8KeyOperator::FromBytes(pubkey_bytes, true, keypair);;
}

Status GrtePkcs8KeyOperator::LoadFromPrivkey(bytes const &privkey_bytes, Keypair &keypair) {
	return GrtePkcs8KeyOperator::FromBytes(privkey_bytes, false, keypair);
}

Status GrtePkcs8KeyOperator::FromBytes(bytes const &in, bool is_public, cubenet::mycrypto::Keypair &keypair) {
    if (CryptoEngineInfo::Name::AntCard_V1 == CryptoEngineInfo::GetName()) {
        if (in.size() < 3) {
            return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "invalid input key size for keypair");
        }

        if (keypair.type_ != KeyType::UNKNOWN) {
            return STATUS(ErrorCode::CRYPTO_INVALID_KEYTYPE, "Already has key set, can't reset the keypair");
        }
        // compatibility for secp256k1
        if (is_public && in.size() == 64) {
            keypair.type_ = KeyType::KEY_ECCK1_PKCS8;
            bytes infinity_point(64);
            if (infinity_point == in) {
                return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
            }
            keypair.pubkey_id_.resize(64);
            keypair.pubkey_id_ = in;
            return Status::OK;
        }

        // decode key type and key data
        keypair.type_ = (KeyType)BytesToUInt16(in.data());
        if (keypair.type_ < KeyType::KEY_PKCS8_START || keypair.type_ > KeyType::KEY_PKCS8_END) {
            return STATUS(ErrorCode::CRYPTO_INVALID_KEYTYPE, "INVALID KEY");
        }
        if (is_public) {
            keypair.pubkey_id_.resize(in.size() - 2);
            std::copy_n(in.begin() + 2, keypair.pubkey_id_.size(), keypair.pubkey_id_.begin());
        } else {
            keypair.privkey_id_.resize(in.size() - 2);
            std::copy_n(in.begin() + 2, keypair.privkey_id_.size(), keypair.privkey_id_.begin());
            bytes pubkey_bytes;
            Status ms = GetPubkeyFromPrivkey_raw1(keypair.privkey_id_, keypair.type_, pubkey_bytes);
            if (!ms.ok()) {
                return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, ms);
            }
            keypair.pubkey_id_ = std::move(pubkey_bytes);
        }
	} else if (CryptoEngineInfo::Name::Soft == CryptoEngineInfo::GetName()) {
        // 18 = 2 + 16, 16 for 2^128 space
        if (in.size() < 18) {
            return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "invalid input key size for keypair");
        }

        if (keypair.type_ != KeyType::UNKNOWN) {
            return STATUS(ErrorCode::CRYPTO_INVALID_KEYTYPE, "Already has key set, can't reset the keypair");
        }
        // compatibility for secp256k1
        if (is_public && in.size() == 64) {
            keypair.type_ = KeyType::KEY_ECCK1_PKCS8;
            bytes infinity_point(64);
            if (infinity_point == in) {
                return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
            }
            keypair.pubkey_id_.resize(64);
            keypair.pubkey_id_ = in;
            return Status::OK;
        }

        // decode key type and key data
        keypair.type_ = (KeyType)BytesToUInt16(in.data());
        if (keypair.type_ < KeyType::KEY_PKCS8_START || keypair.type_ > KeyType::KEY_PKCS8_END) {
            return STATUS(ErrorCode::CRYPTO_INVALID_KEYTYPE, "INVALID KEY");
        }
        if (is_public) {
            keypair.pubkey_id_.resize(in.size() - 2);
            std::copy_n(in.begin() + 2, keypair.pubkey_id_.size(), keypair.pubkey_id_.begin());
        } else {
            keypair.privkey_id_.resize(in.size() - 2);
            std::copy_n(in.begin() + 2, keypair.privkey_id_.size(), keypair.privkey_id_.begin());
            bytes pubkey_bytes;
            Status ms = GetPubkeyFromPrivkey_raw1(keypair.privkey_id_, keypair.type_, pubkey_bytes);
            if (!ms.ok()) {
                return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, ms);
            }
            keypair.pubkey_id_ = std::move(pubkey_bytes);
        }
	} else {
		CUBE_LOG_ERROR("unexpected crypto engine name\n");
	}

    return Status::OK;
}

Status GrtePkcs8KeyOperator::GetPubkeyFromPrivkey_raw1(bytes const &in, KeyType type, bytes &out) {
	int nid;
    bool is_ecc256 = false;
    if (KeyType::UNKNOWN == type) {
        return STATUS(ErrorCode::CRYPTO_INVALID_KEYTYPE, "Unknown Key type");
    }

    if (KeyType::KEY_ECCK1_PKCS8 == type) {
        nid = NID_secp256k1;
        is_ecc256 = true;
    }

    if (KeyType::KEY_SM2_PKCS8 == type) {
        nid = NID_sm2;
        is_ecc256 = true;
    }

    if (KeyType::KEY_ECCR1_PKCS8 == type) {
        nid = NID_X9_62_prime256v1;
        is_ecc256 = true;
    }

    if (is_ecc256) {
        if (in.size() != 32) {
            return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "Invalid private key size");
        }

        BIGNUM_Ptr privkey_bn(BN_new());
        if (!privkey_bn)
            return Status::UNKNOWN;
        if (nullptr == BN_bin2bn(in.data(), 32, privkey_bn.get())) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ openssl BN_bin2bn(in.data(), 32, privkey_bn.get())) ");
        }
        EC_POINT_Ptr pubkey_pt(EcMultiply(privkey_bn.get(), nid));
        if (!pubkey_pt)
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed to do ec multiply");

        bytes pubkey_recovered(65);
        Status ms = EcPoint2Bytes(pubkey_pt.get(), nid, pubkey_recovered);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, ms);
        }
        if (KeyType::KEY_ECCK1_PKCS8 == type) {
            out.resize(64);
            out.assign(pubkey_recovered.begin()+1, pubkey_recovered.end());
        } else {
            out = std::move(pubkey_recovered);
        }
    } else {
        EVP_PKEY_Ptr evpPkeyPtr(RsaKeyBytes2EvpPkey(in, false));
        if (!evpPkeyPtr)
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed to covert RSA key");
        Status ms = RsaEvpPkey2Bytes(evpPkeyPtr.get(), out, true);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, ms);
        }
    }
    return Status::OK;
}

Status GrtePkcs8KeyOperator::GetPubkeyFromFile(std::string const& path, bytes &pubkey_bytes) {
	if (!FileExists(path)) {
        return STATUS(ErrorCode::CRYPTO_INVALID_KEYFILE, "file not exist;");
    }

    BIO_Ptr bio_ptr(BIO_new_file(path.c_str(), "r"));
    if (bio_ptr == nullptr) {
        return STATUS(ErrorCode::CRYPTO_INVALID_KEYFILE, "failed to read key file");
    }

    EVP_PKEY_Ptr pkey_ptr(
            PEM_read_bio_PUBKEY(bio_ptr.get(), nullptr, nullptr, nullptr));
    if (pkey_ptr == nullptr) {
        return STATUS(ErrorCode::CRYPTO_INVALID_KEYFILE, "failed to covert key file");
    }

    int ossl_key_type = EVP_PKEY_id((pkey_ptr.get()));
    KeyType type;
    bytes pubkey_bytes_raw;

    Status ms;
    if (ossl_key_type == EVP_PKEY_RSA) {
        type = KeyType::KEY_RSA2048_PKCS8;
        ms = RsaEvpPkey2Bytes(pkey_ptr.get(), pubkey_bytes_raw, true);
        if (!ms.ok()) {
            return ms;
        }
    } else if (ossl_key_type == EVP_PKEY_EC) {
        const EC_KEY *ec_key_ptr = EVP_PKEY_get0_EC_KEY(pkey_ptr.get());

        int ec_nid = EC_GROUP_get_curve_name(EC_KEY_get0_group(ec_key_ptr));

        if (ec_nid == NID_secp256k1) {
            type = KeyType::KEY_ECCK1_PKCS8;
        } else if (ec_nid == NID_X9_62_prime256v1) {
            type = KeyType::KEY_ECCR1_PKCS8;
        } else if (ec_nid == NID_sm2) {
            type = KeyType::KEY_SM2_PKCS8;
        } else {
            return STATUS(ErrorCode::CRYPTO_INVALID_KEYFILE, "ec key type not supported");
        }

        pubkey_bytes_raw.resize(65);
        Status ms = EcPoint2Bytes(EC_KEY_get0_public_key(ec_key_ptr), ec_nid, pubkey_bytes_raw);
        if (!ms.ok()) {
            // failed to convert BN to bytes
            return ms;
        }
        if (type == KeyType::KEY_ECCK1_PKCS8) {
            // remove prefix for k1 public key
            pubkey_bytes_raw.erase(pubkey_bytes_raw.begin());
            pubkey_bytes = std::move(pubkey_bytes_raw);
            return Status::OK;
        }
    } else {
        return STATUS(ErrorCode::CRYPTO_INVALID_KEYFILE, "key type not supported");
    }

    pubkey_bytes.resize(pubkey_bytes_raw.size() + 2);
    pubkey_bytes[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey_bytes[1] = uint8_t((uint16_t)type  & 0xff);
    std::copy_n(pubkey_bytes_raw.begin(), pubkey_bytes_raw.size(), pubkey_bytes.begin() + 2);

    return Status::OK;
}

}  // namespace mycrypto
}  // namespace cubenet

#endif // ENABLE_BABASSL
