# tcp-server

Egyszerű, többszálas **C++17 TCP szerver**, amely egy **SQLite** adatbázisban
tárolt táblákat kezel. Első körben egy `users` tábla (name, email, role,
password, created_at) került implementálásra.

Ugyanaz a forráskód fordítható **Linuxra (WSL/Debian)** és **Windowsra (CMD)**
is — a socketkezelést `#ifdef _WIN32` választja el (WSL: POSIX socket +
pthread/dl; CMD: Winsock + ws2_32).

Opcionális **TLS/SSL** támogatás (OpenSSL-lel): a szerver plain TCP-n vagy
TLS 1.2/1.3 felett is tud figyelni, a parancssori kapcsolóktól függően.

## Megnyitás / Futtatás

### A) WSL (Debian Linux) — ajánlott Windows 11 alatt
1. Nyisd meg a WSL terminált (pl. a "Debian" alkalmazás Win11-en).
2. Másold át a projektet a WSL fájlrendszerébe, pl. `~/tcp-server`
   (a `/mnt/c/...` is működik, de lassabb a kereszt-fájlrendszer miatt).
3. Töltsd le a SQLite amalgamationt:
   ```bash
   bash sqlite/download_sqlite.sh
   ```
4. Fordíts CMake-mel:
   ```bash
   cmake -B build
   cmake --build build
   ```
5. Futtatás:
   ```bash
   ./build/tcp-server 8080
   ```
   → natív Linux bináris, POSIX socketekkel.

**WSL2 + Windows host:** mivel a szerver `INADDR_ANY`-ra (0.0.0.0) köt, a
WSL2-ben futó szervert a **Windows hostról is eléred** `localhost:8080`-on
(WSL2 automatikusan továbbítja a loopback portokat). Vagyis: szervert futtatsz
WSL-ben, klienst (PowerShell/telnet) nyithatsz a Windows CMD-ből ugyanarra a
portra.

### B) CMD (natív Windows, Visual Studio telepítve)
1. Töltsd le a SQLite-t (CMD-ből is indítható PowerShell-lel):
   ```cmd
   powershell -File .\sqlite\download_sqlite.ps1
   ```
2. Nyisd meg az **"x64 Native Tools Command Prompt for VS 2022"**-t
   (ez maga is CMD alapú terminál!).
3. Fordítás **MSBuild**-del:
   ```cmd
   msbuild tcp-server.sln /p:Configuration=Debug /p:Platform=x64
   ```
   Vagy **CMake + MSVC** generátorral:
   ```cmd
   cmake -B build -G "Visual Studio 17 2022" -A x64
   cmake --build build --config Debug
   ```
4. Futtatás:
   ```cmd
   .\Debug\tcp-server.exe 8080
   ```

### C) CMD-ből a WSL-build meghívása
Ha a WSL már telepítve van, a linuxos buildet CMD-ből is indíthatod:
```cmd
wsl bash -c "cd ~/tcp-server && bash sqlite/download_sqlite.sh && cmake -B build && cmake --build build"
wsl ~/tcp-server/build/tcp-server 8080
```

### D) Visual Studio 2022 (GUI)
1. Töltsd le a SQLite-t: `.\sqlite\download_sqlite.ps1`
2. Nyisd meg a `tcp-server.sln` fájlt. 3. Build (F7) → Futtatás (F5 / Ctrl+F5).

### E) Visual Studio Code
1. Telepítsd: **C/C++**, **CMake**, **CMake Tools**. 2. Open Folder → `tcp-server/`.
3. SQLite letöltése: `bash sqlite/download_sqlite.sh` (vagy a `.ps1` Windowson).
4. Build gomb (CMake Tools) vagy `Ctrl+Shift+P` → "CMake: Build". 5. Debug: F5.

## A szerver indítása (parancssori argumentumok)

```bash
./build/tcp-server [PORT] [ADATBAZIS_UTVONAL] [--ssl-cert <fájl> --ssl-key <fájl>]
```

| Argumentum | Alapértelmezett | Leírás |
|-----------|-----------------|--------|
| `PORT` | `8080` | TCP port, amin a szerver figyel |
| `ADATBAZIS_UTVONAL` | `tcp_server.db` | SQLite fájl útvonala (létrejön, ha nincs) |
| `--ssl-cert <fájl>` | — | TLS tanúsítvány (PEM). Csak a `--ssl-key`-vel együtt. |
| `--ssl-key <fájl>` | — | TLS privát kulcs (PEM). Csak a `--ssl-cert`-tel együtt. |

Példák:
```bash
./build/tcp-server                       # 8080, plain TCP, ./tcp_server.db
./build/tcp-server 9000                  # 9000-es port, plain TCP
./build/tcp-server 9000 /tmp/adat.db     # 9000-es port, /tmp/adat.db
./build/tcp-server 8443 ./tcp_server.db \
    --ssl-cert ./server.crt --ssl-key ./server.key   # TLS 1.2+ mód
```

A szerver a konzolon kiírja az indulást, majd minden új kapcsolatnál az
IP-címet. Leállítás: `Ctrl+C`.

## TLS/SSL támogatás

A szerver OpenSSL-t használ. Ha a build során a `find_package(OpenSSL)`
sikeres, a TLS automatikusan elérhető; ha nincs OpenSSL a rendszeren, a
szerver csak plain TCP-n fordul, és a `--ssl-*` kapcsolók linkelési hibát
adnak.

### OpenSSL telepítése

- **Debian/Ubuntu/WSL:** `sudo apt install libssl-dev`
- **Windows (vcpkg):** `vcpkg install openssl:x64-windows`
- **Windows (Chocolatey):** `choco install openssl`

