#!/usr/bin/env python3
"""DC99 Online lobby for Driving Strikers.

Plain HTTP for the Dreamcast: who you are, which rooms are open, and a pass to join one.
Every room is its own match server process (the game itself with no screen), started on demand
and gone when the room is empty. Only the Python standard library is used.

usage: ds_lobby.py CONFIG.json
"""
import collections, html, ipaddress, json, os, re, secrets, socket, subprocess, sys, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

DEFAULTS = {
    "http_port": 8099,
    "udp_first": 30100,         # one UDP port per room
    "max_rooms": 4,
    "public_host": "webirc.dc99.net",   # players outside the house connect to this address
    "lan_ip": "",               # players on the home network connect to this one
    "game_dir": "game",         # driving-strikers, its libraries and assets/
    "results": "results.jsonl",
    "message": "",              # shown at the top of the room list
}
cfg = dict(DEFAULTS)
lock = threading.RLock()
logins = collections.OrderedDict()      # token -> name, most recently seen last
seen = {}                               # token -> when
rooms = {}                              # id -> Room
hits = collections.defaultdict(collections.deque)
recent = collections.deque(maxlen=20)    # latest results, newest first
next_id = int(time.time()) % 100000
table = {}                              # name -> [played, won, drawn, lost, goals for, against]


def count_result(rec):
    """Only matches with people on both sides count, or anyone could climb the table alone against the computer."""
    try:
        home, away = (int(n) for n in rec["score"].split("-"))
        sides = {side: [p[2:] for p in rec["players"] if p.startswith(side)] for side in ("H:", "A:")}
    except (KeyError, ValueError, TypeError, AttributeError):
        return
    if not sides["H:"] or not sides["A:"]:
        return
    for names, mine, theirs in ((sides["H:"], home, away), (sides["A:"], away, home)):
        for name in names:
            row = table.setdefault(name, [0] * 6)
            row[0] += 1
            row[1 if mine > theirs else 2 if mine == theirs else 3] += 1
            row[4] += mine
            row[5] += theirs


def standings():
    """Points like a league (win 3, draw 1), then goal difference, then goals."""
    rows = [{"name": n, "p": r[0], "w": r[1], "d": r[2], "l": r[3], "gf": r[4], "ga": r[5], "pts": 3 * r[1] + r[2]}
            for n, r in table.items()]
    rows.sort(key=lambda r: (-r["pts"], r["ga"] - r["gf"], -r["gf"], r["name"].lower()))
    for i, r in enumerate(rows):
        r["pos"] = i + 1
    return rows


def web_page():
    """The same for a web browser, plain enough for the Dreamcast's own."""
    e = lambda t: html.escape(str(t))
    with lock:
        live = [r for r in rooms.values() if r.players]
        rows, latest = standings()[:20], list(recent)[:10]
        now = "".join(f"<li>{e(r.host)}: {r.players} of 4 players, {'in the lobby' if r.state == 'LOBBY' else 'playing'}</li>" for r in live)
    body = "".join(f"<tr><td>{r['pos']}<td>{e(r['name'])}<td>{r['p']}<td>{r['w']}<td>{r['d']}<td>{r['l']}"
                   f"<td>{r['gf']}-{r['ga']}<td><b>{r['pts']}</b>" for r in rows)
    side = lambda m, s: e(" + ".join(p[2:] for p in m["players"] if p[0] == s) or "CPU")
    past = "".join(f"<li>{side(m, 'H')} <b>{e(m['score'])}</b> {side(m, 'A')}</li>" for m in latest)
    return ("<html><head><title>Driving Strikers - DC99 Online</title></head><body bgcolor=#000039 text=#ffffff>"
            "<h2>Driving Strikers - DC99 Online</h2>"
            f"<h3>Playing now</h3><ul>{now or '<li>Nobody right now</li>'}</ul>"
            f"<h3>Rankings</h3><table border=1 cellpadding=3><tr><th>#<th>Player<th>P<th>W<th>D<th>L<th>Goals<th>Pts{body}</table>"
            f"<h3>Latest results</h3><ul>{past or '<li>None yet</li>'}</ul></body></html>").encode()


def log(*a):
    print(time.strftime("%H:%M:%S"), *a, flush=True)


