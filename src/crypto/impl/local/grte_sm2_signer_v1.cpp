// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifdef ENABLE_BABASSL

#include <iostream>
#include <utility>

#include "openssl/ecdsa.h"
#include "openssl/crypto.h"
#include "crypto/ec/ec_local.h"
#include <crypto/ec.h>
#include <crypto/evp.h>

#include "src/crypto/crypto_engine_info.h"
#include "src/crypto/impl/local/grte_sm2_signer_v1.h"
#include "src/crypto/mycrypto.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {
namespace mycrypto {
static const uint32_t SM3DigestLen = 32;
static const uint32_t SM2SignatureLen = 64;
static const uint32_t SM2SignatureMaxLen = 78; // ASN1 + algoid + fp

static const uint32_t SM2DefaultIdLen = 16;
static const bytes SM2DefaultId = { 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38,
                            		0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38};

GrteSm2SignerV1::~GrteSm2SignerV1() {
    if (!privkey_.empty()) {
        OPENSSL_cleanse(privkey_.data(), privkey_.size());
    }
}

int GrteSm2SignerV1::sm2_compute_z_digest(uint8_t *out,
                         const EVP_MD *digest,
                         const uint8_t *id,
                         const size_t id_len,
                         const EC_KEY *key) {
    int rc = 0;
    const EC_GROUP *group = EC_KEY_get0_group(key);
    BN_CTX *ctx = NULL;
    EVP_MD_CTX *hash = NULL;
    BIGNUM *p = NULL;
    BIGNUM *a = NULL;
    BIGNUM *b = NULL;
    BIGNUM *xG = NULL;
    BIGNUM *yG = NULL;
    BIGNUM *xA = NULL;
    BIGNUM *yA = NULL;
    int p_bytes = 0;
    uint16_t entl = 0;
    uint8_t e_byte = 0;
	std::unique_ptr<uint8_t[]> buf;

    hash = EVP_MD_CTX_new();
    ctx = BN_CTX_new();
    if (hash == NULL || ctx == NULL) {
        goto done;
    }

    p = BN_CTX_get(ctx);
    a = BN_CTX_get(ctx);
    b = BN_CTX_get(ctx);
    xG = BN_CTX_get(ctx);
    yG = BN_CTX_get(ctx);
    xA = BN_CTX_get(ctx);
    yA = BN_CTX_get(ctx);

    if (yA == NULL) {
        goto done;
    }

    if (!EVP_DigestInit(hash, digest)) {
        goto done;
    }

    /* Z = h(ENTL || ID || a || b || xG || yG || xA || yA) */

    if (id_len >= (UINT16_MAX / 8)) {
        /* too large */
        goto done;
    }

    entl = (uint16_t)(8 * id_len);

    e_byte = entl >> 8;
    if (!EVP_DigestUpdate(hash, &e_byte, 1)) {
        goto done;
    }
    e_byte = entl & 0xFF;
    if (!EVP_DigestUpdate(hash, &e_byte, 1)) {
        goto done;
    }

    if (id_len > 0 && !EVP_DigestUpdate(hash, id, id_len)) {
        goto done;
    }

    if (!EC_GROUP_get_curve(group, p, a, b, ctx)) {
        goto done;
    }

    p_bytes = BN_num_bytes(p);
    buf.reset(new uint8_t[p_bytes]);
	memset(buf.get(), 0, p_bytes);

    if (BN_bn2binpad(a, buf.get(), p_bytes) < 0
            || !EVP_DigestUpdate(hash, buf.get(), p_bytes)
            || BN_bn2binpad(b, buf.get(), p_bytes) < 0
            || !EVP_DigestUpdate(hash, buf.get(), p_bytes)
            || !EC_POINT_get_affine_coordinates(group,
                                                EC_GROUP_get0_generator(group),
                                                xG, yG, ctx)
            || BN_bn2binpad(xG, buf.get(), p_bytes) < 0
            || !EVP_DigestUpdate(hash, buf.get(), p_bytes)
            || BN_bn2binpad(yG, buf.get(), p_bytes) < 0
            || !EVP_DigestUpdate(hash, buf.get(), p_bytes)
            || !EC_POINT_get_affine_coordinates(group,
                                                EC_KEY_get0_public_key(key),
                                                xA, yA, ctx)
            || BN_bn2binpad(xA, buf.get(), p_bytes) < 0
            || !EVP_DigestUpdate(hash, buf.get(), p_bytes)
            || BN_bn2binpad(yA, buf.get(), p_bytes) < 0
            || !EVP_DigestUpdate(hash, buf.get(), p_bytes)
            || !EVP_DigestFinal(hash, out, NULL)) {
        goto done;
    }

    rc = 1;

 done:
    BN_CTX_free(ctx);
    EVP_MD_CTX_free(hash);
    return rc;
}

bool GrteSm2SignerV1::_ossl_z_digest(const byte* in, uint32_t inlen, byte* out, uint32_t outlen) {
	if (ossl_ev_dgst_raw_ == nullptr) {
		// ossl_ev_dgst_raw_ == nullptr
		return true;
	}
	EVP_PKEY_CTX_Ptr ctx(EVP_PKEY_CTX_new(ossl_ev_dgst_raw_, nullptr));
	if (nullptr == ctx) {
		// nullptr == ctx
		return false;
	}
	EC_KEY *ec = ctx->pkey->pkey.ec;
	EVP_MD_CTX_Ptr hash(EVP_MD_CTX_new());
	const EVP_MD * digest = EVP_sm3();
	size_t md_size = EVP_MD_size(digest);
	if (md_size > outlen) {
		// md_size(%lu) > outlen (%u)", md_size, outlen
		return false;
	}

	if (0 == sm2_compute_z_digest(out, digest, SM2DefaultId.data(), SM2DefaultIdLen, ec)) {
		// sm2_compute_z_digest failed"
		return false;
	}
	if (!EVP_DigestInit(hash.get(), digest)
		|| !EVP_DigestUpdate(hash.get(), out, md_size)
		|| !EVP_DigestUpdate(hash.get(), in, inlen)
		|| !EVP_DigestFinal(hash.get(), out, NULL)) {
		// EVP_DigestInit failed
		return false;
	}

	return true;
}

bool GrteSm2SignerV1::_ossl_sig_to_bin(const uint8_t* in, uint32_t inlen, uint8_t* out, uint32_t outlen) {
	memset(out, 0, outlen);
	const uint8_t *p = in;
	std::unique_ptr<ECDSA_SIG> S(d2i_ECDSA_SIG(NULL, &p, static_cast<int64_t>(inlen)));
	if (S == nullptr) {
		// d2i_ECDSA_SIG failed
		return false;
	}

	BN_bn2bin(S->r, reinterpret_cast<uint8_t*>(out + 32 - BN_num_bytes(S->r)));
	BN_bn2bin(S->s, reinterpret_cast<uint8_t*>(out + 64 - BN_num_bytes(S->s)));

	return true;
}

int GrteSm2SignerV1::_ossl_bin_to_sig(const uint8_t* in, uint32_t inlen, uint8_t* out, uint32_t outlen) {
	std::unique_ptr<ECDSA_SIG> S(ECDSA_SIG_new());
    if (S == nullptr) {
		return 0;
    }
	S->r = BN_bin2bn(in, 32, S->r);
	S->s = BN_bin2bn(in + 32, 32, S->s);
    if (!S->r || !S->s) {
		CUBE_LOG_ERROR("BN_bin2bn failed");
    }
	return i2d_ECDSA_SIG(S.get(), &out);
}

EVP_PKEY_Ptr GrteSm2SignerV1::_set_dgest_evp_pkey(const bytes & key) {
	EC_GROUP_Ptr ec_group_ptr(EC_GROUP_new_by_curve_name(NID_sm2));
	if (!ec_group_ptr) {
		return nullptr;
	}
	EC_KEY_Ptr ec_key_ptr(EC_KEY_new());
	if (!ec_key_ptr) {
		return nullptr;
	}
	auto ret = EC_KEY_set_group(ec_key_ptr.get(), ec_group_ptr.get());
	if (ret != 1) {
		return nullptr;
	}
	ret = EC_KEY_oct2key(ec_key_ptr.get(), key.data(), key.size(), nullptr);
	if (ret != 1) {
		return nullptr;
	}

	EVP_PKEY_Ptr evp_pkey_ptr(EVP_PKEY_new());
	if (!evp_pkey_ptr) {
		return nullptr;
	}

	ret = EVP_PKEY_set1_EC_KEY(evp_pkey_ptr.get(), ec_key_ptr.get());
	if (ret != 1) {
		return nullptr;
	}

	ret = EVP_PKEY_set_alias_type(evp_pkey_ptr.get(), EVP_PKEY_SM2);
	if (ret != 1) {
		return nullptr;
	}

	return evp_pkey_ptr;
}

bool GrteSm2SignerV1::IsSigner() {
	if (!ossl_evp_pkey_ || !ossl_ec_key_raw_)
		return false;
	return (EC_KEY_get0_private_key(ossl_ec_key_raw_) != nullptr);
}

bool GrteSm2SignerV1::IsVerifier() {
	return !!ossl_evp_pkey_;
}

Status GrteSm2SignerV1::SetPrivkey(const bytes& key) {
	if (CryptoEngineInfo::Name::AntCard_V1 == CryptoEngineInfo::GetName()) {
		if (32 != key.size()) {
			return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "Invalid private key");
		}

		bytes zero(32);
		if (zero == key) {
			return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "Invalid private key");
		}
		if (IsSigner()) {
			return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "Already has private key set");
		}

		ossl_evp_pkey_.reset(EccKeyBytes2EvpPkey(key, NID_sm2, false));
		if (!ossl_evp_pkey_) {
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "Failed to convert bytes to EVP_PKEY");
		}
		ossl_ec_key_raw_ = EVP_PKEY_get0_EC_KEY(ossl_evp_pkey_.get());
		// openssl's ugly hack: EVP_PKEY_set_alias_type is designed to set an alias for key type,
		// but we use it to force OpenSSL to treat this EC key as SM2. Since standard OpenSSL
		// doesn't support SM2, this hack tricks OpenSSL into accepting SM2 keys. Only works
		// properly with BABSSL (Ant's OpenSSL fork with SM2 support).
		if (1 != EVP_PKEY_set_alias_type(ossl_evp_pkey_.get(), EVP_PKEY_SM2)) {
			// shoud not happen
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKOWN ERROR");
		}
	} else if (CryptoEngineInfo::Name::Soft == CryptoEngineInfo::GetName()) {
		int ret;
		if (32 != key.size()) {
			return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "Invalid private key");
		}
		bytes zero(32);
		if (zero == key) {
			return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "Invalid private key");
		}
		if (IsSigner()) {
			return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "Already has private key set");
		}
		ossl_evp_pkey_.reset(EccKeyBytes2EvpPkey(key, NID_sm2, false));
		if (!ossl_evp_pkey_) {
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "Failed to convert bytes to EVP_PKEY");
		}
		ossl_ec_key_raw_ = EVP_PKEY_get0_EC_KEY(ossl_evp_pkey_.get());
		// openssl's ugly hack: force OpenSSL to treat this key as SM2 (same as above)
		ret = EVP_PKEY_set_alias_type(ossl_evp_pkey_.get(), EVP_PKEY_SM2);
		if (ret != 1) {
			// shoud not happen
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKOWN ERROR");
		}
	} else {
		// unexpected crypto engine name
	}

	privkey_ = key;
    return Status::OK;
}

