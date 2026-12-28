#!/bin/bash
# Installs the DC99 Online server for Driving Strikers on the Pi. Run with: sudo bash install.sh
# What it touches (all removed again by uninstall.sh):
#   /opt/dc99-strikers                               the program and game files
#   /var/lib/dc99-strikers                           match results
#   /etc/systemd/system/dc99-strikers.service        so it starts by itself
#   a system user called dc99strikers (no login)
# It does not touch the IRC server, Caddy, the firewall or any other setting, and installs no packages.
set -e
[ "$(id -u)" = 0 ] || { echo "Please run it with sudo"; exit 1; }
cd "$(dirname "$0")"
echo "1/3  Password accepted. Stopping the old version (this can take a minute, it is not stuck)..."
systemctl stop dc99-strikers 2>/dev/null || true
id dc99strikers >/dev/null 2>&1 || useradd --system --no-create-home --shell /usr/sbin/nologin dc99strikers
echo "2/3  Copying the new version..."
mkdir -p /opt/dc99-strikers
cp -r game ds_lobby.py uninstall.sh /opt/dc99-strikers/
chown -R root:root /opt/dc99-strikers; chmod -R a+rX /opt/dc99-strikers; chmod 755 /opt/dc99-strikers/game/driving-strikers
[ -f /opt/dc99-strikers/config.json ] || cat > /opt/dc99-strikers/config.json <<J
{
  "http_port": 8099,
  "udp_first": 30100,
  "max_rooms": 4,
  "public_host": "irc.dc99.net",
  "lan_ip": "$(hostname -I | tr ' ' '\n' | grep -m1 -E '^[0-9.]+$')",
  "game_dir": "/opt/dc99-strikers/game",
  "results": "/var/lib/dc99-strikers/results.jsonl",
  "message": ""
}
J
# webirc.dc99.net goes through Cloudflare, which doesn't pass the game's traffic: players outside need the direct name
sed -i 's/"webirc\.dc99\.net"/"irc.dc99.net"/' /opt/dc99-strikers/config.json
cat > /etc/systemd/system/dc99-strikers.service <<'S'
[Unit]
Description=DC99 Online - Driving Strikers lobby and match server
After=network-online.target
Wants=network-online.target

[Service]
User=dc99strikers
ExecStart=/usr/bin/python3 -u /opt/dc99-strikers/ds_lobby.py /opt/dc99-strikers/config.json
WorkingDirectory=/opt/dc99-strikers
StateDirectory=dc99-strikers
Restart=always
RestartSec=5
TimeoutStopSec=5
# The IRC server always comes first: limited memory and CPU, and first to go if the Pi runs short
MemoryMax=300M
CPUQuota=200%
CPUWeight=20
Nice=10
OOMScoreAdjust=800
TasksMax=200
# Can't see or change anything else on the Pi
NoNewPrivileges=yes
ProtectSystem=strict
ProtectHome=yes
PrivateTmp=yes
PrivateDevices=yes
ProtectKernelTunables=yes
ProtectControlGroups=yes
RestrictAddressFamilies=AF_INET AF_INET6 AF_UNIX

[Install]
WantedBy=multi-user.target
S
echo "3/3  Starting it..."
systemctl daemon-reload
systemctl enable -q --now dc99-strikers
sleep 3
echo; systemctl is-active dc99-strikers >/dev/null && echo "OK: DC99 Online is running." || { echo "PROBLEM: it did not start. Send Claude this:"; journalctl -u dc99-strikers -n 20 --no-pager; }
python3 -c "import urllib.request as u; print('Lobby answers:', u.urlopen('http://127.0.0.1:8099/ds/ping', timeout=5).read().decode())" || true
echo "IRC server: $(systemctl is-active ergochat 2>/dev/null || true)"
free -m | awk '/Mem:/ {print "Free memory: " $7 " MB of " $2 " MB"}'
