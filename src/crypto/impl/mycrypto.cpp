// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/mycrypto.h"

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/utils/utils.h"

#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <stdio.h>

#include "./algo_registry.h"
#include "./local/init.h"
#ifdef  ENABLE_BABASSL
    #include "src/crypto/crypto_engine_info.h"
    #include "./local/grte_pkcs8_key_operator.h"
#else
    #include "./local/pkcs8_key_operator.h"
#endif
#include "./openssl_helpers.h"

//#include "./cryptox/MyCryptoXInit.h"
//#include "./cryptox/MyCryptoXKeyOperator.h"


namespace cubenet {
namespace mycrypto {

namespace {
bool MyCryptoInit() {
    (void) MyCryptoLocalInit();
    //(void) MyCryptoXInit();
    return true;
}
}

bool Initializor::initialized = MyCryptoInit();

#ifndef TEE_T
namespace {
#ifdef  ENABLE_BABASSL
    KeyOperatorPtr pkcs8_keyop = std::make_shared<GrtePkcs8KeyOperator>();
#else
    KeyOperatorPtr pkcs8_keyop = std::make_shared<Pkcs8KeyOperator>();
#endif
    //KeyOperatorPtr mycryptox_keyop = std::make_shared<MyCryptoXKeyOperator>();
}

#ifdef ENABLE_BABASSL
uint32_t Utils::MyCryptoLocalConfigEngine(bool use_hardware_engine) {
	if(use_hardware_engine) {
        std::unique_ptr<GrteInfLocal> grteInf_(new GrteInfLocal());
		if(nullptr == grteInf_) {
			CryptoEngineInfo::SetName(CryptoEngineInfo::Name::Soft);
			// try to allocate card failed, use software
            return static_cast<uint32_t>(CryptoEngineInfo::GetName());
		}

		// try opening hw to check device status
		auto fd = grteInf_->_open_fd();
		if(0 <= fd) {
			// card open success
			CryptoEngineInfo::SetName(CryptoEngineInfo::Name::AntCard_V1);
			// offload configured and card open ok, use hardware
            return static_cast<uint32_t>(CryptoEngineInfo::GetName());
		} else {
            CryptoEngineInfo::SetName(CryptoEngineInfo::Name::Soft);
			// offload configured but card open failed, use software
            return static_cast<uint32_t>(CryptoEngineInfo::GetName());
		}
	} else {
        CryptoEngineInfo::SetName(CryptoEngineInfo::Name::Soft);
		// offload_crypto not configured, sw only
        return static_cast<uint32_t>(CryptoEngineInfo::GetName());
	}
}
#endif

KeyOperatorPtr Utils::GetKeyOperator(KeyType type) {
    if (type >= KeyType::KEY_PKCS8_START && type <= KeyType::KEY_PKCS8_END) {
        return pkcs8_keyop;
    } else {
        return nullptr;
    }
}

KeyOperatorPtr Utils::GetKeyOperator(std::string const& keyop_type) {
    if (keyop_type == "local") {
        return pkcs8_keyop;
    /*
    } else if (keyop_type == "mycryptox") {
        return mycryptox_keyop;
    */
    } else {
        return nullptr;
    }
}
#endif

SignerBasePtr Utils::CreateSigner(const Keypair &keypair) {

    SignerBasePtr signer;

    if (keypair.type_ == KeyType::UNKNOWN) {
        return nullptr;
    }

    // use best algo for this key type
    AlgoId algo_id = KeyAlgoMap::GetSignerAlgoByKeyType(keypair.type_);
    if (algo_id == AlgoId::UNKNOWN) {
        return nullptr;
    }

    signer = CreateSignerByAlgo(algo_id);
    if (!signer) {
        return nullptr;
    }
    auto ms = signer->SetPrivkey(keypair.privkey_id_);
    if (!keypair.privkey_id_.empty() && !ms.ok()) {
        return nullptr;
    }
    ms = signer->SetPubkey(keypair.pubkey_id_);
    if (!keypair.pubkey_id_.empty() && !ms.ok()) {
        return nullptr;
    }

    return signer;
}

PkeyCipherBasePtr Utils::CreatePkeyCipher(Keypair const& keypair) {
    PkeyCipherBasePtr pcipher;

    if (keypair.type_ == KeyType::UNKNOWN) {
        return nullptr;
    }

    AlgoId algo_id = KeyAlgoMap::GetPkeyCipherAlgoByKeyType(keypair.type_);
    if (algo_id == AlgoId::UNKNOWN) {
//        CUBE_LOG_ERROR("no signer for this key type");
        return nullptr;
    }

    pcipher.reset(AlgoRegistry<PkeyCipherBase>::Create(algo_id));
    if (!pcipher) {
//        CUBE_LOG_ERROR("failed to create pkey cipher from registry: %u", (uint16_t)algo_id);
        return nullptr;
    }

    Status ms = pcipher->SetPrivkey(keypair.privkey_id_);
    if (!keypair.privkey_id_.empty() && !ms.ok()) {
        return nullptr;
    }

    ms = pcipher->SetPubkey(keypair.pubkey_id_);
    if (!keypair.pubkey_id_.empty() && !ms.ok()) {
        return nullptr;
    }

    return pcipher;
}

EnvelopeBasePtr Utils::CreateEnvelope(Keypair const& keypair) {
    EnvelopeBasePtr envelope;

    if (keypair.type_ == KeyType::UNKNOWN) {
        return nullptr;
    }

    AlgoId algo_id = KeyAlgoMap::GetEnvelopeAlgoByKeyType(keypair.type_);
    if (algo_id == AlgoId::UNKNOWN) {
//        CUBE_LOG_ERROR("no signer for this key type");
        return nullptr;
    }

    envelope.reset(AlgoRegistry<EnvelopeBase>::Create(algo_id));
    if (!envelope) {
//        CUBE_LOG_ERROR("failed to create pkey cipher from registry: %u", (uint16_t)algo_id);
        return nullptr;
    }

    Status ms = envelope->SetPrivkey(keypair);
    if (!keypair.privkey_id_.empty() && !ms.ok()) {
//        CUBE_LOG_ERROR("failed to set private key");
        return nullptr;
    }

    return envelope;
}

SignerBasePtr Utils::CreateSignerByAlgo(AlgoId algo) {
    return SignerBasePtr(AlgoRegistry<SignerBase>::Create(algo));
}

PkeyCipherBasePtr Utils::CreatePkeyCipherByAlgo(AlgoId algo) {
    return PkeyCipherBasePtr(AlgoRegistry<PkeyCipherBase>::Create(algo));
}

EnvelopeBasePtr Utils::CreateEnvelopeByAlgo(AlgoId algo) {
    return EnvelopeBasePtr(AlgoRegistry<EnvelopeBase>::Create(algo));
}

CipherBasePtr Utils::CreateCipherByAlgo(AlgoId algo) {
    return CipherBasePtr(AlgoRegistry<CipherBase>::Create(algo));
}

Status Utils::DecodeVerify(bytes const& pubkey, bytes const& sig, bytes const& msg) {
    // decode
    if (sig.size() == 65) {
        if (pubkey.size() != 64) {
            return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "invalid pubkey for ecc k1");
        }

        SignerBasePtr signer = mycrypto::Utils::CreateSignerByAlgo(AlgoId::SIGNER_ECCK1_LOCAL_V0);
        if (!signer) {
            return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "fail to create SIGNER_ECCK1_LOCAL_V0");
        }
        Status ms = signer->SetPubkey(pubkey);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
        }

