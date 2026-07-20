#pragma once
// ===========================================================================
//  TlsContext.h  —  OpenSSL-alapú TLS szerver kontextus (RAII wrapper)
// ---------------------------------------------------------------------------
//  A modul célja, hogy a Session és a main.cpp mentesüljön az OpenSSL
//  részletektől: a TlsContext példány a teljes szerverfolyamatban egyszer
//  jön létre, és minden bejövő kapcsolathoz készít egy SSL* kezelőt.
// ===========================================================================
#include <string>

// Az OpenSSL include-okhoz nem szükséges a típusokat előre látnunk; csak
// előre deklaráljuk a struktúrát, hogy a header ne szennyezze a globális
// névteret az openssl/ssl.h-val.
struct ssl_ctx_st;
typedef struct ssl_ctx_st SSL_CTX;
struct ssl_st;
typedef struct ssl_st SSL;

class TlsContext {
public:
    TlsContext();
    ~TlsContext();

    TlsContext(const TlsContext&) = delete;
    TlsContext& operator=(const TlsContext&) = delete;

    // Inicializálja a globális OpenSSL könyvtárat (csak egyszer hívandó).
    // OpenSSL 1.1+ esetén ez a függvény lényegében no-op, de a visszafelé
    // kompatibilitás és az explicit szándék miatt megtartjuk.
    static bool globalInit();

    // Tanúsítvány és kulcs betöltése PEM fájlból. A minimális TLS verziót
    // 1.2-re állítja, és kikapcsolja a nem biztonságos protokollokat.
    // Siker esetén true, hiba esetén a hibaüzenet outError-ba kerül.
    bool loadCertificate(const std::string& certPath,
                         const std::string& keyPath,
                         std::string& outError);

    // Létrehoz egy új SSL kezelőt egy frissen acceptált sockethez.
    // A hívónak a visszaadott SSL* mutatót SSL_free()-vel kell felszabadítania.
    // Hiba esetén nullptr-t ad vissza.
    SSL* createSsl(int clientSocket) const;

    // SSL handshake végrehajtása szerver oldalon. true siker esetén.
    bool acceptHandshake(SSL* ssl, std::string& outError) const;

    // SSL* biztonságos lezárása + erőforrás felszabadítása.
    static void closeSsl(SSL* ssl);

    // Igaz, ha a kontextus sikeresen inicializálva lett (van betöltött cert).
    bool isValid() const { return ctx_ != nullptr; }

private:
    SSL_CTX* ctx_ = nullptr;
};
