// ===========================================================================
//  Session.cpp  —  Egy kliens kapcsolat kiszolgálása
// ===========================================================================
#include "Session.h"
#include "Database.h"
#include "User.h"
#include "Protocol.h"

#include <stdexcept>
#include <string>
#include <sstream>
#include <cctype>

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    using ssize_t = int;
    static ssize_t socket_read(int s, char* buf, size_t n) {
        return recv(s, buf, (int)n, 0);
    }
    static ssize_t socket_write(int s, const char* buf, size_t n) {
        return send(s, buf, (int)n, 0);
    }
#else
    #include <unistd.h>
    #include <sys/socket.h>
    #include <arpa/inet.h>
    #include <netinet/in.h>
    static ssize_t socket_read(int s, char* buf, size_t n) {
        return read(s, buf, n);
    }
    static ssize_t socket_write(int s, const char* buf, size_t n) {
        return write(s, buf, n);
    }
#endif

Session::Session(int clientSocket, const std::string& dbPath)
    : sock_(clientSocket), dbPath_(dbPath) {}

std::string Session::readRequest() {
    // Egyetlen sort olvasunk a socketről (parancsonként egy sor).
    std::string line;
    char c;
    ssize_t n;
    while ((n = socket_read(sock_, &c, 1)) == 1) {
        if (c == '\n') break;       // sor vége
        if (c == '\r') continue;    // CR elnyelése (CRLF támogatás)
        line.push_back(c);
    }
    if (n <= 0 && line.empty()) return ""; // kliens bontotta / hiba
    return line;
}

bool Session::sendLine(const std::string& line) {
    std::string out = line;
    if (out.empty() || out.back() != '\n') out.push_back('\n');
    const char* p = out.data();
    size_t remaining = out.size();
    while (remaining > 0) {
        ssize_t sent = socket_write(sock_, p, remaining);
        if (sent <= 0) return false;
        p += sent;
        remaining -= (size_t)sent;
    }
    return true;
}

bool Session::run() {
    // Saját adatbázis-kapcsolat ezen a szálon (szálbiztos elkülönítés).
    Database db(dbPath_);
    UserRepository users(db);

    bool cleanExit = false;

    // Üdvözlés
    sendLine(Protocol::ok("tcp-server ready. Commands: REGISTER LOGIN GET LIST UPDATE DELETE PING QUIT"));

    while (true) {
        std::string raw = readRequest();
        if (raw.empty()) break; // kliens bontotta a kapcsolatot

        Protocol::Request req = Protocol::parse(raw);
        if (req.command.empty()) {
            sendLine(Protocol::err("üres parancs"));
            continue;
        }

        std::string cmd = req.command;
        for (auto& ch : cmd) ch = static_cast<char>(toupper((unsigned char)ch));

        std::string errMsg;
        try {
            if (cmd == "PING") {
                sendLine(Protocol::ok("PONG"));
            }
            else if (cmd == "REGISTER") {
                if (!Protocol::expectArgs(req, 4, errMsg)) { sendLine(Protocol::err(errMsg)); continue; }
                // args: name email role password
                auto id = users.insert(req.args[0], req.args[1], req.args[2], req.args[3]);
                if (!id) sendLine(Protocol::err("email már foglalt"));
                else sendLine(Protocol::ok("id=" + std::to_string(*id)));
            }
            else if (cmd == "LOGIN") {
                if (!Protocol::expectArgs(req, 2, errMsg)) { sendLine(Protocol::err(errMsg)); continue; }
                auto u = users.authenticate(req.args[0], req.args[1]);
                if (!u) sendLine(Protocol::err("hibás email vagy jelszó"));
                else sendLine(Protocol::ok("id=" + std::to_string(u->id) + " name=" + u->name + " role=" + u->role));
            }
            else if (cmd == "GET") {
                if (!Protocol::expectArgs(req, 1, errMsg)) { sendLine(Protocol::err(errMsg)); continue; }
                long long id = std::stoll(req.args[0]);
                auto u = users.getById(id);
                if (!u) sendLine(Protocol::err("nem található"));
                else {
                    std::ostringstream oss;
                    oss << "id=" << u->id << " name=" << u->name << " email=" << u->email
                        << " role=" << u->role << " created_at=" << u->created_at;
                    sendLine(Protocol::ok(oss.str()));
                }
            }
            else if (cmd == "LIST") {
                auto all = users.getAll();
                std::ostringstream oss;
                oss << "count=" << all.size();
                sendLine(Protocol::ok(oss.str()));
                for (const auto& u : all) {
                    std::ostringstream l;
                    l << "USER id=" << u.id << " name=" << u.name << " email=" << u.email
                      << " role=" << u.role << " created_at=" << u.created_at;
                    sendLine(l.str());
                }
            }
            else if (cmd == "UPDATE") {
                if (!Protocol::expectArgs(req, 5, errMsg)) { sendLine(Protocol::err(errMsg)); continue; }
                long long id = std::stoll(req.args[0]);
                // A "-" jel azt jelenti: ne változtassa a mezőt (üres érték).
                auto norm = [](std::string& s) { if (s == "-") s.clear(); };
                norm(req.args[1]); norm(req.args[2]); norm(req.args[3]); norm(req.args[4]);
                bool ok = users.update(id, req.args[1], req.args[2], req.args[3], req.args[4]);
                sendLine(ok ? Protocol::ok("frissítve") : Protocol::err("nem sikerült"));
            }
            else if (cmd == "DELETE") {
                if (!Protocol::expectArgs(req, 1, errMsg)) { sendLine(Protocol::err(errMsg)); continue; }
                long long id = std::stoll(req.args[0]);
                bool ok = users.remove(id);
                sendLine(ok ? Protocol::ok("törölve") : Protocol::err("nem található"));
            }
            else if (cmd == "QUIT") {
                sendLine(Protocol::ok("viszlát"));
                cleanExit = true;
                break;
            }
            else {
                sendLine(Protocol::err("ismeretlen parancs: " + req.command));
            }
        } catch (const std::exception& e) {
            sendLine(Protocol::err(std::string("belső hiba: ") + e.what()));
        }
    }

    return cleanExit;
}