// for raw pubkey
Status GrteSm2SignerV1::SetPubkey(const bytes& key) {
	if (65 != key.size() || 0x04 != key[0]) {
		return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
	}

	if (CryptoEngineInfo::Name::AntCard_V1 == CryptoEngineInfo::GetName()) {
		if (IsVerifier()) {
			ossl_evp_pkey_dgst_ = _set_dgest_evp_pkey(key);
			ossl_ev_dgst_raw_ = ossl_evp_pkey_dgst_.get();
			CUBE_LOG_DEBUG("IsVerifier:%s\n" , toHex(key).c_str());
		} else {
			ossl_evp_pkey_ = _set_dgest_evp_pkey(key);
			ossl_ev_dgst_raw_ = ossl_evp_pkey_.get();

			CUBE_LOG_DEBUG("NotVerifier:%s\n", toHex(key).c_str());
		}
	} else if (CryptoEngineInfo::Name::Soft == CryptoEngineInfo::GetName()) {
		if (IsVerifier()) {
			pubkey_ = key;
			CUBE_LOG_DEBUG("IsVerifier:%s\n", toHex(key).c_str());
			return Status::OK;
		}
		int ret;
		EC_GROUP_Ptr ec_group_ptr(EC_GROUP_new_by_curve_name(NID_sm2));
		if (!ec_group_ptr)
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");
		EC_KEY_Ptr ec_key_ptr(EC_KEY_new());
		if (!ec_key_ptr)
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");
		ret = EC_KEY_set_group(ec_key_ptr.get(), ec_group_ptr.get());
		if (ret != 1)
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");
		ret = EC_KEY_oct2key(ec_key_ptr.get(), key.data(), key.size(), nullptr);
		if (ret != 1)
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");

		EVP_PKEY_Ptr evp_pkey_ptr(EVP_PKEY_new());
		if (!ec_key_ptr)
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");

		ret = EVP_PKEY_set1_EC_KEY(evp_pkey_ptr.get(), ec_key_ptr.get());
		if (ret != 1)
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");

		ret = EVP_PKEY_set_alias_type(evp_pkey_ptr.get(), EVP_PKEY_SM2);
		if (ret != 1)
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");

		ossl_evp_pkey_ = std::move(evp_pkey_ptr);
		CUBE_LOG_DEBUG("NotVerifier:%s\n", toHex(key).c_str());
	} else {
		// unexpected crypto engine name
	}

	pubkey_ = key;
	return Status::OK;
}

