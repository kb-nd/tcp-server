#pragma once
// ===========================================================================
//  Session.h  —  Egyetlen kliens kapcsolat kezelése (egy szálban)
// ===========================================================================
#include <string>

class Session {
public:
    // A socket leírót a hívó nyitja/zárja. A session a saját adatbázis
    // kapcsolatát a megadott útvonalon nyitja meg (szálbiztos elkülönítés).
    Session(int clientSocket, const std::string& dbPath);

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
};
