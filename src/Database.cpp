// ===========================================================================
//  Database.cpp
// ===========================================================================
#include "Database.h"

#include <sqlite3.h>
#include <stdexcept>
#include <iostream>

Database::Database(const std::string& path) : path_(path) {
    int rc = sqlite3_open(path_.c_str(), &db_);
    if (rc != SQLITE_OK) {
        std::string msg = "Nem sikerült megnyitni az adatbázist: ";
        msg += (db_ ? sqlite3_errmsg(db_) : path_);
        sqlite3_close(db_);
        db_ = nullptr;
        throw std::runtime_error(msg);
    }
    // Idegen kulcsok engedélyezése (biztonság)
    sqlite3_exec(db_, "PRAGMA foreign_keys = ON;", nullptr, nullptr, nullptr);
}

Database::~Database() {
    close();
}

Database::Database(Database&& other) noexcept
    : db_(other.db_), path_(std::move(other.path_)) {
    other.db_ = nullptr;
}

Database& Database::operator=(Database&& other) noexcept {
    if (this != &other) {
        close();
        db_ = other.db_;
        path_ = std::move(other.path_);
        other.db_ = nullptr;
    }
    return *this;
}

void Database::close() noexcept {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

void Database::initSchema() {
    // Jelenleg csak a users tábla; később további táblák is ide kerülhetnek.
    execute(
        "CREATE TABLE IF NOT EXISTS users ("
        "  id         INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  name       TEXT    NOT NULL,"
        "  email      TEXT    NOT NULL UNIQUE,"
        "  role       TEXT    NOT NULL DEFAULT 'user',"
        "  password   TEXT    NOT NULL,"
        "  created_at TEXT    NOT NULL"
        ");");
}

void Database::execute(const std::string& sql) {
    char* errMsg = nullptr;
    int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        std::string msg = "SQL hiba: ";
        if (errMsg) {
            msg += errMsg;
            sqlite3_free(errMsg);
        }
        throw std::runtime_error(msg);
    }
}

void Database::begin()    { execute("BEGIN;"); }
void Database::commit()   { execute("COMMIT;"); }
void Database::rollback() { execute("ROLLBACK;"); }