        return signer->Verify(sig, msg);
    }

    if (sig.size() > 6) {
        AlgoId algo = (AlgoId)BytesToUInt16(sig.data());
        Status ms;
//        PkeySignature sig_st;
//        Status ms = sig_st.FromBytes(sig);
//        if (!ms.ok()) {
//            return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, ms);
//        }

        SignerBasePtr signer = mycrypto::Utils::CreateSignerByAlgo(algo);
        if (!signer) {
            return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "fail to create signer for algo id:%u");

        }
        bytes raw_pubkey(pubkey.begin() + 2, pubkey.end());
        ms = signer->SetPubkey(raw_pubkey);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, ms);
        }
        return signer->Verify(sig, msg);
    }

    return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "Verify failed");
}

// NOTE: this is for secp256k1 only, no public key encoding required
// need a keypair with public key
Status Utils::DecodeRecover(bytes const& sig, bytes const& msg, bytes& pubkey_recovered) {
    if (sig.size() != 65 )
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "Invalid signature");
    if (msg.size() != 32)
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "Invalid message");

    SignerBasePtr signer = mycrypto::Utils::CreateSignerByAlgo(AlgoId::SIGNER_ECCK1_LOCAL_V0);
    if (!signer)
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "fail to create SIGNER_ECCK1_LOCAL_V0");

    return signer->Recover(sig, msg, pubkey_recovered);
}

