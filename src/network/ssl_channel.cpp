// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/network/ssl_channel.h"

#include <limits.h>
#include <regex>
#include <set>

#include <boost/filesystem.hpp>
#include <boost/system/error_code.hpp>

#include "include/cubenet/log/logging.h"
#include "include/cubenet/network/socks5.h"
#include "include/cubenet/utils/utils.h"

using namespace boost;         // NOLINT
using namespace boost::asio;   // NOLINT

namespace cubenet {
#ifdef ENABLE_BABASSL
std::string SSLChannel::tls1_2_ciphers_ =
    "ECDHE-ECDSA-AES256-GCM-SHA384:ECDHE-RSA-AES256-GCM-SHA384:ECDHE-ECDSA-"
    "CHACHA20-POLY1305:ECDHE-RSA-CHACHA20-POLY1305:ECDHE-ECDSA-AES128-GCM-"
    "SHA256:ECDHE-RSA-AES128-GCM-SHA256";
std::string SSLChannel::tls1_3_ciphers_ =
    "TLS_SM4_GCM_SM3:TLS_SM4_CCM_SM3"
    ":TLS_AES_256_GCM_SHA384:TLS_AES_128_GCM_SHA256:TLS_CHACHA20_POLY1305_SHA256";
boost::asio::ssl::context::options SSLChannel::tls_ctx_options_ =
    boost::asio::ssl::context::default_workarounds | boost::asio::ssl::context::no_sslv2 |
    boost::asio::ssl::context::no_sslv3 | boost::asio::ssl::context::no_tlsv1 |
    boost::asio::ssl::context::no_tlsv1_1 | boost::asio::ssl::context::single_dh_use;
std::string SSLChannel::tls_kek_curves_ = "SM2:secp256k1:prime256v1:secp384r1:secp521r1:X25519:X448";

#else   // ENABLE_BABASSL
// for now we need to explicitely disable TLS 1.3 (which was introduced in OpenSSL 1.1.1) to make
// secp256k1 handshaking work. another option is to disable TLS 1.3 when building OpenSSL libraries.
// secp256k1 curve is not part of default curve list of OpenSSL TLS, we need this hack to make it
// work.
std::string SSLChannel::tls1_2_ciphers_ =
    "ECDHE-ECDSA-AES256-GCM-SHA384:ECDHE-RSA-AES256-GCM-SHA384:ECDHE-ECDSA-"
    "CHACHA20-POLY1305:ECDHE-RSA-CHACHA20-POLY1305:ECDHE-ECDSA-AES128-GCM-"
    "SHA256:ECDHE-RSA-AES128-GCM-SHA256";
std::string SSLChannel::tls1_3_ciphers_ = "";
boost::asio::ssl::context::options SSLChannel::tls_ctx_options_ =
    boost::asio::ssl::context::default_workarounds | SSL_OP_NO_TLSv1_3 |
    boost::asio::ssl::context::single_dh_use;
std::string SSLChannel::tls_kek_curves_ = "secp256k1:prime256v1:secp384r1:secp521r1:X25519:X448";
#endif  // ENABLE_BABASSL

SSLChannel::SSLChannel(Channel::Type type, const TcpEndpoint& endpoint,
                       const std::shared_ptr<SslSocket>& socket,
                       const ChannelOption& channel_option)
    : TCPChannel(type, endpoint, std::shared_ptr<ip::tcp::socket>(), channel_option),
      ssl_socket_(socket),
      ssl_handshaked_(false) {}

SSLChannel::SSLChannel(const std::string& domain, const std::shared_ptr<SslSocket>& socket,
                       const ChannelOption& channel_option)
    : TCPChannel(domain, std::shared_ptr<ip::tcp::socket>(), channel_option),
      ssl_socket_(socket),
      ssl_handshaked_(false) {}

SSLChannel::~SSLChannel() {
    // do nothing
    CUBE_LOG_DEBUG("ssl channel destruct: %ld, status: %u, channelid:%lu", ssl_socket_.use_count(),
              (uint32_t)GetStatus(), GetId());
}

bytes SSLChannel::GetPeerCertSerialNumber() {
    if (X509* cert = SSL_get_peer_certificate(ssl_socket_.get()->native_handle())) {
        ASN1_INTEGER* number = X509_get_serialNumber(cert);
        bytes serial_number;
        serial_number.resize(number->length);
        std::copy_n(number->data, number->length, serial_number.begin());
        X509_free(cert);
        return serial_number;
    }
    return bytes();
}

// Get key from a cert file, return string
bytes SSLChannel::GetPeerCertPubkey() {
    X509* cert = SSL_get_peer_certificate(ssl_socket_.get()->native_handle());
    if (!cert) {
        CUBE_LOG_ERROR("get cert pubkey failed, invalid cert");
        return bytes();
    }

    EVP_PKEY* key = NULL;
    key = X509_get_pubkey(cert);

    BIO* out = NULL;
    out = BIO_new(BIO_s_mem());
    PEM_write_bio_PUBKEY(out, key);

    std::string pubkey_str;
    for (;;) {
        char s[256];
        int l = BIO_read(out, s, sizeof(s));
        if (l <= 0) {
            break;
        }
        pubkey_str.append(s, l);
    }

    EVP_PKEY_free(key);
    BIO_free_all(out);

/*
    std::string pubkey;
    if (!pubkey_str.empty()) {
        std::size_t pos = pubkey_str.find("BEGIN PUBLIC KEY");
        if (pos != std::string::npos) {
            std::size_t pos1 = pubkey_str.find_first_of("---", pos);
            std::size_t pos2 = pubkey_str.find_first_not_of("-", pos1);
            std::size_t pos3 = pubkey_str.find_first_of("---", pos2);
            pubkey = pubkey_str.substr(pos2 + 1, pos3 - pos2 - 2);
        }
    }
    CUBE_LOG_INFO("get cert pubkey:%s", pubkey.c_str());
    std::cout << "pubkey_str:" << pubkey_str << std::endl;
    std::cout << "pubkey:" << pubkey << std::endl;
*/
    X509_free(cert);

    return {pubkey_str.begin(), pubkey_str.end()};
}

bool SSLChannel::InitSSLOptionForContext(const SSLOption& option, boost::asio::ssl::context* ctx) {
    try {
        ctx->load_verify_file(option.ca_cert_file_);
    } catch (const boost::system::system_error& error) {
        CUBE_LOG_ERROR("load_verify_file error %s", error.what());
        return false;
    }

    if (option.key_passwd_.size() > 0) {
        ctx->set_password_callback([option](std::size_t max_length,
                                            ssl::context::password_purpose purpose) -> std::string {
            return option.key_passwd_;
        });
    }
    try {
        ctx->use_certificate_chain_file(option.cert_file_);
    } catch (const boost::system::system_error& error) {
        CUBE_LOG_ERROR("use_certificate_chain_file error %s", error.what());
        return false;
    }

    try {
        ctx->use_private_key_file(option.key_file_, ssl::context::file_format::pem);
    } catch (const boost::system::system_error& error) {
        CUBE_LOG_ERROR("use_private_key_file error %s", error.what());
        return false;
    }

    if (!SSL_CTX_check_private_key(ctx->native_handle())) {
        CUBE_LOG_ERROR("SSL_CTX_check_private_key error ");
        return false;
    }

    return true;
}

bool SSLChannel::ReadCrlFile(std::string crl_file, std::set<std::string>& revoke_number) {
    try {
        if (crl_file.empty()
            || !boost::filesystem::exists(crl_file)) {  // file name is empty or file is not exist
            CUBE_LOG_WARN("The file %s is empty", crl_file.c_str());
        } else {
            BIO* bio = NULL;
            bio = BIO_new_file(crl_file.c_str(), "r");
            if (bio == NULL) {
                CUBE_LOG_ERROR("Bio for the file %s is null", crl_file.c_str());
                return false;
            }

            X509_CRL* m_crl = NULL;
            m_crl = PEM_read_bio_X509_CRL(bio, NULL, NULL, NULL);
            if (m_crl == NULL) {
                CUBE_LOG_ERROR("PEM_read_bio_X509_CRL for the file %s null", crl_file.c_str());
                BIO_free(bio);
                return false;
            }

            STACK_OF(X509_REVOKED) * rev;
            X509_REVOKED* r;
            rev = X509_CRL_get_REVOKED(m_crl);

            for (int k = 0; k < sk_X509_REVOKED_num(rev); ++k) {
                r = sk_X509_REVOKED_value(rev, k);
                const ASN1_INTEGER* number = X509_REVOKED_get0_serialNumber(r);
                bytes serial_number;
                serial_number.resize(number->length);
                memcpy(serial_number.data(), number->data, number->length);
                revoke_number.insert(toHex(serial_number));
            }

            if (m_crl != nullptr) {
                X509_CRL_free(m_crl);
                m_crl = nullptr;
            }

            if (bio != nullptr) {
                BIO_free(bio);
                bio = nullptr;
            }
        }
        return true;
    } catch (std::exception& e) {
        CUBE_LOG_ERROR("std exception in ReadCrlFile and the err is %s", e.what());
        return false;
    }
}

bool SSLChannel::VerifyCertCnPrefix(X509* cert, std::string cn_prefix) {
    X509_NAME* name = X509_get_subject_name(cert);
    if (!name) {
        CUBE_LOG_WARN("get client cert's subject failed");
        return false;
    }
    int i = -1;
    ASN1_STRING* common_name = 0;
    while ((i = X509_NAME_get_index_by_NID(name, NID_commonName, i)) >= 0) {
        X509_NAME_ENTRY* entry = X509_NAME_get_entry(name, i);
        common_name = X509_NAME_ENTRY_get_data(entry);
    }
    if (common_name && common_name->data && common_name->length) {
        const char* cn = reinterpret_cast<const char*>(common_name->data);
        if ((size_t)common_name->length < cn_prefix.size()) {
            CUBE_LOG_WARN("common name %s length is less than prefix %s length", common_name->data,
                     cn_prefix.c_str());
            return false;
        }
        for (size_t i = 0; i < cn_prefix.size(); i++) {
            if (*(cn + i) != cn_prefix[i]) {
                CUBE_LOG_WARN("common name %s not contains the prefix %s", common_name->data,
                         cn_prefix.c_str());
                return false;
            }
        }
        return true;
    } else {
        CUBE_LOG_WARN("get client cert's cn failed");
        return false;
    }
}

bool SSLChannel::VerifyCertSubjectRegex(X509* cert, std::string cn_regex, std::string ou_regex) {
    X509_NAME* name = X509_get_subject_name(cert);
    if (!name) {
        CUBE_LOG_WARN("get client cert's subject failed");
        return false;
    }
    int last_pos = -1;
    // check common namme
    ASN1_STRING* common_name = 0;
    while ((last_pos = X509_NAME_get_index_by_NID(name, NID_commonName, last_pos)) >= 0) {
        X509_NAME_ENTRY* entry = X509_NAME_get_entry(name, last_pos);
        common_name = X509_NAME_ENTRY_get_data(entry);
        break;
    }
    if (last_pos < 0) {
        CUBE_LOG_WARN("can not find common name in subject");
        return false;
    }
    if (common_name && common_name->data && common_name->length) {
        std::string cn(reinterpret_cast<const char*>(common_name->data), common_name->length);
        CUBE_LOG_DEBUG("current client cert's cn is %s, cn regex is %s", cn.c_str(), cn_regex.c_str());
        try {
            std::regex re(cn_regex);
            if (!std::regex_match(cn, re)) {
                CUBE_LOG_WARN("cert's cn regex match failed");
                return false;
            }
        } catch (const std::regex_error& error) {
            CUBE_LOG_WARN("regex_error : %s", error.what());
            return false;
        }
    } else {
        CUBE_LOG_WARN("get client cert's cn failed");
        return false;
    }
    // check ou
    last_pos = -1;  // reset pos
    ASN1_STRING* organization_unit_name = 0;
    while ((last_pos = X509_NAME_get_index_by_NID(name, NID_organizationalUnitName, last_pos)) >=
           0) {
        X509_NAME_ENTRY* entry = X509_NAME_get_entry(name, last_pos);
        organization_unit_name = X509_NAME_ENTRY_get_data(entry);
        break;
    }
    if (last_pos < 0) {
        CUBE_LOG_WARN("can not find organization unit name in subject");
        return false;
    }
    if (organization_unit_name && organization_unit_name->data && organization_unit_name->length) {
        std::string ou(reinterpret_cast<const char*>(organization_unit_name->data),
                       organization_unit_name->length);
        CUBE_LOG_DEBUG("current client cert's ou is %s, ou regex is %s", ou.c_str(), ou_regex.c_str());
        try {
            std::regex re(ou_regex);
            if (!std::regex_match(ou, re)) {
                CUBE_LOG_WARN("cert's ou regex match failed");
                return false;
            }
        } catch (const std::regex_error& error) {
            CUBE_LOG_WARN("regex error : %s", error.what());
            return false;
        }
    } else {
        CUBE_LOG_WARN("get client cert's ou failed");
        return false;
    }
    return true;
}

bool SSLChannel::InitSSLContext(const SSLOption& option, const CertVerifyOption& cert_option,
                                boost::asio::ssl::context* ctx, bool auth_client) {
    ctx->set_options(tls_ctx_options_);
    SSL_CTX_set1_curves_list(ctx->native_handle(), tls_kek_curves_.c_str());
    SSL_CTX_set_cipher_list(ctx->native_handle(), tls1_2_ciphers_.c_str());
    SSL_CTX_set_ciphersuites(ctx->native_handle(), tls1_3_ciphers_.c_str());

    if (auth_client) {
        ctx->set_verify_mode(ssl::context::verify_peer | ssl::context::verify_fail_if_no_peer_cert);
    } else {
        ctx->set_verify_mode(ssl::context::verify_none);
    }

    std::set<std::string> revoke_number;

    if (!ReadCrlFile(cert_option.crl_file_, revoke_number)) {
        CUBE_LOG_ERROR("Read crl file error");
        return false;
    }

    for (size_t i = 0; i < cert_option.serial_number_list_.size(); i++) {
        revoke_number.insert(cert_option.serial_number_list_[i]);
    }

    ctx->set_verify_callback(
        [cert_option, revoke_number](bool preverified, ssl::verify_context& context) -> bool {
            CUBE_LOG_INFO("cert verify callback: preverified:%u", preverified);
            // if pre verify failed, do not continue
            if (!preverified) {
                CUBE_LOG_WARN("cert verify callback: preverified false");
                // return preverified;
            }

            X509_STORE_CTX* store_ctx = context.native_handle();
            assert(store_ctx);

            int error = X509_STORE_CTX_get_error(store_ctx);
            int32_t depth = X509_STORE_CTX_get_error_depth(store_ctx);
            CUBE_LOG_INFO("cert verify callback: error:%d", error);

            if (cert_option.disable_tls_cert_) {
                if (error == X509_V_ERR_SELF_SIGNED_CERT_IN_CHAIN
                    || error == X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT
                    || error == X509_V_ERR_CERT_SIGNATURE_FAILURE) {
                    CUBE_LOG_INFO("cert verify callback: special cert:%d", error);
                    preverified = true;
                }
            }

            if (depth > 0) {
                preverified = true;  // only check the cert at the end of the chain
            }

            X509* cert = X509_STORE_CTX_get_current_cert(store_ctx);
            if (cert == nullptr) {
                return false;
            }

            ASN1_INTEGER* number = X509_get_serialNumber(cert);
            bytes serial_number;
            serial_number.resize(number->length);
            memcpy(serial_number.data(), number->data, number->length);
            if (revoke_number.find(toHex(serial_number)) != revoke_number.end()) {
                CUBE_LOG_ERROR("cert verify callback: The serial number %s is revoked cert number",
                          toHex(serial_number).c_str());
                return false;
            }

            if (cert_option.enable_cert_filter_) {
                if (cert_option.cert_filter_type_ == "cn_prefix") {
                    return VerifyCertCnPrefix(cert, cert_option.cert_cn_prefix_);
                } else if (cert_option.cert_filter_type_ == "subject_regex") {
                    return VerifyCertSubjectRegex(cert, cert_option.cert_cn_regex_,
                                                  cert_option.cert_ou_regex_);
                } else {
                    CUBE_LOG_WARN("cert verify callback: other cert filter type %s not support now",
                             cert_option.cert_filter_type_.c_str());
                    return false;
                }
            }

            return preverified;
        });

    static int sid_ctx = 1;
    if (!SSL_CTX_set_session_id_context(ctx->native_handle(), (const unsigned char*)&sid_ctx,
                                        sizeof(sid_ctx))) {
        CUBE_LOG_ERROR("SSL_CTX_set_session_id_context error");
        return false;
    }

    return InitSSLOptionForContext(option, ctx);
}

bool SSLChannel::UpdateVerifyCallback(boost::asio::ssl::context* ctx,
                                      std::set<std::string> revoke_number,
                                      const CertVerifyOption& cert_option) {
    ctx->set_verify_callback(
        [cert_option, revoke_number](bool preverified, ssl::verify_context& context) -> bool {
            CUBE_LOG_INFO("cert verify callback: preverified:%u", preverified);
            // if pre verify failed, do not continue
            if (!preverified) {
                CUBE_LOG_WARN("cert verify callback: preverified false");
                // return preverified;
            }

            X509_STORE_CTX* store_ctx = context.native_handle();
            assert(store_ctx);

            int error = X509_STORE_CTX_get_error(store_ctx);
            int32_t depth = X509_STORE_CTX_get_error_depth(store_ctx);
            CUBE_LOG_INFO("cert verify callback: error:%d", error);

            if (cert_option.disable_tls_cert_) {
                if (error == X509_V_ERR_SELF_SIGNED_CERT_IN_CHAIN
                    || error == X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT
                    || error == X509_V_ERR_CERT_SIGNATURE_FAILURE) {
                    CUBE_LOG_INFO("cert verify callback: special cert:%d", error);
                    preverified = true;
                }
            }

            if (depth > 0) {
                preverified = true;  // only check the cert at the end of the chain
            }

            X509* cert = X509_STORE_CTX_get_current_cert(store_ctx);
            if (cert == nullptr) {
                return false;
            }

            ASN1_INTEGER* number = X509_get_serialNumber(cert);
            bytes serial_number;
            serial_number.resize(number->length);
            memcpy(serial_number.data(), number->data, number->length);
            if (revoke_number.find(toHex(serial_number)) != revoke_number.end()) {
                CUBE_LOG_ERROR("cert verify callback: The serial number %s is revoked cert number",
                          toHex(serial_number).c_str());
                return false;
            }

            if (cert_option.enable_cert_filter_) {
                if (cert_option.cert_filter_type_ == "cn_prefix") {
                    return VerifyCertCnPrefix(cert, cert_option.cert_cn_prefix_);
                } else if (cert_option.cert_filter_type_ == "subject_regex") {
                    return VerifyCertSubjectRegex(cert, cert_option.cert_cn_regex_,
                                                  cert_option.cert_ou_regex_);
                } else {
                    CUBE_LOG_WARN("cert verify callback: other cert filter type %s not support now",
                             cert_option.cert_filter_type_.c_str());
                    return false;
                }
            }

            return preverified;
        });
    return true;
}

bool SSLChannel::InitClientSSLContext(const SSLOption& option, boost::asio::ssl::context* ctx) {
    ctx->set_options(tls_ctx_options_);
    SSL_CTX_set1_curves_list(ctx->native_handle(), tls_kek_curves_.c_str());
    SSL_CTX_set_cipher_list(ctx->native_handle(), tls1_2_ciphers_.c_str());
    SSL_CTX_set_ciphersuites(ctx->native_handle(), tls1_3_ciphers_.c_str());

    ctx->set_verify_mode(ssl::context::verify_peer | ssl::context::verify_fail_if_no_peer_cert);

    return InitSSLOptionForContext(option, ctx);
}

bool SSLChannel::ExportKeyMaterial(unsigned char* out, size_t olen, const char* label, size_t llen,
                                   const unsigned char* context, size_t contextlen,
                                   int use_context) {
    auto ssl = ssl_socket_->native_handle();
    if (SSL_export_keying_material(ssl, out, olen, label, llen, context, contextlen, use_context) !=
        1) {
        CUBE_LOG_WARN("ssl channel export key material failed");
        return false;
    }

    CUBE_LOG_INFO("ssl channel export key material success");
    return true;
}

int SSLChannel::Connect(Channel::ConnectHandler handler) {
    if (GetStatus() != Channel::Status::INIT) {
        return GetStatus() == Status::CONNECTED ? 0 : system::errc::io_error;
    }

    std::shared_ptr<Channel> self(shared_from_this());
    if (!GetIOContext().get_executor().running_in_this_thread()) {
        GetIOContext().post([self, this, handler]() { SSLChannel::Connect(handler); });
        return 0;
    }

    if (type() == Channel::Type::CLIENT) {
        if (IsProxyEnable()) {
            ConnectByProxy(handler);
            return 0;
        }
        ssl_socket_->next_layer().async_connect(
            remote_endpoint_, [handler, self, this](const system::error_code& error) {
                if (error) {
                    self->SetStatus(Channel::Status::ERROR);
                    handler(error, self);
                    return;
                }
                if (SetFdCloseOnExec(ssl_socket_->next_layer().native_handle()) == -1) {
                    CUBE_LOG_ERROR("set close on exec error");
                }
                ip::tcp::no_delay option(true);
                boost::system::error_code err_code;
                ssl_socket_->next_layer().set_option(option, err_code);
                auto ssl_chan = std::dynamic_pointer_cast<SSLChannel>(self);
                auto local_endpoint = ssl_socket_->next_layer().local_endpoint(err_code);
                if (err_code) {
                    self->SetStatus(Channel::Status::ERROR);
                    handler(err_code, self);
                    return;
                }
                auto remote_endpoint = ssl_socket_->next_layer().remote_endpoint(err_code);
                if (err_code) {
                    self->SetStatus(Channel::Status::ERROR);
                    handler(err_code, self);
                    return;
                }
                ssl_chan->SetLocalAddr(local_endpoint);
                ssl_chan->SetRemoteAddr(remote_endpoint);
                if (err_code) {
                    self->SetStatus(Channel::Status::ERROR);
                    handler(err_code, self);
                    return;
                }
                ssl_socket_->async_handshake(SslSocket::handshake_type::client,
                                             [self, this, handler](const system::error_code& err) {
                                                 if (err.value() > UCHAR_MAX) {
                                                     OutputSslError(err);
                                                 }
                                                 if (!err) {
                                                     ssl_handshaked_.store(true);
                                                 }
                                                 self->SetStatus(err);
                                                 handler(err, self);
                                             });
            });
    } else {
        ip::tcp::no_delay option(true);
        boost::system::error_code err_code;
        ssl_socket_->next_layer().set_option(option, err_code);
        if (err_code) {
            CUBE_LOG_WARN("ssl next layer set no_delay option failed: %s",
                     GetRemoteAddr().address().to_string().c_str());
            self->SetStatus(Channel::Status::ERROR);
            handler(err_code, self);
            return err_code.value();
        }
        auto ssl_chan = std::dynamic_pointer_cast<SSLChannel>(self);
        auto local_endpoint = ssl_socket_->next_layer().local_endpoint(err_code);
        if (err_code) {
            self->SetStatus(Channel::Status::ERROR);
            handler(err_code, self);
            return err_code.value();
        }
        auto remote_endpoint = ssl_socket_->next_layer().remote_endpoint(err_code);
        if (err_code) {
            self->SetStatus(Channel::Status::ERROR);
            handler(err_code, self);
            return err_code.value();
        }

        ssl_chan->SetLocalAddr(local_endpoint);
        ssl_chan->SetRemoteAddr(remote_endpoint);
        ssl_socket_->async_handshake(SslSocket::handshake_type::server,
                                     [self, this, handler](const system::error_code& error) {
                                         if (error.value() > UCHAR_MAX) {
                                             OutputSslError(error);
                                         }
                                         if (!error) {
                                             ssl_handshaked_.store(true);
                                         }
                                         self->SetStatus(error);
                                         handler(error, self);
                                     });
    }

    return 0;
}

void SSLChannel::OutputSslError(const system::error_code& err) {
    const int k_buf_size = 256;
    char buffer[k_buf_size];
    ERR_error_string_n(err.value(), buffer, k_buf_size - 1);
    buffer[k_buf_size - 1] = 0;
    CUBE_LOG_ERROR("ssl error %s", buffer);
}

void SSLChannel::Disconnect() {
    std::shared_ptr<Channel> self(shared_from_this());
    if (!GetIOContext().get_executor().running_in_this_thread()) {
        GetIOContext().post([self, this]() { SSLChannel::Disconnect(); });
        return;
    }
    CUBE_LOG_INFO("ssl channel disconnect:%p, uc:%ld, status:%u, channel:%p, channelid:%lu",
              fmt::ptr(ssl_socket_.get()), ssl_socket_.use_count(), (uint32_t)GetStatus(),
              fmt::ptr(this), GetId());

    if (CompareAndSetStatus(Channel::Status::DISCONNECTED)) {
        CUBE_LOG_ERROR("ask to disconnect while channel is under DISCONNECTED status.");
        return;
    }
    if (!ssl_handshaked_.load()) {
        try {
            ssl_socket_->next_layer().close();
            CUBE_LOG_DEBUG("ssl socket closed directly, channelid:%lu", GetId());
        } catch (const system::system_error& error) {
            CUBE_LOG_WARN("ssl socket close error(%d): %s", error.code().value(), error.what());
        }
        return;
    }

    try {
        std::shared_ptr<SslSocket> sock = ssl_socket_;
        auto channelid = GetId();
        ssl_socket_->async_shutdown([sock, channelid](const system::error_code& error) {
            CUBE_LOG_DEBUG("ssl stream async_shutdown callback: uc:%ld, channelid:%lu", sock.use_count(),
                      channelid);
            if (error) {
                try {
                    CUBE_LOG_WARN("stream:%p channelid:%lu async_shutdown error %d, msg:%s",
                             fmt::ptr(sock.get()), channelid, error.value(), error.message().c_str());
                } catch (std::exception& e) {
                    CUBE_LOG_WARN("stream:%p channelid:%lu async_shutdown error %d, msg:",
                             fmt::ptr(sock.get()), channelid, error.value());
                }
            }
            try {
                sock->next_layer().close();
            } catch (const system::system_error& error) {
                CUBE_LOG_WARN("ssl socket close error(%d): %s", error.code().value(), error.what());
            }
        });

        std::shared_ptr<char> buf(new char('\n'));
        ssl_socket_->async_write_some(const_buffer(buf.get(), 1),
                                      [buf, sock, channelid](const system::error_code& ec, size_t) {
                                          CUBE_LOG_DEBUG(
                                              "ssl stream close socket(%p), (use count=%ld, "
                                              "channelid:%lu, with async write: %d %s",
                                              static_cast<void*>(sock.get()), sock.use_count(),
                                              channelid, ec.value(), ec.message().c_str());
                                          (void)buf;
                                          try {
                                              sock->next_layer().close();
                                          } catch (const system::system_error& error) {
                                              CUBE_LOG_WARN("ssl socket close error(%d): %s",
                                                       error.code().value(), error.what());
                                          }
                                      });
    } catch (std::exception& error) {
        CUBE_LOG_INFO("exception occured when ssl channel disconnect:%p, uc:%ld, status:%u, channel:%p, channelid:%lu, exception:%s",
                fmt::ptr(ssl_socket_.get()), ssl_socket_.use_count(), (uint32_t)GetStatus(),
                fmt::ptr(this), GetId(), error.what());
    }
}

void SSLChannel::AsyncWaitError(Channel::WaitHandler handler) {
    if (GetStatus() != Channel::Status::CONNECTED) {
        handler(system::error_code(GetStatus() == Channel::Status::ERROR
                                       ? system::errc::io_error
                                       : system::errc::not_connected,
                                   system::system_category()));
        return;
    }

    if (!GetIOContext().get_executor().running_in_this_thread()) {
        std::shared_ptr<Channel> self(shared_from_this());
        GetIOContext().post([self, this, handler]() {
            ssl_socket_->next_layer().async_wait(ip::tcp::socket::wait_error, handler);
        });
        return;
    }
    ssl_socket_->next_layer().async_wait(ip::tcp::socket::wait_error, handler);
}

boost::asio::io_context& SSLChannel::GetIOContext() {
    return static_cast<boost::asio::io_context&>(ssl_socket_->get_executor().context());
}

bool SSLChannel::RunninginExecutorThread() {
    return GetIOContext().get_executor().running_in_this_thread();
}

void SSLChannel::Post(VoidFunctor func) {
    GetIOContext().post(func);
}

void SSLChannel::ReadSome(const mutable_buffer& buf, TCPChannel::ReadSomeHandler h) {
    if (GetStatus() == Channel::Status::DISCONNECTED) {
        return;
    }
    ssl_socket_->async_read_some(buf, h);
}

void SSLChannel::WriteSome(const boost::asio::const_buffer& buf, TCPChannel::WriteSomeHandler h) {
    if (GetStatus() == Channel::Status::DISCONNECTED) {
        return;
    }
    ssl_socket_->async_write_some(buf, h);
}

void SSLChannel::ConnectByProxy(Channel::ConnectHandler handler) {
    /*
    CUBE_LOG_DEBUG("connect by proxy, ip : %s, port : %d", GetProxyIp().c_str(), GetProxyPort());
    ip::tcp::endpoint ep(ip::address::from_string(GetProxyIp()), GetProxyPort());
    auto self(shared_from_this());
    ssl_socket_->next_layer().async_connect(ep, [handler, self,
                                                 this](const system::error_code& error) {
        if (error) {
            CUBE_LOG_ERROR("connect proxy server failed");
            handler(error, self);
            return;
        }
        std::shared_ptr<Socks5Handshake> hs(new Socks5Handshake());
        std::shared_ptr<bytes> hs_buf(new bytes);
        hs->ToBytes(*hs_buf);
        boost::asio::async_write(
            ssl_socket_->next_layer(), boost::asio::buffer(*hs_buf),
            [handler, self, this, hs_buf](const system::error_code& error,
                                          size_t bytes_transfered) {
                if (error) {
                    CUBE_LOG_ERROR("send socks5 handshake req failed, err %d, err msg %s", error.value(),
                              error.message().c_str());
                    handler(error, self);
                    return;
                }
                CUBE_LOG_DEBUG("bytes transfer size %d, hs : %s", bytes_transfered,
                          toHex(*hs_buf).c_str());
                std::shared_ptr<bytes> hs_resp(new bytes);
                hs_resp->resize(2);
                boost::asio::async_read(
                    ssl_socket_->next_layer(), boost::asio::buffer(*hs_resp),
                    [handler, self, this, hs_resp](const system::error_code& error,
                                                   size_t bytes_transfered) {
                        if (error) {
                            CUBE_LOG_ERROR("recv socks5 handshake resp failed, err %d, err msg %s",
                                      error.value(), error.message().c_str());
                            handler(error, self);
                            return;
                        }
                        CUBE_LOG_DEBUG("bytes transfer size %d, bytes %s", bytes_transfered,
                                  toHex(*hs_resp).c_str());
                        std::shared_ptr<Socks5Request> request(new Socks5Request(GetRemoteAddr()));
                        CUBE_LOG_DEBUG("send socks request, ip %s, port %d",
                                  GetRemoteAddr().address().to_string().c_str(),
                                  GetRemoteAddr().port());
                        std::shared_ptr<bytes> req_buf(new bytes);
                        request->ToBytes(*req_buf);
                        boost::asio::async_write(
                            ssl_socket_->next_layer(), boost::asio::buffer(*req_buf),
                            [handler, self, this, req_buf](const system::error_code& error,
                                                           size_t bytes_transfered) {
                                if (error) {
                                    CUBE_LOG_ERROR("send request failed, err %d, err msg %s",
                                              error.value(), error.message().c_str());
                                    handler(error, self);
                                    return;
                                }
                                CUBE_LOG_DEBUG("bytes transfer size %d, request : %s", bytes_transfered,
                                          toHex(*req_buf).c_str());
                                std::shared_ptr<bytes> resp_buf(new bytes);
                                resp_buf->resize(1024);
                                boost::asio::async_read(
                                    ssl_socket_->next_layer(), boost::asio::buffer(*resp_buf),
                                    boost::asio::transfer_at_least(10),
                                    [handler, self, this, resp_buf](const system::error_code& error,
                                                                    size_t bytes_transfered) {
                                        if (error) {
                                            CUBE_LOG_ERROR("recv response failed, err %d, err msg %s",
                                                      error.value(), error.message().c_str());
                                            handler(error, self);
                                            return;
                                        }
                                        CUBE_LOG_DEBUG("bytes transfer size %d, bytes %s",
                                                  bytes_transfered, toHex(*resp_buf).c_str());
                                        resp_buf->resize(bytes_transfered);
                                        std::shared_ptr<Socks5Response> resp(new Socks5Response());
                                        if (!resp->FromBytes(*resp_buf)) {
                                            CUBE_LOG_WARN("parse socks5 response failed");
                                            handler(system::error_code(system::errc::io_error,
                                                                       system::system_category()),
                                                    self);
                                            return;
                                        } else if (resp->GetReply() != 0x00) {
                                            CUBE_LOG_WARN("socks5 connect failed");
                                            handler(system::error_code(system::errc::not_connected,
                                                                       system::system_category()),
                                                    self);
                                            return;
                                        }
                                        ssl_socket_->async_handshake(
                                            SslSocket::handshake_type::client,
                                            [self, handler, this](const system::error_code& err) {
                                                if (err.value() > UCHAR_MAX) {
                                                    OutputSslError(err);
                                                }
                                                if (!err) {
                                                    ssl_handshaked_.store(true);
                                                }
                                                self->SetStatus(err);
                                                handler(err, self);
                                            });
                                    });
                            });
                    });
            });
    });
    */
}

}  // namespace cubenet
