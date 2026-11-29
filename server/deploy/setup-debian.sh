#!/bin/sh
# Installs opend2k-server on a fresh Debian 12 / Ubuntu 22.04+ VPS (run as root, from the copied
# server/ folder; deploy.sh does the copying and runs this). Safe to run again: it rebuilds, keeps
# an existing /etc/opend2k-server.conf and restarts the service.
#
#   sh deploy/setup-debian.sh --region EU [--port 47200] [--no-firewall]
#
# Steps: build tools -> build + test -> user "opend2k" -> /usr/local/bin/opend2k-server,
# /etc/opend2k-server.conf, the systemd unit -> firewall (ufw: SSH stays open, UDP port opened) ->
# enable + start -> status query.
set -eu

PORT=47200
FIREWALL=1
REGION=
while [ $# -gt 0 ]; do
    case "$1" in
        --port) PORT="$2"; shift 2 ;;
        --no-firewall) FIREWALL=0; shift ;;
        --region) REGION="$2"; shift 2 ;;
        *) echo "unknown option $1" >&2; exit 1 ;;
    esac
done

if [ "$(id -u)" != "0" ]; then
    echo "run as root (sudo sh deploy/setup-debian.sh)" >&2
    exit 1
fi
HERE="$(cd "$(dirname "$0")/.." && pwd)"   # the server/ folder
cd "$HERE"
[ -f CMakeLists.txt ] && [ -d common ] && [ -d src ] || { echo "run from the copied server/ folder" >&2; exit 1; }

echo "== build tools"
export DEBIAN_FRONTEND=noninteractive
apt-get update -q
apt-get install -y -q --no-install-recommends g++ cmake ninja-build ca-certificates

echo "== build + unit tests"
rm -rf /tmp/opend2k-server-build
cmake -S . -B /tmp/opend2k-server-build -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build /tmp/opend2k-server-build
/tmp/opend2k-server-build/server_test

echo "== install"
id opend2k >/dev/null 2>&1 || useradd --system --no-create-home --home-dir /nonexistent --shell /usr/sbin/nologin opend2k
install -m 0755 /tmp/opend2k-server-build/opend2k-server /usr/local/bin/opend2k-server
strip /usr/local/bin/opend2k-server 2>/dev/null || true
if [ ! -f /etc/opend2k-server.conf ]; then
    install -m 0644 deploy/opend2k-server.conf /etc/opend2k-server.conf
    sed -i "s/^port = .*/port = $PORT/" /etc/opend2k-server.conf
else
    echo "(keeping the existing /etc/opend2k-server.conf)"
fi
if [ -n "$REGION" ]; then
    sed -i "s/^region *=.*/region = $REGION/" /etc/opend2k-server.conf
fi
grep -q '^region *= *[A-Za-z0-9]' /etc/opend2k-server.conf || echo "note: no region set in /etc/opend2k-server.conf (room codes get no region prefix)"
install -m 0644 deploy/opend2k-server.service /etc/systemd/system/opend2k-server.service
rm -rf /tmp/opend2k-server-build

if [ "$FIREWALL" = "1" ]; then
    echo "== firewall (ufw): SSH + UDP $PORT"
    apt-get install -y -q --no-install-recommends ufw
    ufw allow OpenSSH >/dev/null 2>&1 || ufw allow 22/tcp
    ufw allow "$PORT/udp"
    ufw --force enable
    ufw status
fi

echo "== service"
systemctl daemon-reload
systemctl enable opend2k-server >/dev/null
systemctl restart opend2k-server
sleep 1
systemctl --no-pager --lines=5 status opend2k-server || true
echo "== status query"
/usr/local/bin/opend2k-server --query "127.0.0.1:$PORT"
echo "opend2k-server is running on UDP $PORT."
