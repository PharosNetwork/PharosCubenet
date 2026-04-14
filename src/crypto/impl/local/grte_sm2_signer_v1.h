// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_GRTE_SM2_SIGNER_V1_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_GRTE_SM2_SIGNER_V1_H_

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "include/cubenet/common/type_define.h"
#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/local/grte_inf_local.h"
#include "src/crypto/impl/openssl_helpers.h"
namespace cubenet {
namespace mycrypto {

class GrteSm2SignerV1 : public SignerBase {
public:
	GrteSm2SignerV1() = default;

    ~GrteSm2SignerV1() override;

    GrteSm2SignerV1(GrteSm2SignerV1 const& keypair) = delete;

    AlgoId GetAlgo() override {
        return AlgoId::SIGNER_SM2_LOCAL_V1;
    }

    bool IsSigner() override;
    bool IsVerifier() override;

    Status SetPrivkey(const bytes& key) override;
    Status SetPubkey(const bytes& key) override;
    Status SetKeypair(const Keypair& keypair) override;
    Status GetPubkey(bytes& pubkey) override;

    Status Sign(bytes const& message, bytes& sig) override; /* No internal hash(except z), message should be a digest */
    Status Verify(bytes const& sig, bytes const& msg) override; /* No internal hash(except z), message should be a digest */
    Status Recover(bytes const& sig, bytes const& msg, bytes& pubkey) override;;

	EVP_PKEY* GetOsslEvpPkey() {
        return ossl_evp_pkey_.get();
    }

	bool _ossl_sig_to_bin(const byte* in, uint32_t inlen, byte* out, uint32_t outlen);
	int _ossl_bin_to_sig(const byte* in, uint32_t inlen, byte* out, uint32_t outlen);

private:
	bool _ossl_z_digest(const byte* in, uint32_t inlen, byte* out, uint32_t outlen);
	int sm2_compute_z_digest(byte* out,
		const EVP_MD* digest,
		const byte* id,
		const size_t id_len,
		const EC_KEY* key);
	EVP_PKEY_Ptr ossl_evp_pkey_;
    const EC_KEY* ossl_ec_key_raw_ = nullptr;
    bytes privkey_;
    bytes pubkey_;

	// when using hardware accelerator, public key could not be extracted from the private key
	// so always keep ossl_evp_pkey_dgst_ to make sure compute z-digest correctly
	EVP_PKEY_Ptr ossl_evp_pkey_dgst_;
	EVP_PKEY* ossl_ev_dgst_raw_ = nullptr;

	EVP_PKEY_Ptr _set_dgest_evp_pkey(const bytes& key);
};

using GrteSm2SignerV1Ptr = std::shared_ptr<GrteSm2SignerV1>;

}  // namespace mycrypto
}  // namespace cubenet

#endif  // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_GRTE_SM2_SIGNER_V1_H_
