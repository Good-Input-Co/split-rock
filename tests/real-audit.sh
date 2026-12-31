#!/bin/sh
# Runs Protector's real-kernel audit test: as root, with auditd running and
# btrfs-progs installed. Makes a small btrfs disk with a home and a log
# compartment, a wallet with a second hard name, and a file in the log
# compartment that shares the wallet's inode number, then runs the test.
set -eu
build=${1:-build/verify}
work=$(mktemp -d)
trap 'umount "$work/home" "$work/log" "$work/top" 2>/dev/null || true; rm -rf "$work"' EXIT
truncate -s 300M "$work/disk"
mkfs.btrfs -q "$work/disk"
mkdir "$work/top" "$work/home" "$work/log"
mount -o loop "$work/disk" "$work/top"
btrfs -q subvolume create "$work/top/@home"
btrfs -q subvolume create "$work/top/@log"
mount -o loop,subvol=@home "$work/disk" "$work/home"
mount -o loop,subvol=@log "$work/disk" "$work/log"
home="$work/home/test"
mkdir -p "$home/.local/share/kwalletd"
echo salt > "$home/.local/share/kwalletd/kdewallet.salt"
ln "$home/.local/share/kwalletd/kdewallet.salt" "$home/salt-link"
want=$(stat -c %i "$home/.local/share/kwalletd/kdewallet.salt")
n=0
while :; do
    n=$((n + 1))
    : > "$work/log/f$n"
    [ "$(stat -c %i "$work/log/f$n")" -lt "$want" ] || break
done
[ "$(stat -c %i "$work/log/f$n")" -eq "$want" ]
# Each read alone, for thirty seconds: through the link, then of the
# same-numbered file, which is how Discover's Flatpak files met the watch.
for read in link collision; do
    SPLIT_ROCK_REAL_AUDIT_HOME="$home" SPLIT_ROCK_REAL_AUDIT_COLLISION="$work/log/f$n" SPLIT_ROCK_REAL_AUDIT_READ=$read \
        dbus-run-session -- "$build/tests/test_register" theRegistersOwnLooksNeverFeedTheWatch
done
# Moved away and read under another name: the move is said.
SPLIT_ROCK_REAL_AUDIT_HOME="$home" dbus-run-session -- "$build/tests/test_register" aSecretMovedAwayIsSaid
