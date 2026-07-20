# TLS/SSL támogatás — Változásnapló

Összefoglaló a tcp-server projekthez hozzáadott TLS/SSL (OpenSSL-alapú)
támogatásról: mit adtunk hozzá, mi változott, és hogyan kell használni.

---

## 1. Mit adtunk hozzá

### Új forrásfájlok

| Fájl | Cél |
|------|-----|
| `include/TlsContext.h` | RAII wrapper az OpenSSL `SSL_CTX` köré. |
| `src/TlsContext.cpp` | Tanúsítvány + kulcs betöltése, handshake, cipher lista. |

### Új függőség

- **OpenSSL 1.1+** (a projektben tesztelt verzió: **3.0.19**). A `CMakeLists`
  `find_package(OpenSSL)` segítségével detektálja; ha nincs, a projekt
  továbbra is lefordul, de csak plain TCP módban használható.

### Új parancssori kapcsolók

- `--ssl-cert <fájl>` — TLS tanúsítvány (PEM formátum).
- `--ssl-key <fájl>` — TLS privát kulcs (PEM formátum).

A két kapcsolót **mindig együtt** kell megadni; külön-külön a szerver
elutasítja az indítást.

---

## 2. Mi változott

### Módosított fájlok

| Fájl | Változás |
|------|----------|
| `include/Session.h` | Új opcionális `TlsContext*` konstruktorparaméter; `void* ssl_` mező. |
| `src/Session.cpp` | `SSL_read` / `SSL_write` wrapper-ek; handshake a `run()` elején; a Session a többi részben változatlan. |
| `src/main.cpp` | CLI kapcsolók feldolgozása; `TlsContext` példány létrehozása és átadása a session szálaknak. |
| `CMakeLists.txt` | `find_package(OpenSSL)`, `OpenSSL::SSL` + `OpenSSL::Crypto` linkelés. |
| `README.md` | TLS szekció (tanúsítvány generálás, kliens példák, biztonsági megjegyzések). |

### Visszafelé kompatibilitás

- A TLS **teljesen opcionális**: ha nem adjuk meg a kapcsolókat, a szerver
  pontosan úgy működik, mint korábban, plain TCP-n.
- A Session osztály publikus interfésze visszafelé kompatibilis maradt
  (a `TlsContext*` paraméternek van default értéke: `nullptr`).
- Meglévő kliens szkriptek (`client.sh`, `test_client.py`) változatlanul
  használhatók, amíg a szerver plain TCP módban fut.

### Biztonsági beállítások (újak)

- **Minimális TLS verzió: 1.2** — az SSLv3, TLS 1.0 és 1.1 le van tiltva.
- **Kizárt cipher-ek**: `NULL`, `EXPORT`, `DES`, `RC4`, `MD5`, `PSK`, `SRP`.
- A plain TCP kliens **nem tud** csatlakozni a TLS porthoz (a szerver
  `wrong version number` hibával bontja a kapcsolatot a handshake-nél).
- Fordítva is: a TLS kliens nem tud plain TCP porthoz csatlakozni.

---

## 3. Hogyan kell használni

### 3.1 OpenSSL telepítése (ha még nincs)

| Platform | Parancs |
|----------|---------|
| Debian / Ubuntu / WSL | `sudo apt install libssl-dev` |
| Windows (vcpkg) | `vcpkg install openssl:x64-windows` |
| Windows (Chocolatey) | `choco install openssl` |

### 3.2 Tanúsítvány előkészítése

**Fejlesztéshez (önaláírt, 1 évre):**

```bash
openssl req -x509 -newkey rsa:2048 -nodes \
    -keyout server.key -out server.crt -days 365 \
    -subj "/CN=localhost"
```

