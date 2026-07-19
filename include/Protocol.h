#pragma once
// ===========================================================================
//  Protocol.h  —  Egyszerű szöveges kérés/válasz protokoll a TCP kapcsolaton
// ---------------------------------------------------------------------------
//  Formátum (soronként, LF lezárással):
//      COMMAND param1 param2 ...
//      (opcionális további sorok, pl. jelszó)
//  A kliens egy üres sort (vagy "\n") küld a kérés lezárására.
//
//  Támogatott parancsok:
//      REGISTER <name> <email> <role> <password>
//      LOGIN    <email> <password>
//      GET      <id>
//      LIST
//      UPDATE   <id> <name> <email> <role> <password>
//      DELETE   <id>
//      PING
//      QUIT
//
//  Válasz: minden sor "OK" vagy "ERR <üzenet>" előtaggal, majd az adat.
// ===========================================================================
#include <string>
#include <vector>

namespace Protocol {

// Egy bejövő parancs felbontva tokenekre (az első a parancs neve).
struct Request {
    std::string command;
    std::vector<std::string> args;
};

// Válasz összeállítása
std::string ok(const std::string& payload = "");
std::string err(const std::string& message);

// Egy nyers, LF-fel lezárt blokk értelmezése kérésre.
Request parse(const std::string& raw);

// Segéd: argumentumok számának ellenőrzése
bool expectArgs(const Request& req, size_t count, std::string& outError);

} // namespace Protocol
