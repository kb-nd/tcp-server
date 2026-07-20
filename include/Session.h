#pragma once
// ===========================================================================
//  Session.h  —  Egyetlen kliens kapcsolat kezelése (egy szálban)
// ---------------------------------------------------------------------------
//  A Session a bejövő socket fölött fut, és opcionálisan TLS-sel is tud
//  kommunikálni. Ha a tlsCtx nullptr, akkor plain TCP-n olvashat/írhat.
// ===========================================================================
#include <string>

// Előre deklaráció, hogy a header ne húzza be az OpenSSL-t.
class TlsContext;

class Session {
public:
    // A socket leírót a hívó nyitja/zárja. A session a saját adatbázis
    // kapcsolatát a megadott útvonalon nyitja meg (szálbiztos elkülönítés).
    // Ha a tlsCtx nem nullptr, akkor a session a kapott socketen egy
    // SSL handshake-et hajt végre, és minden olvasás/írás TLS-en megy át.
    Session(int clientSocket, const std::string& dbPath, TlsContext* tlsCtx = nullptr);

    // Főciklus: olvas kéréseket, válaszol, amíg a kliens le nem lép.
    // Visszatérés: true, ha tisztán (QUIT) zártuk, false hiba/lecsatlakozás esetén.
    bool run();

private:
    // Egy teljes sor beolvasása a socketről (LF lezárásig, CRLF támogatott).
    // Üres stringgel tér vissza, ha a kliens bontotta a kapcsolatot.
    std::string readRequest();

    // Egy string kiírása a socketre (LF lezárással).
    bool sendLine(const std::string& line);

    int sock_;
    std::string dbPath_;
    TlsContext* tlsCtx_ = nullptr;
    void* ssl_ = nullptr; // SSL* (void* hogy a header ne függjön az OpenSSL-től)
    bool tlsActive_ = false;
};
