# ===========================================================================
#  CMakeLists.txt  —  tcp-server (C++ TCP szerver + SQLite, opcionális TLS)
# ===========================================================================
cmake_minimum_required(VERSION 3.15)
# CXX es C is kell: a sqlite3.c C nyelvu forras, amit a CMake C-kent kell
# ismerjen fel (konnyebb, mintha C++-kent forditana, mert a SQLite C-ben irt).
project(tcp-server CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra)
endif()

set(SQLITE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sqlite")
set(SQLITE_C "${SQLITE_DIR}/sqlite3.c")
set(SQLITE_H "${SQLITE_DIR}/sqlite3.h")

# --- SQLite statikus konyvtarkent (garantaltan bekerul a linkbe) -----------
if(EXISTS "${SQLITE_C}" AND EXISTS "${SQLITE_H}")
    message(STATUS "SQLite amalgamation megtalalva, statikus konyvtarba csomagolva.")
    add_library(sqlite3 STATIC "${SQLITE_C}")
    set_target_properties(sqlite3 PROPERTIES LINKER_LANGUAGE C)
    target_include_directories(sqlite3 PUBLIC "${SQLITE_DIR}")
    if(UNIX)
        find_package(Threads REQUIRED)
        target_link_libraries(sqlite3 PUBLIC Threads::Threads dl)
    endif()
else()
    message(WARNING "Hiányzik a sqlite3.c / sqlite3.h a 'sqlite/' mappában! Futtasd: bash sqlite/download_sqlite.sh")
endif()

# --- OpenSSL (opcionális, TLS/SSL támogatáshoz) ---------------------------
# Ha nincs OpenSSL a rendszeren, a szerver plain TCP-n is fordul és fut,
# de a --ssl-cert/--ssl-key kapcsolók használatakor linkelési hibát ad.
# Ez a terv szerinti viselkedés: a TLS opcionális, de bekapcsolása esetén
# valódi OpenSSL szükséges.
find_package(OpenSSL QUIET)
if(OpenSSL_FOUND)
    message(STATUS "OpenSSL megtalalva: ${OPENSSL_VERSION} (TLS tamogatas elerheto)")
    set(HAVE_OPENSSL TRUE)
else()
    message(WARNING "OpenSSL nem talalhato: a TLS/SSL tamogatas nem elerheto. "
                    "Telepitsd a libssl-dev (Debian/Ubuntu) vagy hasonlo csomagot.")
    set(HAVE_OPENSSL FALSE)
endif()

# --- Fő futtatható ----------------------------------------------------------
add_executable(tcp-server
    src/main.cpp
    src/Database.cpp
    src/User.cpp
    src/Protocol.cpp
    src/Session.cpp
    src/TlsContext.cpp
    src/ThreadPool.cpp
)

target_include_directories(tcp-server PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)

if(TARGET sqlite3)
    target_link_libraries(tcp-server PRIVATE sqlite3)
endif()

if(OpenSSL_FOUND)
    target_link_libraries(tcp-server PRIVATE OpenSSL::SSL OpenSSL::Crypto)
    target_compile_definitions(tcp-server PRIVATE HAVE_OPENSSL=1)
endif()
