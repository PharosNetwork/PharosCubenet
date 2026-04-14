// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_MYCRYPTO_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_MYCRYPTO_H_

#include <memory>
#include <set>
#include <string>
#include <vector>

#include "include/cubenet/common/array_helper.h"
#include "include/cubenet/common/type_define.h"

#include "src/crypto/algo_id.h"          // key type and algo identity
#include "src/crypto/crypto_data.h"      // data definition
#include "src/crypto/crypto_status.h"    // status returned to caller

namespace cubenet {
namespace mycrypto {

class Initializor {
    static bool initialized;
};

// using CryptoSha256 = std::function<void(const unsigned char *d, size_t n, unsigned char *md)>;

class Digester {
public:
    static bool Digest(bytesConstRef input, bytesRef output);

    /******************************************************************
     * Function    : GetCryptoSha256
     * Description : Get the Digest func of current algorithm.
     * Input       : @input     None.
     * Output      : @output    -- The crypto sha256 func of current
     *                             algorithm.
     * Return      : bool: true for success, false for fail.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
//    static CryptoSha256 GetCryptoSha256();

    /******************************************************************
     * Function    : Digest
     * Description : Digest wrapper.
     * Input       : @input     -- A bytesConstRef.
     * Output      : None.
     * Return      : The h256 type Digest result.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    static h256 Digest(bytesConstRef input);

    /******************************************************************
     * Function    : Digest
     * Description : Digest wrapper.
     * Input       : @input     -- A const bytes reference.
     * Output      : None.
     * Return      : The h256 type Digest result.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    static h256 Digest(const bytes& input);

    /******************************************************************
     * Function    : Digest
     * Description : Digest wrapper.
     * Input       : @input     -- A const std::string reference.
     * Output      : None.
     * Return      : The h256 type Digest result.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    static h256 Digest(const std::string& input);

    /******************************************************************
     * Function    : Digest
     * Description : Digest wrapper.
     * Input       : @input     -- A const FixedHash<N> reference.
     * Output      : None.
     * Return      : The h256 type Digest result.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    // template <unsigned N>
    // static h256 Digest(const FixedHash<N>& input, DigestType dt = DigestType::DEDAULT);
    template <unsigned N>
    static h256 Digest(const ArrayHelper<N>& input);

    /******************************************************************
     * Function    : Digest
     * Description : Digest wrapper.
     * Input       : @input         -- A const std::string reference.
     *               @is_nibbles    -- Indicate if input is nibbles.
     * Output      : None.
     * Return      : The std::string type Digest result.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    static std::string Digest(const std::string& input, bool is_nibbles);

    /******************************************************************
     * Function    : Digest
     * Description : Digest wrapper.
     * Input       : @inputs    -- A const std::vector<std::string>
     *                             reference.
     * Output      : None.
     * Return      : The h256 type Digest result.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    static h256 Digest(std::vector<std::string> const& inputs);

    // Set && Get Default Hash Algorithm type fuction Digest
    static DigestType GetDefaultDigestType();
    static void SetDefaultDigestType(DigestType dt, bool force = false);
    static bool IsDigestTypeInit();


    static bool DigestWithType(bytesConstRef input, bytesRef output, DigestType dt = DigestType::SHA256);

    /******************************************************************
     * Function    : GetCryptoSha256
     * Description : Get the Digest func of current algorithm.
     * Input       : @input     None.
     * Output      : @output    -- The crypto sha256 func of current
     *                             algorithm.
     * Return      : bool: true for success, false for fail.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
//    static CryptoSha256 GetCryptoSha256();

    /******************************************************************
     * Function    : Digest
     * Description : Digest wrapper.
     * Input       : @input     -- A bytesConstRef.
     * Output      : None.
     * Return      : The h256 type Digest result.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    static h256 DigestWithType(bytesConstRef input, DigestType dt = DigestType::SHA256);

    /******************************************************************
     * Function    : Digest
     * Description : Digest wrapper.
     * Input       : @input     -- A const bytes reference.
     * Output      : None.
     * Return      : The h256 type Digest result.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    static h256 DigestWithType(const bytes& input, DigestType dt = DigestType::SHA256);

    /******************************************************************
     * Function    : Digest
     * Description : Digest wrapper.
     * Input       : @input     -- A const std::string reference.
     * Output      : None.
     * Return      : The h256 type Digest result.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    static h256 DigestWithType(const std::string& input, DigestType dt = DigestType::SHA256);

    /******************************************************************
     * Function    : Digest
     * Description : Digest wrapper.
     * Input       : @input     -- A const FixedHash<N> reference.
     * Output      : None.
     * Return      : The h256 type Digest result.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    // template <unsigned N>
    // static h256 Digest(const FixedHash<N>& input, DigestType dt = DigestType::SHA256);
    template <unsigned N>
    static h256 DigestWithType(const ArrayHelper<N>& input, DigestType dt = DigestType::SHA256);

    /******************************************************************
     * Function    : Digest
     * Description : Digest wrapper.
     * Input       : @input         -- A const std::string reference.
     *               @is_nibbles    -- Indicate if input is nibbles.
     * Output      : None.
     * Return      : The std::string type Digest result.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    static std::string DigestWithType(const std::string& input, bool is_nibbles, DigestType dt = DigestType::SHA256);

    /******************************************************************
     * Function    : Digest
     * Description : Digest wrapper.
     * Input       : @inputs    -- A const std::vector<std::string>
     *                             reference.
     * Output      : None.
     * Return      : The h256 type Digest result.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    static h256 DigestWithType(std::vector<std::string> const& inputs, DigestType dt = DigestType::SHA256);
};

// template <unsigned N>
// h256 Digester::Digest(const FixedHash<N>& input, DigestType dt) {
//     return Digest(input.ref(), dt);
// }

template <unsigned N>
h256 Digester::Digest(const ArrayHelper<N>& input) {
    return Digest(input.ref());
}

template <unsigned N>
h256 Digester::DigestWithType(const ArrayHelper<N>& input, DigestType dt) {
    return DigestWithType(input.ref(), dt);
}

class CipherBase {
public:
    CipherBase() = default;
    CipherBase(CipherBase const& s) = delete;
    virtual ~CipherBase() = default;

public:
    virtual Status SetKey(bytes &secret_key) = 0;
    virtual Status Encrypt(bytes const &plaintext, bytes &ciphertext) = 0;
    virtual Status Decrypt(bytes const &ciphertext, bytes &plaintext) = 0;
};
using CipherBasePtr = std::shared_ptr<CipherBase>;

class SignerBase {
public:
    virtual ~SignerBase() = default;
    SignerBase() = default;
    SignerBase(SignerBase const& signer) = default;

    virtual AlgoId GetAlgo() = 0;

    virtual bool IsSigner() = 0;
    virtual bool IsVerifier() = 0;
    // set publickey/set privatekey can only process raw_key, such as keypair.pubkey/privkey
    virtual Status SetPrivkey(const bytes& key) = 0;
    virtual Status SetPubkey(const bytes& key) = 0;
    virtual Status SetKeypair(const Keypair& keypair) = 0;
    // get encoded publickey except k1
    virtual Status GetPubkey(bytes& pubkey) = 0;

    virtual Status Sign(bytes const &message, bytes &sig) = 0;
    virtual Status Verify(bytes const &sig, bytes const &msg) = 0;
    virtual Status Recover(bytes const &sig, bytes const &msg, bytes &pubkey) = 0;

    virtual Status InitFastTable(){ return Status::OK; }
};
using SignerBasePtr = std::shared_ptr<SignerBase>;

class PkeyCipherBase {
public:
    virtual ~PkeyCipherBase() = default;
    PkeyCipherBase() = default;
    PkeyCipherBase(PkeyCipherBase const& pcipher) = default;

    virtual AlgoId GetAlgo() = 0;

    virtual bool IsEncryptor() = 0;
    virtual bool IsDecryptor() = 0;
    // set publickey/set privatekey can only process raw_key, such as keypair.pubkey/privkey
    virtual Status SetPrivkey(const bytes& key) = 0;
    virtual Status SetPubkey(const bytes& key) = 0;
    virtual Status SetKeypair(const Keypair& keypair) = 0;

    virtual Status GetPubkey(bytes& pubkey) = 0;

    virtual Status Encrypt(bytes const& plaintext, bytes& ciphertext) = 0;
    virtual Status Decrypt(bytes const& ciphertext, bytes& plaintext) = 0;
};
using PkeyCipherBasePtr = std::shared_ptr<PkeyCipherBase>;

class EnvelopeBase {
public:
    virtual ~EnvelopeBase() = default;
    EnvelopeBase() = default;

    virtual AlgoId GetAlgo() = 0;

    virtual bool IsEncryptor() = 0;
    virtual bool IsDecryptor() = 0;
    // set publickey/set privatekey can only process raw_key, such as keypair.pubkey/privkey
    virtual Status SetPubkeyList(std::vector<bytes> pubkey_list) = 0;
    virtual Status SetPrivkey(Keypair const& keypair) = 0;

    virtual Status EnvelopeSeal(bytes const& plaintext, bytes const& secret_key, bytes& ciphertext) = 0;
    virtual Status EnvelopeOpen(bytes const& ciphertext, bytes const& secret_key, bytes& plaintext) = 0;
};
using EnvelopeBasePtr = std::shared_ptr<EnvelopeBase>;

class KeyOperator {
public:
    virtual ~KeyOperator() = default;
    KeyOperator() = default;
    KeyOperator(KeyOperator const& k) = default;

public:
    virtual Status Generate(KeyType type, Keypair& keypair) = 0;
    virtual Status Load(std::string const& arg1, std::string const& arg2, Keypair& keypair) = 0;
    virtual Status Save(Keypair const& keypair, std::string const& arg1, std::string const& arg2) = 0;
    virtual Status LoadFromPubkey(bytes const& pubkey_bytes, Keypair& keypair) = 0;
    virtual Status LoadFromPrivkey(bytes const& privkey_bytes, Keypair& keypair) = 0;
    virtual Status GetPubkeyFromFile(std::string const& path, bytes &pubkey_bytes) = 0;
};
using KeyOperatorPtr = std::shared_ptr<KeyOperator>;

class Utils {
public:
    #ifdef ENABLE_BABASSL
        static uint32_t MyCryptoLocalConfigEngine(bool use_hardware_engine);
    #endif // ENABLE_BABASSL
    static KeyOperatorPtr GetKeyOperator(KeyType type);
    static KeyOperatorPtr GetKeyOperator(std::string const& keyop_type = "local");

    /*
     * create algo instance by algo id
     */
    static SignerBasePtr CreateSignerByAlgo(AlgoId algo);
    static PkeyCipherBasePtr CreatePkeyCipherByAlgo(AlgoId algo);
    static EnvelopeBasePtr CreateEnvelopeByAlgo(AlgoId algo);
    static CipherBasePtr CreateCipherByAlgo(AlgoId algo);