//// given a group of signature and pubkey, return matched public key index
Status Utils::MultiVerify(const std::vector<bytes>& pubkey_list,
                        const std::vector<bytes>& signature_list, bytes const& msg,
                        std::set<int>& pubkey_matched_index) {
    // pubkey fingerprint map
    PubkeyMap pubkey_map;
    std::string verify_log = "";
    Status ms;

    if (pubkey_list.empty() || signature_list.empty()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "No pubkey or signature");
    }

    if (signature_list.size() > pubkey_list.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "THE NUM OF SIGNATURES IS GREATER THAN THE NUM OF PUBKEYS");
    }

    if (pubkey_list.size() == 1) {
        if (signature_list.size() > 1) {
            verify_log = verify_log + ("MulVerifyLog: Too many signatures in transaction (expect only one).\n");
        }

        auto& pubkey = pubkey_list[0];
        auto& signature = signature_list[0];
        ms = Utils::DecodeVerify(pubkey, signature, msg);
        if (ms.ok()) {
            pubkey_matched_index.insert(0);
        }
        verify_log = verify_log + ("MulVerifyLog:") + ms.error_message();
    } else {  /* multi-sig */
        // only calc fingerprints when AuthMap has more than one pubkey
        for (int pubkey_index = 0; pubkey_index < static_cast<int>(pubkey_list.size()); ++pubkey_index) {
            auto& pubkey = pubkey_list[pubkey_index];
            // the fp in signature is generated with pubkey with key type
            bytes pubkey_hash(Digester::Digest(pubkey).asBytes());
            bytes pubkey_fp(pubkey_hash.begin(), pubkey_hash.begin() + 4);
            // create set if not exist
            auto& fp_pubkey_set = pubkey_map[pubkey_fp];
            bool exist = false;
            for (auto i : fp_pubkey_set) {
                if (i.first == pubkey) {
                    exist = true;
                    break;
                }
            }
            if (!exist) {
                fp_pubkey_set.insert(std::make_pair(pubkey, pubkey_index));
            }
        }

        for (int index = 0; index < static_cast<int>(signature_list.size()); ++index) {
            auto& signature = signature_list[index];
            if (signature.size() == 65) {
                bytes pubkey_recovered;
                SignerBasePtr signer = mycrypto::Utils::CreateSignerByAlgo(AlgoId::SIGNER_ECCK1_CRYPTOX_V0);
                if (!signer)
                    continue;
                ms = signer->Recover(signature, msg, pubkey_recovered);
                if (!ms.ok()) {
                    verify_log = verify_log + ("MulVerifyLog: Failed to recover pubkey from signature:") + std::to_string(index) + ("\n");
                    continue;
                }
                for (int pubkey_index = 0; pubkey_index < static_cast<int>(pubkey_list.size()); ++pubkey_index) {
                    auto& pubkey = pubkey_list[pubkey_index];
                    if (pubkey == pubkey_recovered) {
                        verify_log = verify_log + ("MulVerifyLog:pubkey matched at signature ") + std::to_string(index)
                                + (" pubkey index ") + std::to_string(pubkey_index) + ("\n");
                        pubkey_matched_index.insert(pubkey_index);
                        break;
                    }
                }
            } else if (signature.size() > 6) {
                PkeySignature sig_st;
                // Need confirm: return false if any signature can't be decoded?
                ms = sig_st.FromBytes(signature);
                if (!ms.ok()) {
                    verify_log = verify_log + ("MulVerifyLog:Failed to decode signature:") + ms.error_message() + ("\n");
                    continue;
                }

                auto it = pubkey_map.find(sig_st.pubkeyfp_);
                if (it != pubkey_map.end()) {
                    for (auto& pubkey_pair : (*it).second) {
                        ms = Utils::DecodeVerify(pubkey_pair.first, signature, msg);
                        if (ms.ok()) {
                            pubkey_matched_index.insert(pubkey_pair.second);
                            break;
                        } else {
                            verify_log = verify_log + ("MulVerifyLog:invalid signature: ")
                                         + toHex(signature).c_str() + ("\n");
                        }
                    }
                }
            }
        }  /* for */
    }

    return Status(ErrorCode::SUCCESS, verify_log);
}

