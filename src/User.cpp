// ===========================================================================
//  User.cpp  —  SHA-256 hasítás + UserRepository (users tábla kezelése)
// ===========================================================================
#include "User.h"
#include "Database.h"

#include <sqlite3.h>
#include <stdexcept>
#include <sstream>
#include <iomanip>
#include <cstring>
#include <chrono>
#include <ctime>

// ---------------------------------------------------------------------------
//  SHA-256 (FIPS 180-4) — saját, függőségmentes implementáció
// ---------------------------------------------------------------------------
namespace {

uint32_t rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }

void sha256_transform(uint32_t state[8], const unsigned char block[64]) {
    static const uint32_t K[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
    };

    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = (uint32_t(block[4*i]) << 24) | (uint32_t(block[4*i+1]) << 16) |
               (uint32_t(block[4*i+2]) << 8)  | (uint32_t(block[4*i+3]));
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr(w[i-15],7) ^ rotr(w[i-15],18) ^ (w[i-15] >> 3);
        uint32_t s1 = rotr(w[i-2],17) ^ rotr(w[i-2],19) ^ (w[i-2] >> 10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }

    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];

    for (int i = 0; i < 64; ++i) {
        uint32_t S1 = rotr(e,6) ^ rotr(e,11) ^ rotr(e,25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + K[i] + w[i];
        uint32_t S0 = rotr(a,2) ^ rotr(a,13) ^ rotr(a,22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;

        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }

    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}

} // anon namespace

std::string sha256_hex(const std::string& input) {
    static const uint32_t H0[8] = {
        0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
        0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19
    };
    uint32_t state[8];
    std::memcpy(state, H0, sizeof(H0));

    size_t bitLen = input.size() * 8;
    std::string msg = input;
    msg.push_back(0x80);
    while (msg.size() % 64 != 56) msg.push_back(0x00);
    for (int i = 7; i >= 0; --i)
        msg.push_back(static_cast<unsigned char>((bitLen >> (i*8)) & 0xFF));

    for (size_t i = 0; i < msg.size(); i += 64)
        sha256_transform(state, reinterpret_cast<const unsigned char*>(msg.data() + i));

    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (int i = 0; i < 8; ++i)
        oss << std::setw(8) << state[i];
    return oss.str();
}

// ---------------------------------------------------------------------------
//  UserRepository
// ---------------------------------------------------------------------------
UserRepository::UserRepository(Database& db) : db_(db) {}

void UserRepository::createTable() {
    db_.execute(
        "CREATE TABLE IF NOT EXISTS users ("
        "  id         INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  name       TEXT    NOT NULL,"
        "  email      TEXT    NOT NULL UNIQUE,"
        "  role       TEXT    NOT NULL DEFAULT 'user',"
        "  password   TEXT    NOT NULL,"
        "  created_at TEXT    NOT NULL"
        ");");
}

namespace {
std::string nowISO() {
    // Egyszerű időbélyeg; a C++11 <chrono> + <iomanip> segítségével.
    auto now = std::chrono::system_clock::now();
    auto t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}
} // anon namespace

std::optional<long long> UserRepository::insert(const std::string& name,
                                                const std::string& email,
                                                const std::string& role,
                                                const std::string& password) {
    const std::string pwdHash = sha256_hex(password);
    const std::string created = nowISO();

    const char* sql =
        "INSERT INTO users (name, email, role, password, created_at) "
        "VALUES (?, ?, ?, ?, ?);";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(db_.handle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) throw std::runtime_error("prepare insert failed");

    sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, email.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, role.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, pwdHash.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, created.c_str(), -1, SQLITE_TRANSIENT);

    rc = sqlite3_step(stmt);
    if (rc == SQLITE_CONSTRAINT) {
        sqlite3_finalize(stmt);
        return std::nullopt; // email már foglalt
    }
    if (rc != SQLITE_DONE) {
        std::string e = sqlite3_errmsg(db_.handle());
        sqlite3_finalize(stmt);
        throw std::runtime_error("insert failed: " + e);
    }
    long long id = sqlite3_last_insert_rowid(db_.handle());
    sqlite3_finalize(stmt);
    return id;
}

static User rowToUser(sqlite3_stmt* stmt) {
    User u;
    u.id        = sqlite3_column_int64(stmt, 0);
    u.name      = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
    u.email     = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
    u.role      = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
    u.created_at= reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5));
    // password (index 4) szándékosan nincs visszaadva
    return u;
}