class Room:
    def __init__(self, rid, port, host):
        self.id, self.port, self.host = rid, port, host
        self.players, self.state = 0, "LOBBY"
        self.ready = threading.Event()
        self.tokens, self.token_ready = {}, threading.Condition()
        env = dict(os.environ, HOME=os.path.dirname(os.path.abspath(cfg["results"])))
        env["LD_LIBRARY_PATH"] = os.path.abspath(cfg["game_dir"])
        self.proc = subprocess.Popen(
            [os.path.abspath(os.path.join(cfg["game_dir"], "driving-strikers")), "--dc99-port", str(port)],
            cwd=cfg["game_dir"], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL, text=True, encoding="utf-8", errors="replace", bufsize=1)
        threading.Thread(target=self.reader, daemon=True).start()

    def reader(self):
        for line in self.proc.stdout:
            if not line.startswith("DC99 "):
                continue
            word, _, rest = line[5:].rstrip("\n").partition(" ")
            if word == "READY":
                self.ready.set()
            elif word == "TOKEN":
                req, _, value = rest.partition(" ")
                with self.token_ready:
                    self.tokens[req] = value
                    self.token_ready.notify_all()
            elif word == "ROOM":
                m = re.match(r"(\w+) (\d+) ?(.*)", rest)
                if m:
                    self.state, self.players = m[1], int(m[2])
                    self.host = m[3] or self.host
                log("room", self.id, rest)
            elif word == "RESULT":
                score, *who = rest.split("\t")
                rec = {"time": int(time.time()), "score": score, "players": who}
                log("room", self.id, "result", rec)
                with lock, open(cfg["results"], "a") as f:
                    f.write(json.dumps(rec) + "\n")
                    recent.appendleft(rec)
                    count_result(rec)
            else:
                log("room", self.id, word, rest)
        self.proc.wait()
        log("room", self.id, "ended, code", self.proc.returncode)
        with lock:
            rooms.pop(self.id, None)
        self.ready.set()

    def token(self, name, address):
        req = secrets.token_hex(4)
        self.proc.stdin.write(f"TOKEN {req} {address}:{self.port} {name.encode()[:31].hex() or '3f'}\n")
        self.proc.stdin.flush()
        with self.token_ready:
            self.token_ready.wait_for(lambda: req in self.tokens, 5)
            value = self.tokens.pop(req, "FAILED")
        return None if value == "FAILED" else bytes.fromhex(value)


def make_room(host):
    global next_id
    with lock:
        used = {r.port for r in rooms.values()}
        free = [p for p in range(cfg["udp_first"], cfg["udp_first"] + cfg["max_rooms"]) if p not in used]
        if not free:
            return None
        next_id += 1
        room = rooms[next_id] = Room(next_id, free[0], host)
    if room.ready.wait(20) and room.proc.poll() is None:
        return room
    room.proc.kill()
    return None


public_ip = {"ip": None, "at": 0}

def address_for(client_ip):
    """Inside the house: the Pi's own address. Outside: whatever the public name points at now."""
    ip = ipaddress.ip_address(client_ip)
    if ip.is_loopback:
        return "127.0.0.1"
    if ip.is_private and cfg["lan_ip"]:
        return cfg["lan_ip"]
    if time.time() - public_ip["at"] > 300 or not public_ip["ip"]:
        try:
            public_ip.update(ip=socket.gethostbyname(cfg["public_host"]), at=time.time())
        except OSError as e:
            log("public address lookup failed:", e)
    return public_ip["ip"]


def too_fast(ip, limit=60, window=60):
    now = time.time()
    with lock:
        q = hits[ip]
        while q and q[0] < now - window:
            q.popleft()
        q.append(now)
        if len(hits) > 2000:
            for k in [k for k, v in hits.items() if not v or v[-1] < now - window]:
                del hits[k]
        return len(q) > limit


def clean_name(raw):
    name = "".join(c for c in str(raw) if c.isprintable() and c not in '"\\<>|').strip()[:16]
    return name or "Player"


# What a match sends changes now and then. A disc that speaks an older version gets a notice instead of a broken
# match. Goes up together with ONLINE_PROTOCOL_ID in sources/scenes/config.h (discs before 3 don't say)
VERSION = 3
OUTDATED = "This disc is out of date.\nPlease get the new DC99 patch\nto play online."
old_discs = set()               # their passes


def login(raw, old_token=""):
    """A name nobody else is using right now. Coming back with your old pass keeps your name."""
    with lock:
        now = time.time()
        base = clean_name(raw)
        token = old_token if old_token in logins else secrets.token_hex(12)
        taken = {name for t, name in logins.items() if t != token and now - seen.get(t, 0) < 900}
        name, n = base, 2
        while name in taken and n < 100:
            name = f"{base[:13]} {n}"
            n += 1
        logins[token], seen[token] = name, now
        logins.move_to_end(token)
        while len(logins) > 500:
            seen.pop(logins.popitem(last=False)[0], None)
    return {"token": token, "name": name}


