// ===========================================================================
//  Session.cpp  —  Egy kliens kapcsolat kiszolgálása (opcionális TLS-sel)
// ===========================================================================
#include "Session.h"
#include "Database.h"
#include "User.h"
#include "Protocol.h"
#include "TlsContext.h"

#include <openssl/ssl.h>
#include <openssl/err.h>

#include <iostream>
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

Session::Session(int clientSocket, const std::string& dbPath, TlsContext* tlsCtx)
    : sock_(clientSocket), dbPath_(dbPath), tlsCtx_(tlsCtx) {}

std::string Session::readRequest() {
    // Egyetlen sort olvasunk a socketről (parancsonként egy sor).
    // TLS esetén az SSL_read TLS rekordokkal dolgozik, de byte-onként is
    // hívható; a pufferelést az OpenSSL belsejében kezeli.
    std::string line;
    char c;
    int n;
    while (true) {
        if (tlsActive_) {
            n = SSL_read(static_cast<SSL*>(ssl_), &c, 1);
            // SSL_read visszatérés: >0 byte, 0 tiszta shutdown, <0 hiba.
            // A hiba/WantReadable-t a hívó kezeli lentebb.
            if (n <= 0) {
                int err = SSL_get_error(static_cast<SSL*>(ssl_), n);
                if (err == SSL_ERROR_ZERO_RETURN) {
                    // Tiszta TLS lezárás.
                    return line.empty() ? std::string() : line;
                }
                // Ha SSL_ERROR_WANT_READ/WRITE, újrapróbálkozunk (blokkoló
                // socketnél ez általában nem fordul elő, de biztonságos).
                if (err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE) {
                    continue;
                }
                // Egyéb hiba: a kapcsolatot lezárjuk.
                if (line.empty()) return std::string();
                return line;
            }
        } else {
            n = (int)socket_read(sock_, &c, 1);
            if (n <= 0) {
                if (line.empty()) return std::string();
                return line;
            }
        }
        if (c == '\n') break;       // sor vége
        if (c == '\r') continue;    // CR elnyelése (CRLF támogatás)
        line.push_back(c);
    }
    return line;
}

bool Session::sendLine(const std::string& line) {
    std::string out = line;
    if (out.empty() || out.back() != '\n') out.push_back('\n');
    const char* p = out.data();
    size_t remaining = out.size();
    while (remaining > 0) {
        int sent;
        if (tlsActive_) {
            sent = SSL_write(static_cast<SSL*>(ssl_), p, (int)remaining);
            if (sent <= 0) {
                int err = SSL_get_error(static_cast<SSL*>(ssl_), sent);
                if (err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE) {
                    continue; // újrapróbálkozás
                }
                return false;
            }
        } else {
            sent = (int)socket_write(sock_, p, remaining);
            if (sent <= 0) return false;
        }
        p += sent;
        remaining -= (size_t)sent;
    }
    return true;
}

bool Session::run() {
    // Saját adatbázis-kapcsolat ezen a szálon (szálbiztos elkülönítés).
    Database db(dbPath_);
    UserRepository users(db);

    // Ha TLS-t kértek, akkor az első lépés a handshake. Ha ez sikertelen,
    // a kapcsolatot azonnal lezárjuk.
    if (tlsCtx_ && tlsCtx_->isValid()) {
        ssl_ = tlsCtx_->createSsl(sock_);
        if (!ssl_) {
            std::cerr << "SSL létrehozás sikertelen a sockethez\n";
            return false;
        }
        std::string err;
        if (!tlsCtx_->acceptHandshake(static_cast<SSL*>(ssl_), err)) {
            std::cerr << "TLS handshake sikertelen: " << err << "\n";
            TlsContext::closeSsl(static_cast<SSL*>(ssl_));
            ssl_ = nullptr;
            return false;
        }
        tlsActive_ = true;
        std::cout << "TLS handshake sikeres (cipher: "
                  << SSL_get_cipher_name(static_cast<SSL*>(ssl_)) << ")\n";
    }

    bool cleanExit = false;
    bool sentWelcome = false;

    auto shutdownTls = [&]() {
        if (tlsActive_ && ssl_) {
            TlsContext::closeSsl(static_cast<SSL*>(ssl_));
            ssl_ = nullptr;
            tlsActive_ = false;
        }
    };

    // Üdvözlés (a Session itt is kiküldi, hogy a protokoll azonos maradjon).
    if (sendLine(Protocol::ok("tcp-server ready. Commands: REGISTER LOGIN GET LIST UPDATE DELETE PING QUIT"))) {
        sentWelcome = true;
    } else {
        shutdownTls();
        return false;
    }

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

    shutdownTls();
    (void)sentWelcome;
    return cleanExit;
}
