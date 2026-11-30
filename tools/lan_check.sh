#!/usr/bin/env bash
# Runs the two-player race test (tst_lan_race) on separate network stacks joined by virtual cables, as two PCs would be.
#   lan    (default) both PCs on one network: room discovery has to work over broadcast, nothing is on localhost
#   relay  no route between the PCs; both only reach a third machine running server/apex_relay_server.py
# Linux only; needs unprivileged user namespaces.
# Usage: tools/lan_check.sh [build-dir] [lan|relay]
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
bin="$(cd "${1:-build}" && pwd)/tests/tst_lan_race"
mode="${2:-lan}"
[ -x "$bin" ] || { echo "build tst_lan_race first: $bin not found" >&2; exit 2; }
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
unshare -Urnm --fork --pid --mount-proc bash -c '
set -euo pipefail
bin=$1; tmp=$2; mode=$3; repo=$4
mount -t tmpfs none /run
cable() { # ns1 dev1 ip1 ns2 dev2 ip2
    ip link add "$2" netns "$1" type veth peer name "$5" netns "$4"
    ip -n "$1" addr add "$3/24" brd + dev "$2"; ip -n "$4" addr add "$6/24" brd + dev "$5"
    ip -n "$1" link set "$2" up; ip -n "$4" link set "$5" up
}
for ns in hostpc joinpc server; do ip netns add $ns; ip -n $ns link set lo up; done
relay_host=""; relay_join=""
if [ "$mode" = relay ]; then
    cable hostpc va 10.77.1.1 server sa 10.77.1.2
    cable joinpc vb 10.77.2.1 server sb 10.77.2.2
    relay_host=10.77.1.2:7779; relay_join=10.77.2.2:7779
    ip netns exec server env PORT=7779 APEX_DB_PATH="$tmp/relay.db" APEX_PBKDF2_ITERATIONS=1000 \
        python3 "$repo/server/apex_relay_server.py" > "$tmp/relay.log" 2>&1 &
    sleep 1.5
else
    cable hostpc va 10.77.0.1 joinpc vb 10.77.0.2
fi
run() { # namespace role relay
    ip netns exec "$1" env HOME="$tmp/$2" XDG_CONFIG_HOME="$tmp/$2/config" XDG_DATA_HOME="$tmp/$2/data" \
        QT_QPA_PLATFORM=offscreen APEX_AUDIO=null APEX_CEREMONY=0 APEX_PBKDF2_ITERATIONS=1000 \
        APEX_DB_PATH="$tmp/$2.db" APEX_LAN_ROLE="$2" APEX_LAN_RELAY="$3" "$bin"
}
mkdir -p "$tmp/host" "$tmp/join"
run hostpc host "$relay_host" > "$tmp/host.log" 2>&1 & host=$!
sleep 2
status=0
run joinpc join "$relay_join" > "$tmp/join.log" 2>&1 || status=1
wait $host || status=1
for side in host join; do
    echo "--- $side ($mode)"; grep -E "PASS|FAIL|my time|finish line|Loc:|Actual|Expected|Totals" "$tmp/$side.log" || tail -20 "$tmp/$side.log"
done
exit $status
' _ "$bin" "$tmp" "$mode" "$repo"