Status GrteSm2SignerV1::SetKeypair(const Keypair& keypair) {
    if (KeyType::KEY_SM2_PKCS8 != keypair.type_) {
        return STATUS(ErrorCode::CRYPTO_INVALID_KEYTYPE, "INVALID KEYTYPE");
    }

    Status ms;
    if (!keypair.privkey_id_.empty()) {
        ms = SetPrivkey(keypair.privkey_id_);
        if (!ms.ok()) {
            return ms;
        }
    }

    if (!keypair.pubkey_id_.empty()) {
        ms = SetPubkey(keypair.pubkey_id_);
        if (!ms.ok()) {
            return ms;
        }
    }
    return Status::OK;
}

Status GrteSm2SignerV1::GetPubkey(bytes& pubkey) {
    KeyType type = KeyType::KEY_SM2_PKCS8;
    if (!IsVerifier())
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "no public key");
    pubkey.resize(pubkey_.size() + 2);
    pubkey[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey[1] = uint8_t((uint16_t)type & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey.begin() + 2);

    return Status::OK;
}

Status GrteSm2SignerV1::Sign(bytes const &message, bytes &sig) {
	if (CryptoEngineInfo::Name::AntCard_V1 == CryptoEngineInfo::GetName()) {
		if (32 != message.size()) {
			return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "message to be signed must be 32-bytes.");
		}

		if (!IsSigner()) {
			return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "signer has no private key");
		}

		GRTE_TC_SM2_SIGN_IN req;
		GRTE_TC_SM2_SIGN_OUT *res;

		int wlen, rlen;
		uint8_t Buffer[1024];

		if (!_ossl_z_digest(message.data(), message.size(), req.dgst, sizeof(req.dgst))) {
			OPENSSL_cleanse(&req, sizeof(req));
			return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "_do_z_digest FAILURE");
		}
		memcpy(req.key, privkey_.data(), privkey_.size());

		wlen = sizeof(GRTE_TC_SM2_SIGN_IN);
		req.tch.uReqHead = 0x22222222;
		req.tch.uCmdCode = 0x0001C112;
		req.tch.uTaskId = 0;
		req.tch.uDGLen = 64;

		rlen = static_cast<int>(sizeof(Buffer));
		res = reinterpret_cast<GRTE_TC_SM2_SIGN_OUT *>(Buffer);
		std::unique_ptr<GrteInfLocal> grteInfLocal(new GrteInfLocal());
		grteInfLocal->_open_fd();
		if (!grteInfLocal->_cmd_run(CMD_SM2_SIGN, 20, reinterpret_cast<uint8_t *>(&req), wlen, Buffer, &rlen, false)) {
			OPENSSL_cleanse(&req, sizeof(req));
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}

		if (res->tch.uCmdCode != 0) {
			OPENSSL_cleanse(&req, sizeof(req));
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}

		bytes raw_sig(SM2SignatureMaxLen);
		int sig_len = _ossl_bin_to_sig(res->r, res->tch.uDGLen, raw_sig.data(), raw_sig.size());
		if (sig_len == 0) {
			OPENSSL_cleanse(&req, sizeof(req));
			return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "_ossl_bin_to_sig FAILURE");
		}
		raw_sig.resize(sig_len);

		AlgoId algo = AlgoId::SIGNER_SM2_LOCAL_V1;
		KeyType type = KeyType::KEY_SM2_PKCS8;
		bytes pubkey_encoded(2 + pubkey_.size());
		pubkey_encoded[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
		pubkey_encoded[1] = uint8_t((uint16_t)type  & 0xff);
		std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey_encoded.begin() + 2);
		PkeySignature sig_v1(algo, pubkey_encoded, raw_sig);
		sig = sig_v1.ToBytes();
		OPENSSL_cleanse(&req, sizeof(req));
	} else if (CryptoEngineInfo::Name::Soft == CryptoEngineInfo::GetName()) {
		if (32 != message.size()) {
			return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "message to be signed must be 32-bytes.");
		}

		if (!IsSigner()) {
			return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "signer has no private key");
		}

		// USE EVP_PKEY, so use SM3 again, so hash message twice indeed
		size_t sig_len = 0;
		bytes raw_sig;
		int ret;

		EVP_MD_CTX_Ptr md_ctx(EVP_MD_CTX_new());
		if (nullptr == md_ctx) {
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}

		EVP_PKEY_CTX_Ptr sctx(EVP_PKEY_CTX_new(ossl_evp_pkey_.get(), nullptr));
		if (nullptr == sctx) {
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}

		EVP_MD_CTX_set_pkey_ctx(md_ctx.get(), sctx.get());

		ret = EVP_PKEY_CTX_set1_id(sctx.get(), SM2DefaultId.data(), SM2DefaultIdLen);
		if (1 != ret) {
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}

		ret = EVP_DigestSignInit(md_ctx.get(), nullptr, EVP_sm3(), nullptr, ossl_evp_pkey_.get());
		if (1 != ret) {
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}

		ret = EVP_DigestSign(md_ctx.get(), nullptr, &sig_len, message.data(), message.size());
		if (1 != ret) {
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}

		raw_sig.resize(sig_len);
		ret = EVP_DigestSign(md_ctx.get(), raw_sig.data(), &sig_len, message.data(), message.size());
		if (1 != ret) {
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}

		// hard to get here?
		if (raw_sig.size() > sig_len) {
			raw_sig.resize(sig_len);
		}

		AlgoId algo = AlgoId::SIGNER_SM2_LOCAL_V1;
		KeyType type = KeyType::KEY_SM2_PKCS8;
		bytes pubkey_encoded(2 + pubkey_.size());
		pubkey_encoded[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
		pubkey_encoded[1] = uint8_t((uint16_t)type  & 0xff);
		std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey_encoded.begin() + 2);
		PkeySignature sig_v1(algo, pubkey_encoded, raw_sig);
		sig = sig_v1.ToBytes();

		CUBE_LOG_DEBUG("sw Sign success\n");

	#ifdef __DEBUG
		Status v_status = {};
		CUBE_LOG_DEBUG("sw verify test %d\n",  __LINE__);
		v_status = Verify(sig, message);
		CUBE_LOG_DEBUG("%d verify_msg:%s\n", __LINE__, v_status.error_message().c_str());
	#endif
	} else {
		// unexpected crypto engine name
	}

	CUBE_LOG_DEBUG("engine:%u msgL:%lu, sigL:%lu\n",
		static_cast<uint32_t>(CryptoEngineInfo::GetName()),
		message.size(), sig.size());
    return Status::OK;
}

