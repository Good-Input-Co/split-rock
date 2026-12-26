#!/bin/sh
# Pulls a drive out halfway through a backup on real file systems: as root, by
# hand, with restic, btrfs-progs and ntfs-3g installed. Nothing is backed up
# but made-up files, and the drives are disk images.
#
#   tests/real-backup.sh [ext4|btrfs|ntfs...]
#
# The disk image is copied while the second backup is being written, which is
# what a drive holds at the moment it is pulled out. The copy is then opened as
# if it were plugged back in: the first backup has to come back whole on another
# home, and the next backup has to finish.
set -eu
engine=$(realpath "$(dirname "$0")/../src/backup/split-rock-backup")
work=$(mktemp -d /tmp/real-backup-XXXXXX)
chmod 755 "$work"
trap 'umount -l "$work"/*/usb 2>/dev/null || true; rm -rf --one-file-system "$work"' EXIT

# as ACCOUNT HOME COMMAND...: the engine, run by an account of that number.
as() {
    who=$1 home=$2
    shift 2
    setpriv --reuid "$who" --regid "$who" --clear-groups env -i PATH="$PATH" HOME="$home" \
        SPLIT_ROCK_BACKUP_MADE_UP=1 SPLIT_ROCK_RESTIC="$work/restic" "$engine" "$@"
}

plug_in() {
    case $1 in
    ntfs) mount -t ntfs-3g -o loop,uid=1000,gid=1000 "$2" "$3" ;;
    *) mount -o loop "$2" "$3" ;;
    esac
}

# Slow enough to be caught halfway.
printf '#!/bin/sh\nexec %s --limit-upload 20000 "$@"\n' "$(command -v restic)" > "$work/restic"
chmod 755 "$work/restic"

[ $# -gt 0 ] || set -- ext4 btrfs ntfs
for kind in "$@"; do
    at="$work/$kind" usb="$work/$kind/usb" one="$work/$kind/one" other="$work/$kind/other"
    mkdir -p "$usb" "$one/Documents" "$other"
    truncate -s 600M "$at/disk"
    case $kind in
    ntfs) mkfs.ntfs -q -Q -F "$at/disk" ;;
    *) "mkfs.$kind" -q "$at/disk" ;;
    esac
    plug_in "$kind" "$at/disk" "$usb"
    [ "$kind" = ntfs ] || chown 1000:1000 "$usb"
    head -c 3000000 /dev/urandom > "$one/Documents/photo.jpg"
    echo first > "$one/Documents/letter.txt"
    cp -r "$one/Documents" "$at/was"
    chown -R 1000:1000 "$one" "$other"

    echo "made-up password" | as 1000 "$one" start "$usb" > /dev/null
    as 1000 "$one" run > /dev/null
    sync -f "$usb"
    backup=$(ls -d "$usb"/Backups/*)

    head -c 120000000 /dev/urandom > "$one/Documents/film.mkv"
    echo second > "$one/Documents/letter.txt"
    before=$(du -sm "$usb" | cut -f1)
    as 1000 "$one" run > "$at/second" 2>&1 &
    second=$!
    tries=0
    until [ "$(du -sm "$usb" | cut -f1)" -ge $((before + 40)) ]; do
        tries=$((tries + 1))
        [ "$tries" -lt 300 ] || { echo "$kind: the second backup never got going"; exit 1; }
        sleep 0.1
    done
    cp --sparse=always "$at/disk" "$at/pulled"
    ! grep -q '"done": true' "$at/second" || { echo "$kind: the second backup was over too soon"; exit 1; }
    umount -l "$usb"
    wait "$second" || true
    grep -q '"error": "unplugged"' "$at/second" || { echo "$kind: not told as unplugged"; tail -1 "$at/second"; exit 1; }

    plug_in "$kind" "$at/pulled" "$usb"
    echo "made-up password" | as 1000 "$other" restore "$backup" latest > "$at/back"
    diff -r "$at/was" "$other/Documents"
    as 1000 "$one" run > "$at/third" || { echo "$kind: the next backup failed"; tail -1 "$at/third"; exit 1; }
    as 1000 "$one" check all > /dev/null
    rm -r "$other/Documents"
    echo "made-up password" | as 1000 "$other" restore "$backup" latest > "$at/back"
    diff -r "$one/Documents" "$other/Documents"

    # Where the drive keeps Linux's owners, another account is told so.
    if [ "$kind" != ntfs ]; then
        mkdir "$at/third-home"
        chown 1001:1001 "$at/third-home"
        ! echo "made-up password" | as 1001 "$at/third-home" dates "$backup" > "$at/shut"
        grep -q '"error": "shut"' "$at/shut"
    fi
    umount "$usb"
    echo "$kind: pulled out halfway; the first backup came back whole and the next one finished."
done
