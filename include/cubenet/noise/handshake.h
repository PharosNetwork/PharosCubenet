// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_HANDSHAKE_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_HANDSHAKE_HPP

#include <vector>

#include "include/cubenet/noise/crypto/noise_crypto.h"

#include "src/crypto/mycrypto.h"
#include "include/cubenet/network/session_crypto.h"
#include "include/cubenet/noise/common/outcome.h"
#include "include/cubenet/noise/crypto/state.h"
#include "include/cubenet/noise/handshake_message_marshaller.h"

#define SL_DEBUG
#define SL_TRACE

namespace cubenet {
class NetEventHandler;
class Session;
}  // namespace cubenet

using cubelibp2p::common::ByteArray;

namespace cubelibp2p::basic {

class ReadWriter {
  public:
    using ResultType = std::shared_ptr<std::vector<uint8_t>>;
    using ReadCallbackFunc = std::function<void(outcome::result<ResultType>)>;
    using WriteCallbackFunc = std::function<void(outcome::result<size_t>)>;

    virtual ~ReadWriter() = default;

    virtual void read(ReadCallbackFunc cb) = 0;

    virtual void write(gsl::span<const uint8_t> buffer, WriteCallbackFunc cb) = 0;
};

class PacketReadWriter : public ReadWriter {
  public:
    explicit PacketReadWriter(std::shared_ptr<cubenet::Session> session);

    ~PacketReadWriter() override;

    /// read next message from the network
    void read(ReadWriter::ReadCallbackFunc cb) override;

    /// write the given bytes to the network
    void write(gsl::span<const uint8_t> buffer, ReadWriter::WriteCallbackFunc cb) override;

  private:
    std::shared_ptr<cubenet::Session> session_;
};

class Signer {
  public:
    virtual ~Signer() = default;
    virtual ByteArray pubkey() = 0;
    virtual outcome::result<ByteArray> sign(gsl::span<const uint8_t> message) = 0;

    virtual outcome::result<bool> verify(gsl::span<const uint8_t> message,
                                         const ByteArray& signature,
                                         const ByteArray& pubkey) = 0;
};

// signer with mycrypto
class MySigner : public Signer {
  public:
    explicit MySigner(cubenet::mycrypto::Keypair keypair);
    virtual ~MySigner() = default;

    ByteArray pubkey() override;

    outcome::result<ByteArray> sign(gsl::span<const uint8_t> message) override;

    outcome::result<bool> verify(gsl::span<const uint8_t> message,
                                 const ByteArray& signature,
                                 const ByteArray& pubkey) override;

  private:
    cubenet::mycrypto::Keypair keypair_;
};

class NoiseCrypto : public cubenet::SessionCrypto {
  public:
    NoiseCrypto(std::shared_ptr<security::noise::CipherState> enc,
                std::shared_ptr<security::noise::CipherState> dec);
    virtual ~NoiseCrypto() = default;

    std::shared_ptr<cubenet::bytes> Encrypt(std::shared_ptr<cubenet::bytes> buffer) override;
    std::shared_ptr<cubenet::bytes> Decrypt(std::shared_ptr<cubenet::bytes> buffer) override;

  private:
    std::shared_ptr<security::noise::CipherState> enc_;
    std::shared_ptr<security::noise::CipherState> dec_;
};

}  // namespace cubelibp2p::basic

namespace cubelibp2p::security::noise {

std::shared_ptr<CipherSuite> defaultCipherSuite();

std::shared_ptr<CipherSuite> getCipherSuiteByName(const std::string& name);

class Handshake : public std::enable_shared_from_this<Handshake> {
  public:
    Handshake(std::unique_ptr<basic::Signer> signer,
              std::unique_ptr<HandshakeMessageMarshaller> noise_marshaller,
              std::shared_ptr<cubenet::Session> session,
              bool is_initiator,
              std::shared_ptr<cubenet::NetEventHandler> handler,
              const std::string& cipher_suite_name);
    virtual ~Handshake() = default;

    outcome::result<void> Run(const std::array<uint8_t, 32>& nid, uint64_t network_id, const std::string& verification_info);

  private:
    const std::string kPayloadPrefix = "noise-static-key:";

    void setCipherStates(std::shared_ptr<CipherState> cs1, std::shared_ptr<CipherState> cs2);

    outcome::result<std::vector<uint8_t>> generateHandshakePayload(
        const DHKey& keypair,
        const std::array<uint8_t, 32>& nid);
    void sendHandshakeMessage(gsl::span<const uint8_t> payload,
                              basic::ReadWriter::WriteCallbackFunc cb);

    void readHandshakeMessage(basic::ReadWriter::ReadCallbackFunc cb);

    outcome::result<void> handleRemoteHandshakePayload(gsl::span<const uint8_t> payload);

    // handshake callback
    void hscb(outcome::result<bool> secured);

    // constructor params
    std::shared_ptr<basic::Signer> signer_;
    std::unique_ptr<HandshakeMessageMarshaller> noise_marshaller_;
    std::shared_ptr<cubenet::Session> session_;
    bool initiator_;  /// false for incoming connections
    std::shared_ptr<cubenet::NetEventHandler> handler_;

    std::shared_ptr<CipherSuite> cipher_suite_;

    std::shared_ptr<basic::PacketReadWriter> rw_;

    // other params
    std::unique_ptr<HandshakeState> handshake_state_;

    std::shared_ptr<CipherState> enc_;
    std::shared_ptr<CipherState> dec_;
    boost::optional<ByteArray> remote_peer_pubkey_;
    uint64_t network_id_{0};
    std::string verification_info_{""};
    std::string nid_;
};

}  // namespace cubelibp2p::security::noise

#endif  // CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_HANDSHAKE_HPP
