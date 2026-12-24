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

cat > "$root/bin/nmcli" <<'S'
#!/usr/bin/env bash
case "$*" in
    "-g connection.type connection show 0f1e2d3c-4b5a-6978-8796-a5b4c3d2e1f0") echo 802-11-wireless ;;
    "-g connection.type connection show 11111111-2222-3333-4444-555555555555") echo vpn ;;
    "-g connection.type connection show "*) exit 10 ;;
    "-g GENERAL.DEVICES connection show 0f1e2d3c-4b5a-6978-8796-a5b4c3d2e1f0") [ -e "$ROOT/up" ] && echo wlan0 ;;
    "-g GENERAL.DEVICES connection show "*) ;;
    "-g IP4.ADDRESS device show wlan0") echo "192.168.1.23/24" ;;
    "-g IP6.ADDRESS device show wlan0") echo 'fe80\:\:1234/64 | 2a02\:8070\:\:5/64' ;;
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
check "on adds a saved Wi-Fi network" job on "$home"
check "it is listed once" test "$(grep -cx "$home" "$root/etc/inputos/home-networks")" = 1
check "on again lists it still once" job on "$home"
check "still once" test "$(grep -cx "$home" "$root/etc/inputos/home-networks")" = 1
check "the comment line stays" grep -qx '# list' "$root/etc/inputos/home-networks"
check "not up: the script isn't run" test ! -e "$root/calls"

fresh
touch "$root/up"
check "on while it is up" job on "$home"
check "the script runs for its interface with its addresses, and nothing of the caller's" \
    grep -qx "wlan0 up uuid=$home 4=192.168.1.23/24 6a=fe80::1234/64 6b=2a02:8070::5/64 ROOT=none" "$root/calls"
check "off takes it off" job off "$home"
check "not listed" bash -c "! grep -qx $home '$root/etc/inputos/home-networks'"
check "and the script runs again, to close" test "$(wc -l < "$root/calls")" = 2

fresh
check "a VPN is refused" refused on "$vpn"
check "nothing listed" bash -c "! grep -q 1111 '$root/etc/inputos/home-networks'"
check "an unknown network is refused" refused on aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee
check "a malformed UUID is refused" refused on "$home; reboot"
check "upper case is refused" refused on 0F1E2D3C-4B5A-6978-8796-A5B4C3D2E1F0
check "a wrong switch is refused" refused yes $home

rm -f "$root/etc/inputos/home-networks"
check "not inputOS: refused" refused on $home

exit $failed
