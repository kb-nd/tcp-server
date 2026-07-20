// ===========================================================================
//  main.cpp  —  TCP szerver indítása (C++17, platformfüggetlen socketekkel)
// ---------------------------------------------------------------------------
//  Opcionális TLS támogatás: --ssl-cert <fájl> --ssl-key <fájl> kapcsolókkal.
//  Ha mindkettő meg van adva, a szerver TLS 1.2+ felett fogad kapcsolatokat.
// ===========================================================================
#include "Database.h"
#include "User.h"
#include "Session.h"
#include "TlsContext.h"
#include "ThreadPool.h"

#include <iostream>
#include <string>


// Szálak száma a ThreadPool-ban. A hardverhez igazítható, de 8 szál általában jó kiindulópont.
constexpr int MAX_THREADS = 8;


#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    using socket_t = SOCKET;
    static const socket_t INVALID_SOCKET_VAL = INVALID_SOCKET;
    static void socket_close(socket_t s) { closesocket(s); }
    static int socket_errno() { return WSAGetLastError(); }
#else
    #include <unistd.h>
    #include <sys/socket.h>
    #include <arpa/inet.h>
    #include <netinet/in.h>
    #include <cerrno>
    using socket_t = int;
    static const socket_t INVALID_SOCKET_VAL = -1;
    static void socket_close(socket_t s) { close(s); }
    static int socket_errno() { return errno; }
#endif

static bool initSockets() {
#ifdef _WIN32
    WSADATA wsa;
    return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
#else
    return true;
#endif
}

static void cleanupSockets() {
#ifdef _WIN32
    WSACleanup();
#endif
}

static void printUsage(const char* prog) {
    std::cout << "Hasznalat: " << prog << " [PORT] [ADATBAZIS_UTVONAL]\n"
              << "  PORT                 - TCP port (alapertelmezett: 8080)\n"
              << "  ADATBAZIS_UTVONAL    - SQLite fajl (alapertelmezett: tcp_server.db)\n"
              << "Kornyezeti valtozok es kapcsolok:\n"
              << "  --ssl-cert <fajl>    - TLS tanusitvany (PEM). Ha mindketto megadva,\n"
              << "  --ssl-key  <fajl>    - TLS privat kulcs (PEM).  a szerver TLS-en figyel.\n";
}

int main(int argc, char* argv[]) {
    // Argumentumok feldolgozása: az első két pozicionális a PORT és DB_PATH,
    // a többi --ssl-* kapcsoló.
    std::string sslCert;
    std::string sslKey;

    // A PORT és DB_PATH pozicionális argumentumok, míg a --ssl-* kapcsolók
    // bárhol megjelenhetnek. A kapcsolókat külön gyűjtjük, a maradék
    // pozicionálisokból vesszük a portot és az adatbázist.
    std::vector<std::string> positional;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--ssl-cert" && i + 1 < argc) {
            sslCert = argv[++i];
        } else if (a == "--ssl-key" && i + 1 < argc) {
            sslKey = argv[++i];
        } else if (a == "--help" || a == "-h") {
            printUsage(argv[0]);
            return 0;
        } else {
            positional.push_back(a);
        }
    }

    const int PORT = (!positional.empty()) ? std::stoi(positional[0]) : 8080;
    const std::string DB_PATH = (positional.size() > 1) ? positional[1] : "tcp_server.db";

    if (!initSockets()) {
        std::cerr << "Nem sikerült inicializálni a socketeket.\n";
        return 1;
    }

    // Adatbázis ellenőrzése (a session-ök saját kapcsolatot nyitnak).
    {
        Database db(DB_PATH);
        db.initSchema();
        UserRepository users(db);
        users.createTable();
    }

    // TLS kontextus előkészítése, ha kérték.
    TlsContext tlsCtx;
    if (!sslCert.empty() || !sslKey.empty()) {
        if (sslCert.empty() || sslKey.empty()) {
            std::cerr << "HIBA: a TLS-hez mind a --ssl-cert, mind a --ssl-key megadása kötelező.\n";
            cleanupSockets();
            return 1;
        }
        if (!TlsContext::globalInit()) {
            std::cerr << "OpenSSL inicializálás sikertelen.\n";
            cleanupSockets();
            return 1;
        }
        std::string err;
        if (!tlsCtx.loadCertificate(sslCert, sslKey, err)) {
            std::cerr << "TLS tanúsítvány betöltése sikertelen: " << err << "\n";
            cleanupSockets();
            return 1;
        }
        std::cout << "TLS engedélyezve (cert=" << sslCert << ", key=" << sslKey << ")\n";
    }

    // Szerver socket létrehozása
    socket_t serverFd = socket(AF_INET, SOCK_STREAM, 0);
    if (serverFd == INVALID_SOCKET_VAL) {
        std::cerr << "socket() hiba: " << socket_errno() << "\n";
        cleanupSockets();
        return 1;
    }

    int opt = 1;
#ifdef _WIN32
    setsockopt(serverFd, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));
#else
    setsockopt(serverFd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#endif

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(PORT);

    if (bind(serverFd, (sockaddr*)&addr, sizeof(addr)) == -1) {
        std::cerr << "bind() hiba a " << PORT << " porton: " << socket_errno() << "\n";
        socket_close(serverFd);
        cleanupSockets();
        return 1;
    }

    if (listen(serverFd, 16) == -1) {
        std::cerr << "listen() hiba: " << socket_errno() << "\n";
        socket_close(serverFd);
        cleanupSockets();
        return 1;
    }

    std::cout << "TCP szerver fut a " << PORT << " porton. Adatbázis: " << DB_PATH
              << (tlsCtx.isValid() ? " (TLS)" : " (plain TCP)") << "\n";
    std::cout << "Leállítás: Ctrl+C  (vagy zárd be a terminált)\n";

    ThreadPool pool(MAX_THREADS);

    while (true) {
        sockaddr_in clientAddr{};
#ifdef _WIN32
        int clientLen = sizeof(clientAddr);
#else
        socklen_t clientLen = sizeof(clientAddr);
#endif
        socket_t clientFd = accept(serverFd, (sockaddr*)&clientAddr, &clientLen);
        if (clientFd == INVALID_SOCKET_VAL) {
            break;
        }

        char ipStr[INET_ADDRSTRLEN] = {0};
        inet_ntop(AF_INET, &clientAddr.sin_addr, ipStr, sizeof(ipStr));
        std::cout << "Új kapcsolat: " << ipStr << "\n";

        TlsContext* tlsPtr = tlsCtx.isValid() ? &tlsCtx : nullptr;
        pool.enqueue([clientFd, DB_PATH, tlsPtr]() {
            Session session(clientFd, DB_PATH, tlsPtr);
            session.run();
            socket_close(clientFd);
        });
    }

    socket_close(serverFd);
    cleanupSockets();
    std::cout << "Szerver leállt.\n";
    return 0;
}
