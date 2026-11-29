#!/bin/sh
# One step from your computer to a running server: copies server/ to the VPS over SSH and runs
# setup-debian.sh there (as root, or with sudo). Run it yourself; nothing calls it automatically.
#
#   server/deploy/deploy.sh root@203.0.113.10 --region EU     (one server per region: US, EU, AS)
#   server/deploy/deploy.sh admin@host --sudo --region US [--port 47200] [--no-firewall]
#
# Needs ssh + tar locally and an SSH login on the VPS. Afterwards from your computer:
#   build/server/opend2k-server --query HOST     (or nc -u) - see server/deploy/README.md
set -eu

[ $# -ge 1 ] || { sed -n '2,10p' "$0"; exit 1; }
TARGET="$1"; shift
SUDO=""
ARGS=""
while [ $# -gt 0 ]; do
    case "$1" in
        --sudo) SUDO="sudo"; shift ;;
        --port) ARGS="$ARGS --port $2"; shift 2 ;;
        --no-firewall) ARGS="$ARGS --no-firewall"; shift ;;
        --region) ARGS="$ARGS --region $2"; shift 2 ;;
        *) echo "unknown option $1" >&2; exit 1 ;;
    esac
done
SERVER_DIR="$(cd "$(dirname "$0")/.." && pwd)"

echo "== copying server/ to $TARGET:/tmp/opend2k-server-src"
tar -C "$SERVER_DIR" --exclude='build*' -czf - CMakeLists.txt common src tests deploy |
    ssh "$TARGET" 'rm -rf /tmp/opend2k-server-src && mkdir -p /tmp/opend2k-server-src && tar -xzf - -C /tmp/opend2k-server-src'
echo "== installing on $TARGET"
ssh -t "$TARGET" "cd /tmp/opend2k-server-src && $SUDO sh deploy/setup-debian.sh $ARGS"