Status Utils::DecodeEnvelopeOpen(bytes const& ciphertext, bytes const& secretkey,
                                 bytes& plaintext, Keypair const& keypair) {
    // min_size = num + fp + algoid + sealdkey + aesciphertext_raw + IV + Tag
    if (ciphertext.size() <= 38) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext");
    }

    Status ms;

    EnvelopeBasePtr envelope;
    if (keypair.type_ == KeyType::KEY_ECCK1_PKCS8 || keypair.type_ == KeyType::KEY_RSA2048_PKCS8) {
        envelope = Utils::CreateEnvelope(keypair);
    } else if (keypair.type_ == KeyType::KEY_SM2_PKCS8 || keypair.type_ == KeyType::KEY_ECCR1_PKCS8) {
        // for gm/t reason
        bytes first_algo(ciphertext.begin() + 2, ciphertext.begin() + 4);
        auto pk_algo = (AlgoId)BytesToUInt16(first_algo.data());
        AlgoId envelop_algo = AlgoId::UNKNOWN;
        if (AlgoId::PKEY_CIPHER_ECCR1_LOCAL_V1 == pk_algo) {
            envelop_algo = AlgoId::ENVELOPE_ECCR1_LOCAL_V1;
        } else if (AlgoId::PKEY_CIPHER_ECCR1_CRYPTOX_V1 == pk_algo) {
            envelop_algo = AlgoId::ENVELOPE_ECCR1_CRYPTOX_V1;
        } else if (AlgoId::PKEY_CIPHER_SM2_LOCAL_V1 == pk_algo) {
            envelop_algo = AlgoId::ENVELOPE_SM2_LOCAL_V1;
        } else if (AlgoId::PKEY_CIPHER_SM2_CRYPTOX_V1 == pk_algo) {
            envelop_algo = AlgoId::ENVELOPE_SM2_CRYPTOX_V1;
        } else {
            return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "unknown pkeycipher type");
        }

        envelope = Utils::CreateEnvelopeByAlgo(envelop_algo);
        if (nullptr == envelope) {
            return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext");
        }
        ms = envelope->SetPrivkey(keypair);
        if (!ms.ok()) {
            return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "Fail to set envelope private key");
        }

    } else {
        return STATUS(ErrorCode::CRYPTO_INVALID_KEYTYPE, "Invalid keytype");
    }


    ms = envelope->EnvelopeOpen(ciphertext, secretkey, plaintext);
    if (!ms.ok()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "Fail to open envelope");
    }

    return Status::OK;
}

} // namespace mycrypto
} // namespace cubenet
