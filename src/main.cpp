// ===========================================================================
//  main.cpp  —  TCP szerver indítása (C++17, platformfüggetlen socketekkel)
// ===========================================================================
#include "Database.h"
#include "User.h"
#include "Session.h"

#include <iostream>
#include <string>
#include <thread>
#include <vector>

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

int main(int argc, char* argv[]) {
    const int PORT = (argc > 1) ? std::stoi(argv[1]) : 8080;
    const std::string DB_PATH = (argc > 2) ? argv[2] : "tcp_server.db";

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

    std::cout << "TCP szerver fut a " << PORT << " porton. Adatbázis: " << DB_PATH << "\n";
    std::cout << "Leállítás: Ctrl+C  (vagy zárd be a terminált)\n";

    std::vector<std::thread> threads;

    while (true) {
        sockaddr_in clientAddr{};
#ifdef _WIN32
        int clientLen = sizeof(clientAddr);
#else
        socklen_t clientLen = sizeof(clientAddr);
#endif
        socket_t clientFd = accept(serverFd, (sockaddr*)&clientAddr, &clientLen);
        if (clientFd == INVALID_SOCKET_VAL) {
            break; // megszakadt fogadás (pl. leállítás)
        }

        char ipStr[INET_ADDRSTRLEN] = {0};
        inet_ntop(AF_INET, &clientAddr.sin_addr, ipStr, sizeof(ipStr));
        std::cout << "Új kapcsolat: " << ipStr << "\n";

        // Minden klienst egy külön szálban szolgálunk ki, saját DB-kapcsolattal.
        threads.emplace_back([clientFd, DB_PATH]() {
            Session session(clientFd, DB_PATH);
            session.run();
            socket_close(clientFd);
        });
    }

    // Várakozás a háttérszálakra
    for (auto& t : threads) {
        if (t.joinable()) t.join();
    }

    socket_close(serverFd);
    cleanupSockets();
    std::cout << "Szerver leállt.\n";
    return 0;
}