std::optional<User> UserRepository::getById(long long id) {
    const char* sql = "SELECT id,name,email,role,password,created_at FROM users WHERE id = ?;";
    sqlite3_stmt* stmt = nullptr;
    sqlite3_prepare_v2(db_.handle(), sql, -1, &stmt, nullptr);
    sqlite3_bind_int64(stmt, 1, id);
    std::optional<User> result;
    if (sqlite3_step(stmt) == SQLITE_ROW)
        result = rowToUser(stmt);
    sqlite3_finalize(stmt);
    return result;
}

std::optional<User> UserRepository::getByEmail(const std::string& email) {
    const char* sql = "SELECT id,name,email,role,password,created_at FROM users WHERE email = ?;";
    sqlite3_stmt* stmt = nullptr;
    sqlite3_prepare_v2(db_.handle(), sql, -1, &stmt, nullptr);
    sqlite3_bind_text(stmt, 1, email.c_str(), -1, SQLITE_TRANSIENT);
    std::optional<User> result;
    if (sqlite3_step(stmt) == SQLITE_ROW)
        result = rowToUser(stmt);
    sqlite3_finalize(stmt);
    return result;
}

std::optional<User> UserRepository::authenticate(const std::string& email,
                                                 const std::string& password) {
    auto u = getByEmail(email);
    if (!u) return std::nullopt;
    const std::string pwdHash = sha256_hex(password);
    // A tárolt jelszó ellenőrzése: újra lekérjük a hash-t
    const char* sql = "SELECT password FROM users WHERE email = ?;";
    sqlite3_stmt* stmt = nullptr;
    sqlite3_prepare_v2(db_.handle(), sql, -1, &stmt, nullptr);
    sqlite3_bind_text(stmt, 1, email.c_str(), -1, SQLITE_TRANSIENT);
    std::string stored;
    if (sqlite3_step(stmt) == SQLITE_ROW)
        stored = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
    sqlite3_finalize(stmt);
    if (stored == pwdHash) return u;
    return std::nullopt;
}

std::vector<User> UserRepository::getAll() {
    const char* sql = "SELECT id,name,email,role,password,created_at FROM users ORDER BY id;";
    sqlite3_stmt* stmt = nullptr;
    sqlite3_prepare_v2(db_.handle(), sql, -1, &stmt, nullptr);
    std::vector<User> out;
    while (sqlite3_step(stmt) == SQLITE_ROW)
        out.push_back(rowToUser(stmt));
    sqlite3_finalize(stmt);
    return out;
}

bool UserRepository::update(long long id, const std::string& name,
                            const std::string& email, const std::string& role,
                            const std::string& password) {
    // Csak a megadott (nem üres) mezők frissítése
    std::string sql = "UPDATE users SET ";
    bool first = true;
    auto add = [&](const std::string& col, bool cond) {
        if (!cond) return;
        if (!first) sql += ", ";
        sql += col + " = ?";
        first = false;
    };
    add("name",  !name.empty());
    add("email", !email.empty());
    add("role",  !role.empty());
    add("password", !password.empty());
    if (first) return false; // semmi nem változott
    sql += " WHERE id = ?;";

    sqlite3_stmt* stmt = nullptr;
    sqlite3_prepare_v2(db_.handle(), sql.c_str(), -1, &stmt, nullptr);
    int idx = 1;
    if (!name.empty())     sqlite3_bind_text(stmt, idx++, name.c_str(), -1, SQLITE_TRANSIENT);
    if (!email.empty())    sqlite3_bind_text(stmt, idx++, email.c_str(), -1, SQLITE_TRANSIENT);
    if (!role.empty())     sqlite3_bind_text(stmt, idx++, role.c_str(), -1, SQLITE_TRANSIENT);
    if (!password.empty()) {
        std::string h = sha256_hex(password);
        sqlite3_bind_text(stmt, idx++, h.c_str(), -1, SQLITE_TRANSIENT);
    }
    sqlite3_bind_int64(stmt, idx++, id);

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

bool UserRepository::remove(long long id) {
    const char* sql = "DELETE FROM users WHERE id = ?;";
    sqlite3_stmt* stmt = nullptr;
    sqlite3_prepare_v2(db_.handle(), sql, -1, &stmt, nullptr);
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}