    /*
     * create algo instance by keypair; always return best algo
     * for <KeyType, Best_AlgoId> mapping, see KeyAlgoMap
     */
    static SignerBasePtr CreateSigner(Keypair const& keypair);
    static PkeyCipherBasePtr CreatePkeyCipher(Keypair const& keypair);
    static EnvelopeBasePtr CreateEnvelope(Keypair const& keypair);

    // Verify with pubkey in bytes (authmap)
    static Status DecodeVerify(bytes const& pubkey, bytes const& sig, bytes const& msg);

    // Recover public key from signature
    static Status DecodeRecover(bytes const& sig, bytes const& msg, bytes& pubkey_recovered);

    // Verify with multiple pubkey and signature
    static Status MultiVerify(const std::vector<bytes>& pubkey_list,
                            const std::vector<bytes>& signature_list, bytes const& msg,
                            std::set<int>& matched_index);
    //    // Verify with cached signer
    //    static Status CachedVerify(SignerBasePtr& signer, bytes const& sig, bytes const& msg, bool update_signer = false);
    // Open envelope with keypair
    static Status DecodeEnvelopeOpen(bytes const& ciphertext, bytes const& secretkey,
                            bytes& plaintext, Keypair const& keypair);
};

} // namespace mycrypto
} // namespace cubenet

#endif // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_MYCRYPTO_H_