Status GrteSm2SignerV1::Verify(bytes const &sig, bytes const &message) {
	CUBE_LOG_DEBUG("engine:%u msgL:%lu, sigL:%lu\n",
		static_cast<uint32_t>(CryptoEngineInfo::GetName()),
		message.size(), sig.size());
	if (CryptoEngineInfo::Name::AntCard_V1 == CryptoEngineInfo::GetName()) {
		if (32 != message.size()) {
			return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "message to be signed must be 32-bytes.");
		}

		if (SM2SignatureMaxLen < sig.size()) {
			return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "Invalid signature");
		}

		if (!IsVerifier()) {
			return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "signer has no public key");
		}

		// No calculate public key fingerprints for performance reason
		Status ms;
		PkeySignature sig_st;
		ms = sig_st.FromBytes(sig);
		if (!ms.ok()) {
			return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, ms);
		}

		KeyType type = KeyType::KEY_SM2_PKCS8;
		bytes pubkey_encoded(2 + pubkey_.size());
		pubkey_encoded[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
		pubkey_encoded[1] = uint8_t((uint16_t)type  & 0xff);
		std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey_encoded.begin() + 2);
		bytes pubkey_hash(Digester::Digest(pubkey_encoded).asBytes());
		if (!std::equal(sig_st.pubkeyfp_.begin(), sig_st.pubkeyfp_.end(), pubkey_hash.begin())) {
			return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "PUBLIC KEY NOT MATCH");
		}

		GRTE_TC_SM2_VERIFY_IN req;
		GRTE_TC_SM2_VERIFY_OUT *res;
		int wlen, rlen;
		byte Buffer[1024];

		memset(&req, 0, sizeof(req));
		wlen = sizeof(GRTE_TC_SM2_VERIFY_IN);
		req.tch.uReqHead = 0x22222222;
		req.tch.uCmdCode = 0x0001C113;
		req.tch.uTaskId = 0;
		req.tch.uDGLen = 160;

		if (!_ossl_sig_to_bin(sig_st.sig_.data(), sig_st.sig_.size(), req.sig, sizeof(req.sig))) {
			OPENSSL_cleanse(&req, sizeof(req));
			return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "_ossl_sig_to_bin FAILURE");
		}
		if (!_ossl_z_digest(message.data(), message.size(), req.dgst, sizeof(req.dgst))) {
			OPENSSL_cleanse(&req, sizeof(req));
			return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "_do_z_digest FAILURE");
		}

		memcpy(req.pub, pubkey_.data() + 1, sizeof(req.pub));

		rlen = static_cast<int>(sizeof(Buffer));
		res = reinterpret_cast<GRTE_TC_SM2_VERIFY_OUT *>(Buffer);
		std::unique_ptr<GrteInfLocal> grteInfLocal(new GrteInfLocal());

		grteInfLocal->_open_fd();
		if (!grteInfLocal->_cmd_run(CMD_SM2_VERIFY, 20, reinterpret_cast<uint8_t *>(&req), wlen, Buffer, &rlen, false)) {
			OPENSSL_cleanse(&req, sizeof(req));
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}

		if (res->tch.uCmdCode != 0) {
			OPENSSL_cleanse(&req, sizeof(req));
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}
		OPENSSL_cleanse(&req, sizeof(req));
	} else if (CryptoEngineInfo::Name::Soft == CryptoEngineInfo::GetName()) {
		if (32 != message.size()) {
			return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "message to be signed must be 32-bytes.");
		}

		if (SM2SignatureMaxLen < sig.size()) {
			return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "Invalid signature");
		}

		if (!IsVerifier()) {
			return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "signer has no public key");
		}

		// No calculate public key fingerprints for performance reason
		Status ms;
		PkeySignature sig_st;
		ms = sig_st.FromBytes(sig);
		if (!ms.ok()) {
			return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, ms);
		}

		if (AlgoId::SIGNER_SM2_LOCAL_V1 != sig_st.algo_) {
			return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "Not a SM2 signature");
		}

		KeyType type = KeyType::KEY_SM2_PKCS8;
		bytes pubkey_encoded(2 + pubkey_.size());
		pubkey_encoded[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
		pubkey_encoded[1] = uint8_t((uint16_t)type  & 0xff);
		std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey_encoded.begin() + 2);
		bytes pubkey_hash(Digester::Digest(pubkey_encoded).asBytes());
		if (!std::equal(sig_st.pubkeyfp_.begin(), sig_st.pubkeyfp_.end(), pubkey_hash.begin())) {
			return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "PUBLIC KEY NOT MATCH");
		}

		int ret;

		EVP_MD_CTX_Ptr md_ctx(EVP_MD_CTX_new());
		if (nullptr == md_ctx) {
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}

		EVP_PKEY_CTX_Ptr sctx(EVP_PKEY_CTX_new(ossl_evp_pkey_.get(), nullptr));
		if (nullptr == sctx) {
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}

		ret = EVP_PKEY_CTX_set1_id(sctx.get(), SM2DefaultId.data(), SM2DefaultIdLen);
		if (1 != ret) {
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}
		EVP_MD_CTX_set_pkey_ctx(md_ctx.get(), sctx.get());

		ret = EVP_DigestVerifyInit(md_ctx.get(), nullptr, EVP_sm3(), nullptr, ossl_evp_pkey_.get());
		if (1 != ret) {
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}

		bytes raw_sig = sig_st.sig_;
		ret = EVP_DigestVerify(md_ctx.get(), raw_sig.data(), raw_sig.size(), message.data(), message.size());
		if (1 != ret) {
			return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
		}
	} else {
		// unexpected crypto engine name
	}

    return Status::OK;
}

Status GrteSm2SignerV1::Recover(bytes const &sig, bytes const &msg, bytes &pubkey) {
    return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "UNABLE TO RECOVER PUBLICKEY FROM SM2 SIGNATURE, USE PUBLICKEY FINGERPRINT DIRECTLY");
}

}  // namespace mycrypto
}  // namespace cubenet

#endif // ENABLE_BABASSL
