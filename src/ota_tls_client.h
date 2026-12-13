#pragma once
#include <WiFiClientSecure.h>
#include <mbedtls/x509.h>

// Arduino frees the SSL context before connect() returns a certificate error.
// Retain the public verification diagnostics before that cleanup, without
// changing the required certificate verification or accepting failed TLS.
class OtaTlsClient : public WiFiClientSecure {
public:
    uint32_t verifyFlags = 0;
    char peerSubject[96] = {};
    char peerIssuer[96] = {};

    void stop() override {
        if (_lastError == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED && sslclient) {
            const auto& context = sslclient->ssl_ctx;
            uint32_t flags = mbedtls_ssl_get_verify_result(&context);
            if (flags == uint32_t(-1) && context.session_negotiate) {
                flags = context.session_negotiate->verify_result;
            }
            if (flags != uint32_t(-1)) verifyFlags |= flags;
            const mbedtls_x509_crt* peer = mbedtls_ssl_get_peer_cert(&context);
#if defined(MBEDTLS_SSL_KEEP_PEER_CERTIFICATE)
            if (!peer && context.session_negotiate) peer = context.session_negotiate->peer_cert;
#endif
            if (peer) {
                mbedtls_x509_dn_gets(peerSubject, sizeof(peerSubject), &peer->subject);
                mbedtls_x509_dn_gets(peerIssuer, sizeof(peerIssuer), &peer->issuer);
            }
        }
        WiFiClientSecure::stop();
    }
};
