#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Marking a network as home through split-rock-admin, with a stand-in nmcli
# and a stand-in for inputOS's NetworkManager script that records its calls.
set -uo pipefail

admin="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/src/admin/split-rock-admin"
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
mkdir -p "$root/bin"
failed=0
home=0f1e2d3c-4b5a-6978-8796-a5b4c3d2e1f0
vpn=11111111-2222-3333-4444-555555555555
open=22222222-2222-3333-4444-555555555555
wired=33333333-2222-3333-4444-555555555555
name="Home: 5G"

cat > "$root/bin/nmcli" <<'S'
#!/usr/bin/env bash
[ "$1 $2" = "--escape no" ] || exit 9
shift 2
h=0f1e2d3c-4b5a-6978-8796-a5b4c3d2e1f0 open=22222222-2222-3333-4444-555555555555 wired=33333333-2222-3333-4444-555555555555
case "$*" in
    "-g connection.type connection show $h"|"-g connection.type connection show $open") echo 802-11-wireless ;;
    "-g connection.type connection show $wired") echo 802-3-ethernet ;;
    "-g connection.type connection show 11111111-2222-3333-4444-555555555555") echo vpn ;;
    "-g connection.type connection show "*) exit 10 ;;
    "-g connection.id connection show $h") echo "Home: 5G" ;;
    "-g connection.id connection show $open") echo "Library" ;;
    "-g 802-11-wireless-security.key-mgmt connection show $h") echo wpa-psk ;;
    "-g 802-11-wireless-security.key-mgmt connection show $open") echo "" ;;
    "-g 802-11-wireless.ssid connection show $h") echo "Home" ;;
    "-g GENERAL.DEVICES connection show $h") [ -e "$ROOT/up" ] && echo wlan0 ;;
    "-g GENERAL.DEVICES connection show "*) ;;
    "-g IP4.ADDRESS device show wlan0") echo "192.168.1.23/24" ;;
    "-g IP6.ADDRESS device show wlan0") echo 'fe80::1234/64 | 2a02:8070::5/64' ;;
esac
S
# The script gets a clean environment (env -i), so it writes where it lives.
cat > "$root/hook" <<S
#!/usr/bin/env bash
echo "\$1 \$2 uuid=\$CONNECTION_UUID 4=\${IP4_ADDRESS_0-} 6a=\${IP6_ADDRESS_0-} 6b=\${IP6_ADDRESS_1-} ROOT=\${ROOT-none}" >> "$root/calls"
S
chmod +x "$root"/bin/* "$root/hook"

fresh() {
    rm -rf "$root/etc" "$root/calls" "$root/up"
    mkdir -p "$root/etc/inputos"
    printf '# list\n' > "$root/etc/inputos/home-networks"
}
job() {
    env -u PKEXEC_UID -u SPLIT_ROCK_REGISTER_UID ROOT="$root" PATH="$root/bin:$PATH" \
        SPLIT_ROCK_ADMIN_ETC="$root/etc" SPLIT_ROCK_ADMIN_NMHOOK="$root/hook" \
        sh "$admin" home-network "$@" > "$root/said" 2>&1
}
check() { # WHAT COMMAND...
    local what=$1
    shift
    if "$@"; then echo "ok: $what"; else echo "FAILED: $what"; failed=1; cat "$root/said"; fi
}
refused() { ! job "$@"; }

fresh
check "on adds a saved Wi-Fi network" job on "$home" "$name"
check "it is listed once, with its network name" test "$(grep -cx "$home 486f6d65" "$root/etc/inputos/home-networks")" = 1
check "on again lists it still once" job on "$home" "$name"
check "still once" test "$(grep -c "^$home " "$root/etc/inputos/home-networks")" = 1
check "the comment line stays" grep -qx '# list' "$root/etc/inputos/home-networks"
check "not up: the script isn't run" test ! -e "$root/calls"

fresh
touch "$root/up"
check "on while it is up" job on "$home" "$name"
check "the script runs for its interface with its addresses, and nothing of the caller's" \
    grep -qx "wlan0 up uuid=$home 4=192.168.1.23/24 6a=fe80::1234/64 6b=2a02:8070::5/64 ROOT=none" "$root/calls"
check "off takes it off" job off "$home" "$name"
check "not listed" bash -c "! grep -q $home '$root/etc/inputos/home-networks'"
check "and the script runs again, to close" test "$(wc -l < "$root/calls")" = 2

fresh
check "a VPN is refused" refused on "$vpn" Work
check "a wired network is refused (its UUID follows any cable)" refused on "$wired" Wired
check "an open Wi-Fi network is refused" refused on "$open" Library
check "a name that isn't the network's is refused" refused on "$home" "Cafe"
check "a name with a line break is refused" refused on "$home" "$(printf 'Home\nx')"
check "a UUID with a line break is refused" refused on "$(printf '%s\nx' "$home")" "$name"
check "nothing listed" bash -c "! grep -q 1111 '$root/etc/inputos/home-networks'"
check "an unknown network is refused" refused on aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee X
check "a malformed UUID is refused" refused on "$home; reboot" "$name"
check "upper case is refused" refused on 0F1E2D3C-4B5A-6978-8796-A5B4C3D2E1F0 "$name"
check "a wrong switch is refused" refused yes "$home" "$name"

rm -f "$root/etc/inputos/home-networks"
check "not inputOS: refused" refused on "$home" "$name"

exit $failed
