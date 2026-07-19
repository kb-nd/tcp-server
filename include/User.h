#pragma once
// ===========================================================================
//  User.h  —  A "users" tábla egy sora (DTO) és a hozzá tartozó adatelérés
// ===========================================================================
#include <string>
#include <vector>
#include <optional>

struct User {
    long long id = 0;
    std::string name;
    std::string email;
    std::string role;
    std::string password;   // tárolás előtt hasítva (lásd UserRepository)
    std::string created_at; // ISO8601 szövegként
};

// Egyszerű SHA-256 hasítás (OpenSSL nélkül, saját implementációval).
// A jelszó soha nem plaintextben kerül az adatbázisba.
std::string sha256_hex(const std::string& input);

class Database; // elődeklaráció

class UserRepository {
public:
    explicit UserRepository(Database& db);

    // Tábla létrehozása, ha még nem létezik
    void createTable();

    // Új felhasználó beszúrása. A password mezőt automatikusan hasítja.
    // Visszatérés: az új rekord id-ja, vagy std::nullopt ha az email már foglalt.
    std::optional<long long> insert(const std::string& name,
                                    const std::string& email,
                                    const std::string& role,
                                    const std::string& password);

    // Felhasználó lekérése id alapján (jelszó NÉLKÜL adja vissza a rekordot)
    std::optional<User> getById(long long id);

    // Felhasználó lekérése email alapján (jelszó NÉLKÜL)
    std::optional<User> getByEmail(const std::string& email);

    // Bejelentkezés ellenőrzése: email + plaintext jelszó.
    // Siker esetén visszaadja a felhasználót (jelszó nélkül), különben nullopt.
    std::optional<User> authenticate(const std::string& email,
                                     const std::string& password);

    // Összes felhasználó listázása (jelszó nélkül)
    std::vector<User> getAll();

    // Felhasználó frissítése (a megadott mezők közül a nem-üres értékek íródnak)
    bool update(long long id,
                const std::string& name,
                const std::string& email,
                const std::string& role,
                const std::string& password);

    // Felhasználó törlése
    bool remove(long long id);

private:
    Database& db_;
};
