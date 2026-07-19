#!/usr/bin/env python3
# Egyszeru tesztkliens a tcp-server ellenorzesehez.
# Hasznalat:  python3 test_client.py
import socket, time, subprocess, os, sys, sqlite3

BIN = "/tmp/tcp-server-test"
DB = "/tmp/tcp_server.db"
PORT = 9999

if not os.path.exists(BIN):
    print(f"HIBA: nem talalhato a futtathato: {BIN}")
    sys.exit(1)

if os.path.exists(DB):
    os.remove(DB)

proc = subprocess.Popen([BIN, str(PORT), DB],
                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
time.sleep(1.0)

def send(cmd, port=PORT):
    s = socket.create_connection(("localhost", port), timeout=3)
    s.sendall((cmd + "\n").encode())
    time.sleep(0.2)
    s.settimeout(1.0)
    data = b""
    try:
        while True:
            chunk = s.recv(4096)
            if not chunk:
                break
            data += chunk
    except socket.timeout:
        pass
    s.close()
    return data.decode(errors="replace")

cmds = [
    "REGISTER Alice alice@x.com admin secret123",
    "REGISTER Bob bob@x.com user pass456",
    "LOGIN alice@x.com secret123",
    "LOGIN alice@x.com wrong",
    "GET 1",
    "LIST",
    "UPDATE 1 Alice2 - - newpass",   # "-" = ne valtoztasd az adott mezot
    "GET 1",
    "DELETE 2",
    "LIST",
    "PING",
    "FOObar",
]
for c in cmds:
    print(f">>> {c}")
    print(send(c).strip())
    print()

proc.terminate()
try:
    proc.wait(timeout=3)
except subprocess.TimeoutExpired:
    proc.kill()

print("=== SERVER LOG ===")
print(proc.stdout.read().decode(errors="replace"))

print("=== DB TARTALOM (users) ===")
con = sqlite3.connect(DB)
cur = con.cursor()
cur.execute("SELECT id,name,email,role,substr(password,1,16),created_at FROM users")
for row in cur.fetchall():
    print(row)
con.close()
