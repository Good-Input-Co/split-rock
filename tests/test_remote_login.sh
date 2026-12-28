#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Remote login, switched on and off through split-rock-admin, with a stand-in
# SSH server, firewall and systemctl and settings folders of the test's own.
set -uo pipefail

admin="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/src/admin/split-rock-admin"
# Without a folder of its own the paths below would be the computer's own /etc.
root=$(mktemp -d) && [ -n "$root" ] || exit 1
trap 'rm -rf "$root"' EXIT
mkdir -p "$root/bin" "$root/units"
touch "$root/units/sshd.service"
failed=0

# The settings the way sshd reads them: the first value found for each.
cat > "$root/bin/sshd" <<'S'
#!/usr/bin/env bash
[ "$1" = -t ] && exit 0
cat "$ROOT"/etc/ssh/sshd_config.d/*.conf "$ROOT/etc/ssh/sshd_config" 2>/dev/null | awk '
    BEGIN { v["passwordauthentication"] = "yes"; v["kbdinteractiveauthentication"] = "yes"; v["permitrootlogin"] = "prohibit-password" }
    tolower($1) == "match" { exit }
    (tolower($1) in v) && !(tolower($1) in seen) { seen[tolower($1)] = 1; v[tolower($1)] = $2 }
    END { for (k in v) print k, v[k] }'
S
# The rules it holds, one a line, as "ufw status" shows them.
cat > "$root/bin/ufw" <<'S'
#!/usr/bin/env bash
rules="$ROOT/rules"
case "$*" in
    status) echo "Status: active"; cat "$rules" ;;
    "limit 22/tcp") grep -q '^22/tcp ' "$rules" || echo "22/tcp                     LIMIT       Anywhere" >> "$rules" ;;
    "delete limit 22/tcp") sed -i '/^22\/tcp /d' "$rules" ;;
esac
S
# Like systemctl, it does nothing at all when a unit named doesn't exist.
cat > "$root/bin/systemctl" <<'S'
#!/usr/bin/env bash
for unit in "${@:2}"; do
    case "$unit" in -*) continue ;; esac
    [ -e "$ROOT/units/$unit" ] || { echo "Failed to $1 unit: Unit $unit does not exist" >&2; exit 1; }
done
case "$1" in
    enable) [ -e "$ROOT/wont-start" ] && exit 1; touch "$ROOT/running" "$ROOT/enabled" ;;
    disable) [ -e "$ROOT/wont-stop" ] && exit 1; rm -f "$ROOT/running" "$ROOT/enabled" ;;
    is-active) [ -e "$ROOT/running" ] && [ "${*: -1}" = sshd.service ] ;;
    is-enabled) [ -e "$ROOT/enabled" ] && [ "${*: -1}" = sshd.service ] && echo enabled || echo disabled ;;
esac
S
printf '#!/bin/sh\nexit 0\n' > "$root/bin/ssh-keygen"
chmod +x "$root"/bin/*

fresh() {
    rm -rf "${root:?}/etc" "$root/running" "$root/enabled" "$root/wont-start" "$root/wont-stop"
    mkdir -p "$root/etc/ssh/sshd_config.d"
    : > "$root/etc/ssh/sshd_config"
    : > "$root/rules"
}
remote() {
    env -u PKEXEC_UID -u SPLIT_ROCK_REGISTER_UID ROOT="$root" PATH="$root/bin:$PATH" \
        SPLIT_ROCK_ADMIN_ETC="$root/etc" SPLIT_ROCK_ADMIN_UNITS="$root/units" \
        sh "$admin" remote-login "$1" > "$root/said" 2>&1
}
check() { # WHAT COMMAND...
    local what=$1
    shift
    if "$@"; then echo "ok: $what"; else echo "FAILED: $what"; failed=1; fi
}
no() { ! "$@"; }
own="$root/etc/ssh/sshd_config.d/00-split-rock.conf"

fresh
remote on
check "it switches on" grep -qx "Remote login is on, with keys only." "$root/said"
check "its port is open" grep -q '^22/tcp ' "$root/rules"
remote off
check "off closes the port it opened" no grep -q '^22/tcp ' "$root/rules"
check "off takes its settings away" test ! -e "$own"

fresh
remote on
remote on
remote off
check "switched on twice, off still closes the port it opened" no grep -q '^22/tcp ' "$root/rules"

fresh
echo "22/tcp                     ALLOW       Anywhere" > "$root/rules"
remote on
remote on
remote off
check "a rule the person made is left alone" grep -q '^22/tcp ' "$root/rules"

for refusal in sorted-first match wont-start; do
    fresh
    remote on
    cp "$own" "$root/first"
    case $refusal in
        sorted-first) echo "PasswordAuthentication yes" > "$root/etc/ssh/sshd_config.d/00-a.conf" ;;
        match) printf 'Match Address 10.0.0.0/8\n    PasswordAuthentication yes\n' > "$root/etc/ssh/sshd_config" ;;
        wont-start) touch "$root/wont-start" ;;
    esac
    check "refused while on ($refusal): it says so" no remote on
    check "refused while on ($refusal): its settings stay" cmp -s "$own" "$root/first"
    check "refused while on ($refusal): it doesn't claim to be off" no grep -q "stays off" "$root/said"
    fresh
    case $refusal in
        sorted-first) echo "PasswordAuthentication yes" > "$root/etc/ssh/sshd_config.d/00-a.conf" ;;
        match) printf 'Match Address 10.0.0.0/8\n    PasswordAuthentication yes\n' > "$root/etc/ssh/sshd_config" ;;
        wont-start) touch "$root/wont-start" ;;
    esac
    check "refused while off ($refusal): it says so" no remote on
    check "refused while off ($refusal): it leaves nothing behind" test ! -e "$own"
    check "refused while off ($refusal): the port stays shut" no grep -q '^22/tcp ' "$root/rules"
done

# Arch's openssh has no sshd.socket: off still stops the server (0.2.test3 R6).
fresh
remote on
remote off
check "off with no socket unit says it's off" grep -q "Remote login is off" "$root/said"
check "off with no socket unit stops the server" test ! -e "$root/running"
check "off with no socket unit doesn't start it again" test ! -e "$root/enabled"
# Where there is one, it stops too.
fresh
touch "$root/units/sshd.socket"
remote on
remote off
check "off with a socket unit stops the server" test ! -e "$root/running"
rm -f "$root/units/sshd.socket"
# A server that won't stop keeps its keys-only settings and the firewall's rule.
fresh
remote on
touch "$root/wont-stop"
check "a server that won't stop: it says so" no remote off
check "a server that won't stop: still keys only" test -e "$own"
check "a server that won't stop: the firewall's rule stays" grep -q '^22/tcp ' "$root/rules"

exit $failed
