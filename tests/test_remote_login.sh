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
cat > "$root/bin/systemctl" <<'S'
#!/usr/bin/env bash
case "$1" in
    enable) [ -e "$ROOT/wont-start" ] && exit 1; touch "$ROOT/running" ;;
    disable) rm -f "$ROOT/running" ;;
    is-active) [ -e "$ROOT/running" ] && [ "${*: -1}" = sshd.service ] ;;
esac
S
printf '#!/bin/sh\nexit 0\n' > "$root/bin/ssh-keygen"
chmod +x "$root"/bin/*

fresh() {
    rm -rf "${root:?}/etc" "$root/running" "$root/wont-start"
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

exit $failed