**Éles környezethez:** használjunk valódi CA által aláírt tanúsítványt
(Let's Encrypt, belső PKI stb.). A `CN` / `SAN` mezőben a kliens által
használt hosztnév szerepeljen.

### 3.3 Szerver indítása

**Plain TCP (visszafelé kompatibilis):**

```bash
./build/tcp-server 8080
```

**TLS mód (új):**

```bash
./build/tcp-server 8443 ./tcp_server.db \
    --ssl-cert ./server.crt \
    --ssl-key  ./server.key
```

A szerver indításkor kiírja a `TLS engedélyezve` sort és a portra
figyelve a `(TLS)` címkét teszi a státusz sorra:

```
TLS engedélyezve (cert=./server.crt, key=./server.key)
TCP szerver fut a 8443 porton. Adatbázis: ./tcp_server.db (TLS)
```

### 3.4 Build

```bash
cmake -B build
cmake --build build
```

A `CMake` a `find_package(OpenSSL)` sikeressége esetén automatikusan
linkeli az `OpenSSL::SSL` és `OpenSSL::Crypto` könyvtárakat. Ha az
OpenSSL hiányzik, a projekt plain TCP módban is lefordul, de a
`--ssl-cert` / `--ssl-key` használatakor linkelési hibát kapunk.

### 3.5 Kliens használat

**Plain TCP kliens (nc / telnet) — csak plain TCP szerverhez:**

```bash
printf 'PING\n' | nc -q1 localhost 8080
```

**TLS kliens (`openssl s_client`) — TLS szerverhez:**

```bash
# Egyszeri parancs:
printf 'PING\n' | openssl s_client -connect localhost:8443 -quiet 2>/dev/null

# Több parancs egy munkamenetben:
printf 'REGISTER Bob bob@x.com user bobpass\nLIST\nQUIT\n' \
    | openssl s_client -connect localhost:8443 -quiet 2>/dev/null

# TLS egyeztetés ellenőrzése:
echo | openssl s_client -connect localhost:8443 2>&1 | grep -E "Protocol|Cipher"
```

A `-quiet` elnyomja a cert-figyelmeztetéseket. Ha a kliens oldalán
szükséges a tanúsítvány ellenőrzése is, használjuk a
`-CAfile server.crt` kapcsolót (önaláírt cert esetén).

**Más TLS kliens könyvtárak (Python, OpenSSL API stb.)** is használhatók,
a szerver oldali protokoll (soronként `OK ...` / `ERR ...` válasz) nem
változott.

---

## 4. Architektúra (röviden)

A TLS hozzáadása az alábbi rétegeken történt, a meglévő kód minimális
módosításával:

```
main.cpp
  └─ TlsContext (OpenSSL SSL_CTX, egyszer a folyamatban)
        └─ Session (szálanként egy példány)
              ├─ ha van TlsContext: SSL handshake, SSL_read/SSL_write
              └─ ha nincs:        sima recv/send (változatlan)
              └─ parancs-feldolgozó ciklus (változatlan)
```

- A `TlsContext` osztály a `main.cpp`-ben jön létre, és csak egy read-only
  mutatót ad át a session szálaknak → nincs megosztott mutable állapot.
- A `Session` `run()` metódusának elején fut le a handshake; ha az
  sikertelen, a kapcsolat azonnal lezárul, és a parancsciklus el sem indul.
- A handshake után az `ssl_` mező minden `readRequest` / `sendLine` hívásnál
  a `tlsActive_` flag alapján a megfelelő I/O függvényre vált.

A részletes kód:
- `include/TlsContext.h:1` — wrapper osztály definíció
- `src/TlsContext.cpp:48` — cert + key betöltés, TLS 1.2 minimum
- `src/Session.cpp:46` — `readRequest` SSL_read ággal
- `src/Session.cpp:90` — `sendLine` SSL_write ággal
- `src/main.cpp:54` — CLI kapcsolók feldolgozása

---

## 5. Példa munkamenetek

### Plain TCP (változatlan)

```
$ ./build/tcp-server 8080
TCP szerver fut a 8080 porton. Adatbázis: ./tcp_server.db (plain TCP)
Leállítás: Ctrl+C

$ printf 'PING\n' | nc -q1 localhost 8080
OK tcp-server ready. Commands: REGISTER LOGIN GET LIST UPDATE DELETE PING QUIT
OK PONG
```

### TLS 1.3 (új)

```
$ openssl req -x509 -newkey rsa:2048 -nodes \
      -keyout server.key -out server.crt -days 1 \
      -subj "/CN=localhost"
$ ./build/tcp-server 8443 ./tcp_server.db \
      --ssl-cert ./server.crt --ssl-key ./server.key
TLS engedélyezve (cert=./server.crt, key=./server.key)
TCP szerver fut a 8443 porton. Adatbázis: ./tcp_server.db (TLS)

$ echo | openssl s_client -connect localhost:8443 2>&1 | grep -E "Protocol|Cipher"
New, TLSv1.3, Cipher is TLS_AES_256_GCM_SHA384

$ printf 'REGISTER Bob bob@x.com user bobpass\nLIST\nQUIT\n' \
      | openssl s_client -connect localhost:8443 -quiet 2>/dev/null
OK tcp-server ready. Commands: REGISTER LOGIN GET LIST UPDATE DELETE PING QUIT
OK id=1
OK count=1
USER id=1 name=Bob email=bob@x.com role=user created_at=2026-07-20 00:15:26
OK viszlát
```

### Biztonsági határ ellenőrzése

A plain TCP kliens nem tud csatlakozni a TLS porthoz — a szerver ezt
íratkoztatja a konzolra:

```
Új kapcsolat: 127.0.0.1
TLS handshake sikertelen: SSL handshake sikertelen (err=1):
  error:0A00010B:SSL routines::wrong version number
```

---

## 6. Éles környezetre vonatkozó megjegyzések

A TLS támogatás önmagában nem elégséges éles környezetben — a projekt
korábbi, a `README.md` végén található biztonsági megjegyzések továbbra is
érvényesek:

- A jelszavak **SHA-256** hash-sel tárolódnak, só nélkül. Éles használat
  előtt **bcrypt** vagy **argon2** használata javasolt.
- Az önaláírt tanúsítvány csak fejlesztésre való; élesben CA által aláírt
  cert + tanúsítvány-ellenőrzés a kliens oldalon.
- A szerver jelenleg **kliens-tanúsítvány hitelesítést (mTLS)** nem
  támogat — ha szükséges, a `TlsContext::loadCertificate` után egy
  `SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, ...)` hívással egészíthető ki.
