#!/bin/bash
# Captures what macOS Screen Sharing's private picture encodings (1000-1002)
# carry, one connection each (README.md). The password comes from the
# keyring when it's stored there (once, by hand):
#   secret-tool store --label "Screen Sharing" service apple-screen-sharing host <host> user <user>
# else it's asked for. Never stored by this script, never printed.
#   ./probe.sh <host>[:port] <user>
# Captures go to $RFB_CAPTURE_DIR (default: ./captures).
set -u
cd "$(dirname "$0")"
[ -x rfbprobe ] && [ rfbprobe -nt main.go ] || go build -o rfbprobe . || exit 1
[ $# -eq 2 ] || { echo "usage: $0 <host>[:port] <user>"; exit 2; }
addr=$1; host=${addr%:*}; [ "$host" = "$addr" ] && addr="$addr:5900"
u=$2
p=$(secret-tool lookup service apple-screen-sharing host "$host" user "$u" 2>/dev/null || true)
if [ -z "$p" ]; then
  [ -r /dev/tty ] || { echo "No password in the keyring and no terminal to ask on."; exit 1; }
  read -rsp "Password for $u@$host: " p </dev/tty; echo
fi
[ -n "$p" ] || { echo "No password."; exit 1; }
export RFB_CAPTURE_DIR=${RFB_CAPTURE_DIR:-$PWD/captures}; mkdir -p "$RFB_CAPTURE_DIR"; chmod 700 "$RFB_CAPTURE_DIR"
std="16,7,6,5,1,0,-223,-239"
for e in ${ENCODINGS:-1000 1001 1002}; do
  echo "=== $e"
  RFB_USER="$u" RFB_PASS="$p" RFB_ENCS="$e,$std" ./rfbprobe "$addr" 2>&1 | grep -vE "^(server|security|offering|auth|desktop)"
  sleep 2
done
echo "=== done; captures in $RFB_CAPTURE_DIR"
