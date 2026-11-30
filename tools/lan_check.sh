#!/usr/bin/env bash
# Runs the two-player race test on two separate network stacks joined by a virtual cable, so room discovery has to
# work over the network (nothing is reachable on localhost). Linux only; needs unprivileged user namespaces.
# Usage: tools/lan_check.sh [build-dir]
set -euo pipefail
bin="$(cd "${1:-build}" && pwd)/tests/tst_lan_race"
[ -x "$bin" ] || { echo "build tst_lan_race first: $bin not found" >&2; exit 2; }
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
unshare -Urnm bash -c '
set -euo pipefail
bin=$1; tmp=$2
mount -t tmpfs none /run
ip netns add hostpc; ip netns add joinpc
ip link add va netns hostpc type veth peer name vb netns joinpc
ip -n hostpc addr add 10.77.0.1/24 brd + dev va
ip -n joinpc addr add 10.77.0.2/24 brd + dev vb
ip -n hostpc link set lo up; ip -n hostpc link set va up
ip -n joinpc link set lo up; ip -n joinpc link set vb up
run() {
    ip netns exec "$1" env HOME="$tmp/$2" XDG_CONFIG_HOME="$tmp/$2/config" XDG_DATA_HOME="$tmp/$2/data" \
        QT_QPA_PLATFORM=offscreen APEX_AUDIO=null APEX_CEREMONY=0 APEX_PBKDF2_ITERATIONS=1000 \
        APEX_DB_PATH="$tmp/$2.db" APEX_LAN_ROLE="$2" "$bin"
}
mkdir -p "$tmp/host" "$tmp/join"
run hostpc host > "$tmp/host.log" 2>&1 & host=$!
sleep 2
status=0
run joinpc join > "$tmp/join.log" 2>&1 || status=1
wait $host || status=1
for side in host join; do
    echo "--- $side"; grep -E "PASS|FAIL|my time|finish line|Loc:|Actual|Expected|Totals" "$tmp/$side.log" || tail -20 "$tmp/$side.log"
done
exit $status
' _ "$bin" "$tmp"
