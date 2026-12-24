#!/bin/bash
# Removes everything install.sh added. Run with: sudo bash /opt/dc99-strikers/uninstall.sh
[ "$(id -u)" = 0 ] || { echo "Please run it with sudo"; exit 1; }
systemctl disable --now dc99-strikers
rm -rf /etc/systemd/system/dc99-strikers.service /opt/dc99-strikers /var/lib/dc99-strikers
systemctl daemon-reload
userdel dc99strikers
echo "DC99 Online server removed."
