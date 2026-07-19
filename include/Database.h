#pragma once
// ===========================================================================
//  Database.h  —  SQLite adatbázis kapcsolat burkolója
// ===========================================================================
#include <string>
#include <vector>
#include <memory>

struct sqlite3;

class Database {
public:
    explicit Database(const std::string& path);
    ~Database();

    // Nem másolható
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    // Mozgatható (erőforrás-kezelés)
    Database(Database&& other) noexcept;
    Database& operator=(Database&& other) noexcept;

    // Adatbázis inicializálása: táblák létrehozása, ha még nem léteznek
    void initSchema();

    // Nyers SQL futtatása (pl. CREATE TABLE). Paraméterezés nélkül.
    void execute(const std::string& sql);

    // Tranzakció segédek
    void begin();
    void commit();
    void rollback();

    sqlite3* handle() { return db_; }

private:
    void close() noexcept;
    sqlite3* db_ = nullptr;
    std::string path_;
};