class Handler(BaseHTTPRequestHandler):
    server_version, sys_version = "DC99", ""
    timeout = 15                    # a slow or silent connection can't hold a thread for long

    def log_message(self, *a):
        pass

    def reply(self, code, body=b"", kind="application/json"):
        if not isinstance(body, bytes):
            body = json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        if self.command == "GET":
            self.send_header("Access-Control-Allow-Origin", "*")
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def who(self):
        token = (self.headers.get("X-Reality-Jump-Token") or "").strip()
        with lock:
            if token in logins:
                logins.move_to_end(token)
                seen[token] = time.time()
            return logins.get(token)

    def old_disc(self):
        return (self.headers.get("X-Reality-Jump-Token") or "").strip() in old_discs

    def body(self):
        n = int(self.headers.get("Content-Length") or 0)
        if not 0 <= n <= 2048:
            raise ValueError("body size")
        try:
            data = json.loads(self.rfile.read(n) or b"{}")
        except ValueError:
            data = {}
        return data if isinstance(data, dict) else {}

    def handle_one_request(self):
        try:
            super().handle_one_request()
        except (OSError, ValueError):
            self.close_connection = True

    def do_HEAD(self):
        self.reply(200)

    def do_GET(self):
        if too_fast(self.client_address[0]):
            return self.reply(429)
        path = self.path.partition("?")[0].rstrip("/")
        if path == "/ds/ping":
            with lock:
                live = [r for r in rooms.values() if r.players]
            self.reply(200, {"ok": True, "players": sum(r.players for r in live), "rooms": len(live)})
        elif path == "/ds/status":
            # For web pages (dc99.net): who is playing now and the latest results
            with lock:
                live = [{"host": r.host, "players": r.players, "playing": r.state != "LOBBY"}
                        for r in rooms.values() if r.players]
                latest = list(recent)
            self.reply(200, {"players": sum(r["players"] for r in live), "rooms": live, "recent": latest})
        elif path == "/ds/table":
            # Top of the table, plus the player asking if they are further down
            me = self.who()
            with lock:
                rows = standings()
            top = rows[:8]
            mine = next((r for r in rows if r["name"] == me), None)
            if mine and mine["pos"] > 8:
                top = rows[:7] + [mine]
            self.reply(200, {"rows": top, "you": me or "", "total": len(rows)})
        elif path in ("", "/ds", "/ds/web"):
            self.reply(200, web_page(), "text/html; charset=utf-8")
        elif path == "/ds/rooms" and self.old_disc():
            self.reply(200, {"sessions": [], "has_next": False, "has_prev": False, "message": OUTDATED})
        elif path == "/ds/rooms":
            with lock:
                live = [{"id": r.id, "host_name": r.host, "player_count": r.players, "status":
                         "LOBBY" if r.state == "LOBBY" else "IN_GAME", "host_platform": "dreamcast"}
                        for r in rooms.values() if r.players]
            self.reply(200, {"sessions": live, "has_next": False, "has_prev": False, "message": cfg["message"] or None})
        else:
            self.reply(404)

    def do_POST(self):
        if too_fast(self.client_address[0]):
            return self.reply(429)
        data = self.body()
        path = self.path.partition("?")[0].rstrip("/")
        if path == "/ds/login":
            who = login(data.get("name", ""), (self.headers.get("X-Reality-Jump-Token") or "").strip())
            outdated = data.get("v") != VERSION
            with lock:
                (old_discs.add if outdated else old_discs.discard)(who["token"])
                old_discs.intersection_update(logins)
            log("login", who["name"], self.client_address[0], "(OLD DISC)" if outdated else "")
            return self.reply(200, who)

        name = self.who()
        if not name:
            return self.reply(401)
        if self.old_disc():
            return self.reply(426)

        if path == "/ds/rooms":
            room = make_room(name)
            log("new room by", name, "->", room.id if room else "none free")
            return self.reply(200, {"id": room.id}) if room else self.reply(503)

        m = re.fullmatch(r"/ds/rooms/(\d+)/join", path)
        room = rooms.get(int(m[1])) if m else None
        if not room:
            return self.reply(404)
        if room.players >= 4:
            return self.reply(409)
        address = address_for(self.client_address[0])
        token = room.token(name, address) if address else None
        log("join", room.id, name, "via", address, "ok" if token else "FAILED")
        self.reply(200, token, "application/octet-stream") if token else self.reply(500)


def main():
    if len(sys.argv) > 1:
        cfg.update(json.load(open(sys.argv[1])))
    try:
        with open(cfg["results"]) as f:
            for line in f:
                try:
                    rec = json.loads(line)
                except ValueError:
                    continue            # half a line, e.g. after a power cut
                recent.appendleft(rec)
                count_result(rec)
    except OSError:
        pass
    ThreadingHTTPServer.daemon_threads = True
    srv = ThreadingHTTPServer(("0.0.0.0", cfg["http_port"]), Handler)
    log("DC99 Online lobby on port", cfg["http_port"], "rooms on UDP", cfg["udp_first"], "to", cfg["udp_first"] + cfg["max_rooms"] - 1)
    try:
        srv.serve_forever()
    finally:
        for r in list(rooms.values()):
            r.proc.kill()


if __name__ == "__main__":
    main()