### Önaláírt tanúsítvány generálása (fejlesztéshez)

```bash
openssl req -x509 -newkey rsa:2048 -nodes \
    -keyout server.key -out server.crt -days 365 \
    -subj "/CN=localhost"
```

### TLS szerver indítása

```bash
./build/tcp-server 8443 ./tcp_server.db --ssl-cert ./server.crt --ssl-key ./server.key
```

A szerver a `8443`-as porton figyel TLS 1.2+ felett, minimum TLS 1.2-t
követel meg, és a nem biztonságos cipher listákat (NULL, EXPORT, DES, RC4,
MD5, PSK, SRP) kizárja. A használt TLS verziót és cipher-t a kliens
oldaláról lehet ellenőrizni (lásd lentebb).

### Kliens hívások TLS szerverhez (openssl s_client)

A legegyszerűbb univerzális kliens az `openssl s_client`:

```bash
# Egyszeri parancs TLS-en (önaláírt cert: -verify_quiet nem kell,
# a s_client figyelmeztet, de a kommunikáció működik):
printf 'PING\n' | openssl s_client -connect localhost:8443 -quiet 2>/dev/null

# Több parancs egy munkamenetben:
printf 'REGISTER Bob bob@x.com user bobpass\nLIST\nQUIT\n' \
    | openssl s_client -connect localhost:8443 -quiet 2>/dev/null

# TLS egyeztetés ellenőrzése:
echo | openssl s_client -connect localhost:8443 2>&1 | grep -E "Protocol|Cipher"
# Várt kimenet: Protocol : TLSv1.3 (vagy TLSv1.2), Cipher : TLS_AES_256_GCM_SHA384
```

A `-quiet` elnyomja a cert-figyelmeztetéseket. Ha a kliens oldalán
szükséges a cert ellenőrzése is, használd a `-CAfile server.crt` kapcsolót.

### Plain TCP kliens TLS port ellen

A plain TCP kliens (pl. `nc`, `telnet`) **nem tud** csatlakozni a TLS
portjához: a szerver a handshake-nél `wrong version number` hibát jelez,
és bontja a kapcsolatot. Fordítva is igaz: egy TLS kliens nem tud
plain TCP porthoz csatlakozni.

## Kliens hívások (plain TCP, fejlesztéshez)

A legegyszerűbb eszköz a **netcat** (`nc`). Telepítés Debianon:
```bash
sudo apt update && sudo apt install netcat-openbsd
```

### Egyetlen parancs küldése

```bash
# REGISTER: uj felhasznalo (name email role password)
printf 'REGISTER Alice alice@x.com admin secret123\n' | nc -q1 localhost 8082

# LOGIN: bejelentkezes (email password)
printf 'LOGIN alice@x.com secret123\n' | nc -q1 localhost 8082

# GET: lekerdezes id alapjan
printf 'GET 1\n' | nc -q1 localhost 8082

# LIST: osszes felhasznalo
printf 'LIST\n' | nc -q1 localhost 8082

# UPDATE: frissites (id name email role password); "-" = ne valtoztasd
printf 'UPDATE 1 Alice2 - - newpass\n' | nc -q1 localhost 8082

# DELETE: torles id alapjan
printf 'DELETE 1\n' | nc -q1 localhost 8082

# PING: eleletjel
printf 'PING\n' | nc -q1 localhost 8082

# QUIT: kilepes
printf 'QUIT\n' | nc -q1 localhost 8082
```

> Az `-q1` kapcsoló az OpenBSD nc-nél 1 másodperccel a bemenet vége után
> zárja a kapcsolatot. (A régebbi GNU nc-nél használj helyette `nc -w1`.)

### Interaktív használat (telnet)

```bash
telnet localhost 8082
# majd gépelhetsz parancsokat soronként:
REGISTER Dezso dezso@x.com admin d123
LIST
QUIT
```

### Példa szkripttel (`client.sh`)

A `client.sh` végigmegy az összes műveleten, vagy egyetlen parancsot küld:
```bash
chmod +x client.sh
./client.sh                              # demo: osszes muvelet
./client.sh "REGISTER Eve e@x.com user pw"   # egy parancs
HOST=127.0.0.1 PORT=9000 ./client.sh "PING"  # egyedi host/port
```

### Python klienssel (`test_client.py`)

```bash
python3 test_client.py    # automatikusan elindit egy szervert /tmp-ben es tesztel
```

## Protokoll összefoglaló

Minden kérés **egy sor**, `LF` (vagy `CRLF`) lezárással. Válasz: `OK <adat>`
vagy `ERR <hibaüzenet>`.

| Parancs | Argumentumok | Példa | Leírás |
|---------|-------------|-------|--------|
| `REGISTER` | `name email role password` | `REGISTER Alice a@x.com admin secret123` | Új felhasználó (email egyedi) |
| `LOGIN` | `email password` | `LOGIN a@x.com secret123` | Bejelentkezés (jelszó SHA-256 hashelve) |
| `GET` | `id` | `GET 1` | Felhasználó lekérése id alapján |
| `LIST` | — | `LIST` | Összes felhasználó listázása |
| `UPDATE` | `id name email role password` | `UPDATE 1 Bob - - newpass` | Mezők frissítése (`-` = ne változzon) |
| `DELETE` | `id` | `DELETE 1` | Felhasználó törlése |
| `PING` | — | `PING` | Életjel (PONG) |
| `QUIT` | — | `QUIT` | Kilépés |

**Biztonsági megjegyzés:** a jelszavak SHA-256 hasítással tárolódnak (só
nélkül az első verzióban). Éles használat előtt érdemes sót (salt) és lassabb
kulcslezárást (bcrypt/argon2) használni.
