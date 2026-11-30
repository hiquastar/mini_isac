#!/usr/bin/env bash
# Turn the server laptop into a WiFi hotspot called ISAC_LAB.
# Usage: ./scripts/start_ap.sh <wifi-interface> <password>
# Find the interface name with: nmcli device status
set -euo pipefail

IFACE="${1:-}"
PASS="${2:-}"

if [ -z "$IFACE" ] || [ -z "$PASS" ]; then
    echo "usage: $0 <wifi-interface> <password>" >&2
    echo "find the interface with: nmcli device status" >&2
    exit 1
fi
if [ "${#PASS}" -lt 8 ]; then
    echo "the password needs at least 8 characters" >&2
    exit 1
fi

# The card must support AP (access point) mode to host a hotspot.
if ! iw list | grep -A 15 "Supported interface modes" | grep -q "\* AP$"; then
    echo "this WiFi card does not support AP mode, so it cannot be a hotspot" >&2
    exit 1
fi

echo "Starting hotspot ISAC_LAB on $IFACE. This drops any WiFi connection on $IFACE."
nmcli device wifi hotspot ifname "$IFACE" ssid ISAC_LAB password "$PASS"

sleep 2
IP=$(ip -4 addr show "$IFACE" | awk '/inet /{print $2}' | cut -d/ -f1)
echo "Hotspot is up. Server IP: ${IP:-unknown} (usually 10.42.0.1)"
echo "Start the server with: ./build/isac_server --iface $IFACE"
echo "Stop the hotspot with: nmcli connection down Hotspot"
