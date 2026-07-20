// ===========================================================================
//  TlsContext.cpp  —  OpenSSL szerver oldali TLS kontextus
// ===========================================================================
#include "TlsContext.h"

#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/opensslv.h>

#include <iostream>

TlsContext::TlsContext() = default;

TlsContext::~TlsContext() {
    if (ctx_) {
        SSL_CTX_free(ctx_);
        ctx_ = nullptr;
    }
}

bool TlsContext::globalInit() {
    // OpenSSL 1.1.0+ esetén az OPENSSL_init_ssl automatikusan gondoskodik
    // a library és az algoritmus táblák inicializálásáról. A 0. visszatérési
    // érték a sikert jelenti (OpenSSL konvenció).
    return OPENSSL_init_ssl(OPENSSL_INIT_LOAD_CONFIG,
                            nullptr) == 1;
}

namespace {
std::string getOpenSslError() {
    unsigned long e = ERR_get_error();
    if (e == 0) return "ismeretlen OpenSSL hiba";
    char buf[256];
    ERR_error_string_n(e, buf, sizeof(buf));
    return buf;
}
} // namespace

bool TlsContext::loadCertificate(const std::string& certPath,
                                 const std::string& keyPath,
                                 std::string& outError) {
    // TLS szerver metódus, kompatibilis kliens és szerver oldali módszerekkel.
    const SSL_METHOD* method = TLS_server_method();
    ctx_ = SSL_CTX_new(method);
    if (!ctx_) {
        outError = "SSL_CTX_new sikertelen: " + getOpenSslError();
        return false;
    }

    // Minimális TLS verzió: 1.2. A régebbi protokollokat (SSLv3, TLS 1.0/1.1)
    // ezzel együtt letiltjuk. Az 1.2+ értékek az OpenSSL 1.1.0+ verziótól
    // érhetők el; a header védelme miatt a nyers számot használjuk fallback
    // nélkül, mert a project OpenSSL 1.1+ könyvtárat követel meg.
#if defined(SSL_CTX_set_min_proto_version)
    if (SSL_CTX_set_min_proto_version(ctx_, TLS1_2_VERSION) != 1) {
        outError = "SSL_CTX_set_min_proto_version sikertelen: " + getOpenSslError();
        SSL_CTX_free(ctx_);
        ctx_ = nullptr;
        return false;
    }
#endif

    // Tanúsítvány betöltése (PEM formátumban).
    if (SSL_CTX_use_certificate_file(ctx_, certPath.c_str(), SSL_FILETYPE_PEM) != 1) {
        outError = "Tanúsítvány betöltése sikertelen (" + certPath + "): " + getOpenSslError();
        SSL_CTX_free(ctx_);
        ctx_ = nullptr;
        return false;
    }

    // Privát kulcs betöltése.
    if (SSL_CTX_use_PrivateKey_file(ctx_, keyPath.c_str(), SSL_FILETYPE_PEM) != 1) {
        outError = "Privát kulcs betöltése sikertelen (" + keyPath + "): " + getOpenSslError();
        SSL_CTX_free(ctx_);
        ctx_ = nullptr;
        return false;
    }

    // Ellenőrizzük, hogy a kulcs valóban illik-e a tanúsítványhoz.
    if (SSL_CTX_check_private_key(ctx_) != 1) {
        outError = "A privát kulcs nem illik a tanúsítványhoz: " + getOpenSslError();
        SSL_CTX_free(ctx_);
        ctx_ = nullptr;
        return false;
    }

    // Erős cipher listák kikényszerítése: az alapértelmezett TLS 1.2 cipher
    // lista az OpenSSL 3.x-ben már biztonságos, de a TLS 1.3 esetén ez a
    // beállítás hatástalan, mivel ott az OpenSSL mindig biztonságos listát
    // használ.
    if (SSL_CTX_set_cipher_list(ctx_, "DEFAULT:!aNULL:!eNULL:!EXPORT:!DES:!RC4:!MD5:!PSK:!SRP") != 1) {
        outError = "SSL_CTX_set_cipher_list sikertelen: " + getOpenSslError();
        SSL_CTX_free(ctx_);
        ctx_ = nullptr;
        return false;
    }

    return true;
}

SSL* TlsContext::createSsl(int clientSocket) const {
    if (!ctx_) return nullptr;
    SSL* ssl = SSL_new(ctx_);
    if (!ssl) return nullptr;
    if (SSL_set_fd(ssl, clientSocket) != 1) {
        SSL_free(ssl);
        return nullptr;
    }
    // Szerver mód.
    SSL_set_accept_state(ssl);
    return ssl;
}

bool TlsContext::acceptHandshake(SSL* ssl, std::string& outError) const {
    if (!ssl) {
        outError = "nincs SSL kezelő";
        return false;
    }
    int r = SSL_accept(ssl);
    if (r != 1) {
        long err = SSL_get_error(ssl, r);
        // A leggyakoribb ok: a kliens nem TLS-sel csatlakozott, vagy
        // nem megbízható a tanúsítvány. Ilyenkor a socketet le kell zárni.
        outError = "SSL handshake sikertelen (err=" + std::to_string(err) +
                   "): " + getOpenSslError();
        return false;
    }
    return true;
}

void TlsContext::closeSsl(SSL* ssl) {
    if (!ssl) return;
    // Az SSL_shutdown kétirányú lezárást próbál; a visszatérési értéket
    // szándékosan ignoráljuk, mert a hívó amúgy is zárja a socketet.
    SSL_shutdown(ssl);
    SSL_free(ssl);
}
