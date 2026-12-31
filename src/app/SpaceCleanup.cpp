// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/SpaceCleanup.h"

#include "app/AppInstall.h"
#include "app/PackageNames.h"
#include "app/Product.h"
#include "app/RestorePoints.h"

#include <QDateTime>
#include <QLocale>
#include <QMap>
#include <QDebug>
#include <QRegularExpression>
#include <QSet>
#include <QVariantMap>

#include <algorithm>
#include <utility>

namespace splitrock {

namespace {

// Run as the person: each section starts with a line "@@ name". Nothing here
// changes anything; paccache's dry runs only count. The parts nothing uses
// come from split-rock-admin's own list (its unused job), the same one it
// removes from, so what building software needs is never among them.
const QString LookScript = QStringLiteral(R"SH(export LANG=C LC_ALL=C
echo "@@ disk"
df -Pk / 2>/dev/null | awk 'NR==2 {print $2, $4}'
echo "@@ pkgcache"
files=
if command -v paccache >/dev/null 2>&1; then
    files=$(for keep in -dvk1 -dvuk0; do paccache "$keep" 2>/dev/null; done)
    # Each copy it would clear, as "file BYTES NAME", then its total.
    printf '%s\n' "$files" | while IFS= read -r line; do
        f=$(printf '%s\n' "$line" | grep -oE '[^ /]+\.pkg\.tar(\.[a-z0-9]+)?' | head -n 1)
        if [ -n "$f" ]; then
            echo "file $(stat -c %s "/var/cache/pacman/pkg/$f" 2>/dev/null || echo -1) $f"
        else
            printf '%s\n' "$line"
        fi
    done
fi
@UNFINISHED@
echo "@@ installed"
[ -n "$files" ] && pacman -Q 2>/dev/null
echo "@@ launchers"
# Each package with an old copy, by the name its launcher gives it.
printf '%s\n' "$files" | grep -oE '[^ /]+\.pkg\.tar' | sed -E 's/-[^-]+-[^-]+-[^-]+\.pkg\.tar$//' | @LAUNCHERS@
echo "@@ journal"
journalctl --disk-usage 2>/dev/null
echo "@@ journalfiles"
find /var/log/journal -type f -name '*@*.journal*' -printf '%T@ %s %f\n' 2>/dev/null | sort -n
echo "@@ crashes"
find /var/lib/systemd/coredump -type f -printf '%s %T@ %f\n' 2>/dev/null
echo "@@ cache"
find "$HOME/.cache" -type f -atime +30 ! -path "$HOME/.cache/split-rock/*" ! -path "$HOME/.cache/paru/*" \
    ! -path "$HOME/.cache/yay/*" -printf '%s %P\n' 2>/dev/null
echo "@@ cacheuse"
# A drive mounted noatime, as some systems set theirs, never records that a
# file was opened, so the list above is by age there and not by use.
findmnt -no OPTIONS -T "$HOME/.cache" 2>/dev/null
echo "@@ builds"
for d in "$HOME/.cache/paru/clone" "$HOME/.cache/yay" "$HOME/.cache/split-rock/aur"; do
    [ -d "$d" ] && printf '%s %s\n' "$(du -sk "$d" 2>/dev/null | cut -f1)" "${d#"$HOME"/}"
done
@TRASH@
echo "@@ apps"
command -v flatpak >/dev/null 2>&1 && printf 'n\n' | flatpak uninstall --unused 2>/dev/null
echo "@@ restorefree"
# Whether the restore points can be counted without a password, as Restore
# points reads them; pkcheck asks without showing a prompt.
command -v snapper >/dev/null 2>&1 && [ -f /etc/snapper/configs/root ] && command -v pkcheck >/dev/null 2>&1 \
    && pkcheck --action-id io.github.carlsonjm.splitrock.admin.restore-list --process $$ >/dev/null 2>&1 \
    && echo yes
echo "@@ root"
findmnt -no OPTIONS / 2>/dev/null
cat /proc/cmdline 2>/dev/null
echo "@@ end"
)SH");

// What is in the trash, which the card looks at again before emptying it.
const QString TrashScript = QStringLiteral(R"SH(# Emptying the trash empties every drive's, as the desktop shows them in one
# list, so each drive's own is counted with the one at home and its things
# named with the drive they are on. A drive that doesn't answer is passed over.
uid=$(id -u)
trashes() {
    [ -d "$HOME/.local/share/Trash/files" ] && echo "$HOME/.local/share/Trash"
    { if [ -n "$SPLIT_ROCK_DRIVES" ]; then echo "$SPLIT_ROCK_DRIVES"; else findmnt -nlo TARGET 2>/dev/null; fi; } \
        | sort -u | while IFS= read -r drive; do
        for t in "${drive%/}/.Trash-$uid" "${drive%/}/.Trash/$uid"; do
            timeout -k 1 3 test -d "$t/files" && printf '%s\n' "$t"
        done
    done
}
found=$(trashes)
# Every thing by its place, read before the sizes: one put in while they are
# counted is then new to the look taken again before emptying.
echo "@@ trashplaces"
printf '%s\n' "$found" | while IFS= read -r t; do
    [ -n "$t" ] && find "$t/files" -mindepth 1 -maxdepth 1 -print 2>/dev/null
done
echo "@@ trash"
printf '%s\n' "$found" | while IFS= read -r t; do
    [ -n "$t" ] || continue
    kb=$(du -sk -- "$t" 2>/dev/null | cut -f1)
    printf '%s %s\n' "${kb:-0}" "$(ls -A -- "$t/files" | wc -l)"
done
echo "@@ trashfiles"
printf '%s\n' "$found" | while IFS= read -r t; do
    [ -n "$t" ] || continue
    drive=
    case $t in "$HOME"/*) ;; *) drive=${t%/.Trash*}; drive=" on ${drive##*/}" ;; esac
    [ "$drive" = " on " ] && drive=" on the system drive"
    for f in "$t/files"/* "$t/files"/.[!.]* "$t/files"/..?*; do
        [ -e "$f" ] || [ -L "$f" ] || continue
        printf '%s\t%s\n' "$(du -sk -- "$f" 2>/dev/null | cut -f1)" "${f##*/}$drive"
    done
done
echo "@@ trashend"
)SH");

// Folders pacman left from downloads it never finished, as "partial KB NAME":
// -1 for the size where the person can't look inside one (pacman's own
// download user keeps them closed). Only while pacman isn't running, and
// only those untouched for an hour, so a download still going, even one
// with a database of its own such as checkupdates', is never among them.
// The folders can be moved for a test.
const QString UnfinishedScript = QStringLiteral(R"SH(pkgcache=${SPLIT_ROCK_PKGCACHE:-/var/cache/pacman/pkg}
dblock=${SPLIT_ROCK_DBLOCK:-/var/lib/pacman/db.lck}
if [ ! -e "$dblock" ]; then
    find "$pkgcache" -mindepth 1 -maxdepth 1 -type d -name 'download-*' -mmin +60 -printf '%f\n' 2>/dev/null \
        | while IFS= read -r d; do
            kb=-1
            if [ -r "$pkgcache/$d" ] && [ -x "$pkgcache/$d" ]; then
                kb=$(du -sk -- "$pkgcache/$d" 2>/dev/null | cut -f1)
                [ -n "$kb" ] || kb=-1
            fi
            echo "partial $kb $d"
        done
fi
)SH");

// Run as the person: the jobs it names.
const QString PersonScript = QStringLiteral(R"SH(export LANG=C LC_ALL=C
for job in "$@"; do
    case $job in
        cache) echo "@@ step cache"
            find "$HOME/.cache" -type f -atime +30 ! -path "$HOME/.cache/split-rock/*" ! -path "$HOME/.cache/paru/*" \
                ! -path "$HOME/.cache/yay/*" -delete 2>/dev/null
            find "$HOME/.cache" -mindepth 1 -type d -empty ! -path "$HOME/.cache/split-rock*" ! -path "$HOME/.cache/paru*" \
                ! -path "$HOME/.cache/yay*" -delete 2>/dev/null ;;
        builds) echo "@@ step builds"
            rm -rf -- "$HOME/.cache/paru/clone" "$HOME/.cache/yay" "$HOME/.cache/split-rock/aur" ;;
        trash) echo "@@ step trash"
            if command -v ktrash6 >/dev/null 2>&1; then ktrash6 --empty
            elif command -v gio >/dev/null 2>&1; then gio trash --empty
            fi ;;
        apps) echo "@@ step apps"; flatpak uninstall --unused -y --noninteractive ;;
    esac
done
exit 0
)SH");

// The free space once the drive has written out what was deleted: a btrfs
// drive gives space back a moment after the files go.
const QString FreeScript = QStringLiteral("sync -f / 2>/dev/null; sleep 3; df -Pk / 2>/dev/null | awk 'NR==2 {print $4}'");

qint64 sumBytes(const QStringList &lines, int *count = nullptr)
{
    qint64 bytes = 0;
    int n = 0;
    for (const QString &line : lines) {
        bool ok = false;
        const qint64 b = line.section(QLatin1Char(' '), 0, 0).toLongLong(&ok);
        if (ok) {
            bytes += b;
            ++n;
        }
    }
    if (count)
        *count = n;
    return bytes;
}

// The most a row's list shows; the rest are counted.
constexpr int Longest = 300;

QStringList capped(QStringList list)
{
    if (list.size() > Longest) {
        const qsizetype more = list.size() - Longest;
        list = list.mid(0, Longest);
        list.append(QStringLiteral("and %1 more").arg(more));
    }
    return list;
}

// "Oct 15" from seconds since 1970, as find's %T@ prints them.
QString day(const QString &seconds)
{
    const QDateTime when = QDateTime::fromSecsSinceEpoch(static_cast<qint64>(seconds.toDouble()));
    return when.isValid() && seconds.toDouble() > 0 ? QLocale(QLocale::English).toString(when.date(), QStringLiteral("MMM d"))
                                                    : QString();
}

// "firefox 131.0-1" from "firefox-131.0-1-x86_64.pkg.tar.zst".
QString packageFile(const QString &file)
{
    const QStringList parts = file.section(QStringLiteral(".pkg.tar"), 0, 0).split(QLatin1Char('-'));
    if (parts.size() < 4)
        return file;
    return QStringLiteral("%1 %2-%3").arg(parts.mid(0, parts.size() - 3).join(QLatin1Char('-')),
                                          parts.at(parts.size() - 3), parts.at(parts.size() - 2));
}

// The package's name and its version from a cached file's name.
std::pair<QString, QString> nameAndVersion(const QString &file)
{
    const QStringList parts = file.section(QStringLiteral(".pkg.tar"), 0, 0).split(QLatin1Char('-'));
    if (parts.size() < 4)
        return {file, QString()};
    return {parts.mid(0, parts.size() - 3).join(QLatin1Char('-')),
            parts.at(parts.size() - 3) + QLatin1Char('-') + parts.at(parts.size() - 2)};
}

// "kwin_wayland" from "core.kwin_wayland.1000.<boot>.<pid>.<time>.zst",
// with systemd's \x2d escapes read back.
QString crashedApp(const QString &file)
{
    QString app = file.section(QLatin1Char('.'), 1, 1);
    static const QRegularExpression escaped(QStringLiteral(R"(\\x([0-9a-fA-F]{2}))"));
    QRegularExpressionMatch m;
    while ((m = escaped.match(app)).hasMatch())
        app.replace(m.capturedStart(), m.capturedLength(), QChar(m.captured(1).toInt(nullptr, 16)));
    return app.isEmpty() ? file : app;
}

QString line(const QString &name, qint64 kb, const QString &when = {})
{
    QStringList parts{name};
    if (kb >= 0)
        parts.append(Chore::size(kb));
    if (!when.isEmpty())
        parts.append(when);
    return parts.join(QStringLiteral(" · "));
}

// What each job's step line says the card is doing.
QString doing(const QString &id)
{
    static const QMap<QString, QString> words{
        {QStringLiteral("pkgcache"), QStringLiteral("Clearing old versions of installed apps")},
        {QStringLiteral("journal"), QStringLiteral("Trimming the system logs")},
        {QStringLiteral("crashes"), QStringLiteral("Clearing crash reports")},
        {QStringLiteral("orphans"), QStringLiteral("Removing parts nothing uses")},
        {QStringLiteral("cache"), QStringLiteral("Clearing old cache files")},
        {QStringLiteral("builds"), QStringLiteral("Clearing community apps' build files")},
        {QStringLiteral("trash"), QStringLiteral("Emptying the trash")},
        {QStringLiteral("apps"), QStringLiteral("Removing app parts nothing uses")},
        {QStringLiteral("restores"), QStringLiteral("Clearing older restore points")},
    };
    return words.value(id);
}

} // namespace

SpaceCleanup::SpaceCleanup(QObject *parent)
    : Chore(parent)
    , m_lookScript(QString(LookScript).replace(QStringLiteral("@LAUNCHERS@"), launcherNamesScript())
                       .replace(QStringLiteral("@UNFINISHED@"), UnfinishedScript)
                       .replace(QStringLiteral("@TRASH@"), TrashScript))
    , m_trashScript(QStringLiteral("export LANG=C LC_ALL=C\n") + TrashScript)
    , m_personScript(PersonScript)
    , m_freeScript(FreeScript)
    , m_yoursScript(AppInstall::yoursScript())
{
}

bool SpaceCleanup::busy() const
{
    return repairing() || stage() == QLatin1String("looking") || stage() == QLatin1String("clearing");
}

qint64 SpaceCleanup::readSize(const QString &text)
{
    static const QRegularExpression amount(QStringLiteral(R"(([\d.]+)\s*([KMGT])(i?B)?\b)"));
    const QRegularExpressionMatch m = amount.match(text);
    if (!m.hasMatch())
        return -1;
    bool ok = false;
    const double value = m.captured(1).toDouble(&ok);
    if (!ok)
        return -1;
    const QChar unit = m.captured(2).at(0);
    const double kb = unit == QLatin1Char('K') ? value
                    : unit == QLatin1Char('M') ? value * 1024
                    : unit == QLatin1Char('G') ? value * 1024 * 1024
                                               : value * 1024 * 1024 * 1024;
    return static_cast<qint64>(kb);
}

QString SpaceCleanup::unfinishedDownloadsScript()
{
    return UnfinishedScript;
}

SpaceCleanup::Look SpaceCleanup::readLook(const QString &output)
{
    const QMap<QString, QStringList> found = sections(output);
    Look look;
    const QStringList disk = found.value(QStringLiteral("disk")).value(0).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (disk.size() == 2) {
        look.diskKb = disk.at(0).toLongLong();
        look.freeKb = disk.at(1).toLongLong();
    }

    look.trash = found.value(QStringLiteral("trashplaces"));

    // paccache's dry runs: "==> finished dry run: 23 candidates (disk space saved: 1.2 GiB)".
    {
        static const QRegularExpression dry(QStringLiteral(R"(dry run: (\d+) candidates? \(disk space saved: ([^)]+)\))"));
        Item item{QStringLiteral("pkgcache"), QStringLiteral("Old versions of installed apps"),
                  QStringLiteral("Copies kept from earlier updates. The copy of each app you're using now always stays."),
                  0, 0, true, true, {}, QStringLiteral("teal")};
        // The version installed of each package, whose copy always stays.
        QMap<QString, QString> installed;
        for (const QString &text : found.value(QStringLiteral("installed"))) {
            const QStringList f = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (f.size() == 2)
                installed.insert(f.at(0), f.at(1));
        }
        const QMap<QString, QString> launchers = readLauncherNames(found.value(QStringLiteral("launchers")));
        struct Named {
            qint64 kb = 0;
            bool sized = true;
            int copies = 0;
            bool gone = true;
        };
        QMap<QString, Named> named;
        Named parts;
        QStringList partLines;
        QStringList seen;
        qint64 keptKb = 0;
        int kept = 0;
        Named partial;
        for (const QString &text : found.value(QStringLiteral("pkgcache"))) {
            if (text.startsWith(QLatin1String("partial "))) {
                const QString folder = text.section(QLatin1Char(' '), 2, -1);
                if (!folder.startsWith(QLatin1String("download-")) || folder.contains(QLatin1Char('/')) || seen.contains(folder))
                    continue;
                seen.append(folder);
                const qint64 kb = text.section(QLatin1Char(' '), 1, 1).toLongLong();
                partial.kb += std::max<qint64>(0, kb);
                partial.sized = partial.sized && kb >= 0;
                ++partial.copies;
                continue;
            }
            if (text.startsWith(QLatin1String("file "))) {
                const QString file = text.section(QLatin1Char(' '), 2);
                if (file.isEmpty() || seen.contains(file))
                    continue;
                seen.append(file);
                const qint64 bytes = text.section(QLatin1Char(' '), 1, 1).toLongLong();
                const qint64 kb = bytes < 0 ? -1 : bytes / 1024;
                const auto [package, version] = nameAndVersion(file);
                if (!version.isEmpty() && installed.value(package) == version) {
                    // The copy of what runs now: never listed, never cleared.
                    keptKb += std::max<qint64>(0, kb);
                    ++kept;
                    continue;
                }
                item.list.append(line(packageFile(file), kb));
                const QString name = packageName(package, launchers);
                Named &into = name.isEmpty() ? parts : named[name];
                if (name.isEmpty())
                    partLines.append(line(packageFile(file), kb));
                into.kb += std::max<qint64>(0, kb);
                into.sized = into.sized && kb >= 0;
                ++into.copies;
                into.gone = into.gone && !installed.contains(package);
                continue;
            }
            const QRegularExpressionMatch m = dry.match(text);
            if (!m.hasMatch())
                continue;
            item.count += m.captured(1).toInt();
            item.kb += std::max<qint64>(0, readSize(m.captured(2)));
        }
        // Without the list of what is installed, which copies are in use isn't
        // known: none is offered.
        if (item.count > 0 && !found.contains(QStringLiteral("launchers")) && !found.contains(QStringLiteral("end")))
            item.count = partial.copies = 0;
        else
            item.count = std::max(0, item.count - kept) + partial.copies;
        item.kb = std::max<qint64>(0, item.kb - keptKb) + partial.kb;
        item.list.sort(Qt::CaseInsensitive);
        item.list = capped(item.list);
        // By the names people know, biggest first; the system's own parts
        // last, in one line that opens to the full list.
        QList<std::pair<QString, Named>> byName(named.keyValueBegin(), named.keyValueEnd());
        std::stable_sort(byName.begin(), byName.end(), [](const auto &a, const auto &b) { return a.second.kb > b.second.kb; });
        for (const auto &[name, each] : byName) {
            const QString note = each.gone ? QStringLiteral("no longer installed")
                               : each.copies == 1 ? QStringLiteral("an older copy")
                                                  : QStringLiteral("%1 older copies").arg(each.copies);
            item.entries.append(QVariantMap{{QStringLiteral("name"), name},
                                            {QStringLiteral("note"), note},
                                            {QStringLiteral("size"), each.sized ? size(each.kb) : QString()}});
        }
        if (parts.copies > 0) {
            partLines.sort(Qt::CaseInsensitive);
            item.entries.append(QVariantMap{
                {QStringLiteral("name"), QStringLiteral("System parts")},
                {QStringLiteral("note"), parts.copies == 1 ? QStringLiteral("1 item") : QStringLiteral("%1 items").arg(parts.copies)},
                {QStringLiteral("size"), parts.sized || parts.kb > 0 ? size(parts.kb) : QString()},
                {QStringLiteral("parts"), capped(partLines).join(QLatin1Char('\n'))}});
        }
        // Downloads pacman began and never finished: one line, last. With
        // nothing else here the row is named for them, and with none of
        // them sized it says no size rather than 0 KB.
        if (partial.copies > 0 && item.count == partial.copies) {
            item.title = QStringLiteral("Unfinished app downloads");
            item.detail = QStringLiteral("Left by updates that stopped partway. Nothing installed uses them.");
            if (!partial.sized && partial.kb == 0)
                item.kb = -1;
        }
        if (partial.copies > 0) {
            const QString what = partial.copies == 1 ? QStringLiteral("1 item") : QStringLiteral("%1 items").arg(partial.copies);
            item.list.append(QStringLiteral("Unfinished downloads · ") + what);
            item.entries.append(QVariantMap{{QStringLiteral("name"), QStringLiteral("Unfinished downloads")},
                                            {QStringLiteral("note"), what},
                                            {QStringLiteral("size"), partial.sized || partial.kb > 0 ? size(partial.kb) : QString()}});
        }
        if (item.count > 0)
            look.items.append(item);
    }

    {
        Item item{QStringLiteral("orphans"), QStringLiteral("Parts nothing uses"),
                  QStringLiteral("Installed for an app since removed. Only the ones listed are removed, each by name. "
                                 "Tools and files for building software always stay."),
                  0, 0, true, false, found.value(QStringLiteral("orphans")), QStringLiteral("violet")};
        static const QRegularExpression name(QStringLiteral("^[a-z0-9@._+-]+$"));
        item.list.erase(std::remove_if(item.list.begin(), item.list.end(),
                                       [](const QString &n) { return !name.match(n).hasMatch(); }),
                        item.list.end());
        item.list.removeDuplicates();
        item.count = item.list.size();
        for (const QString &line : found.value(QStringLiteral("orphansize")))
            item.kb += std::max<qint64>(0, readSize(line));
        if (item.count > 0)
            look.items.append(item);
    }

    // "Archived and active journals take up 1.2G in the file system."; 200 MB stays.
    {
        const qint64 kb = readSize(found.value(QStringLiteral("journal")).join(QLatin1Char(' ')));
        const qint64 kept = 200 * 1024;
        if (kb > kept + 50 * 1024) {
            // Trimming takes the oldest finished log files until what is left
            // fits: those, as they are named for what they hold.
            QStringList list;
            qint64 left = kb;
            for (const QString &text : found.value(QStringLiteral("journalfiles"))) {
                if (left <= kept)
                    break;
                const QStringList f = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
                if (f.size() < 3)
                    continue;
                const qint64 fileKb = f.at(1).toLongLong() / 1024;
                const QString file = f.at(2);
                const QString whose = file.startsWith(QLatin1String("user-")) ? QStringLiteral("Your apps' log")
                                                                               : QStringLiteral("System log");
                list.append(line(whose, fileKb, day(f.at(0))));
                left -= fileKb;
            }
            look.items.append({QStringLiteral("journal"), QStringLiteral("System logs"),
                               QStringLiteral("Records of what the computer did. The most recent stay."),
                               kb - kept, 0, true, true, capped(list), QStringLiteral("amber")});
        }
    }

    {
        int count = 0;
        const qint64 bytes = sumBytes(found.value(QStringLiteral("crashes")), &count);
        QStringList list;
        for (const QString &text : found.value(QStringLiteral("crashes"))) {
            const QStringList f = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (f.size() >= 3)
                list.append(line(crashedApp(f.at(2)), f.at(0).toLongLong() / 1024, day(f.at(1))));
        }
        if (count > 0)
            look.items.append({QStringLiteral("crashes"), QStringLiteral("Crash reports"),
                               QStringLiteral("Saved when an app crashed. Only needed to report that crash."),
                               bytes / 1024, count, true, true, capped(list), QStringLiteral("coral")});
    }

    {
        int count = 0;
        const qint64 bytes = sumBytes(found.value(QStringLiteral("cache")), &count);
        // By the folder each app keeps them in, biggest first.
        QMap<QString, qint64> folders;
        for (const QString &text : found.value(QStringLiteral("cache"))) {
            const QString path = text.section(QLatin1Char(' '), 1);
            if (!path.isEmpty())
                folders[path.section(QLatin1Char('/'), 0, 0)] += text.section(QLatin1Char(' '), 0, 0).toLongLong();
        }
        QList<std::pair<QString, qint64>> sorted(folders.keyValueBegin(), folders.keyValueEnd());
        std::stable_sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
        QStringList list;
        for (const auto &[folder, b] : sorted)
            list.append(line(folder, b / 1024));
        // Where opening a file isn't recorded, one a month old may be in use
        // every day, such as a model an app downloaded: said so, and only
        // cleared when picked.
        const bool byAge = found.value(QStringLiteral("cacheuse")).join(QLatin1Char(',')).split(QLatin1Char(',')).contains(QStringLiteral("noatime"));
        if (bytes > 10 * 1024 * 1024)
            look.items.append({QStringLiteral("cache"), QStringLiteral("Old cache files"),
                               byAge ? QStringLiteral("Apps' spare copies, over a month old. Some may still be in use; apps make or download those again.")
                                     : QStringLiteral("Apps' spare copies, unused for a month. Apps make them again when needed."),
                               bytes / 1024, count, false, !byAge, capped(list), QStringLiteral("blue")});
    }

    {
        qint64 kb = 0;
        QStringList list;
        for (const QString &text : found.value(QStringLiteral("builds"))) {
            const qint64 folderKb = text.section(QLatin1Char(' '), 0, 0).toLongLong();
            kb += folderKb;
            const QString folder = text.section(QLatin1Char(' '), 1);
            if (!folder.isEmpty())
                list.append(line(QStringLiteral("~/") + folder, folderKb));
        }
        if (kb > 10 * 1024)
            look.items.append({QStringLiteral("builds"), QStringLiteral("Community apps' build files"),
                               QStringLiteral("Left from building community apps. Fetched again for the next update."),
                               kb, 0, false, true, list, QStringLiteral("orange")});
    }

    {
        // "KB COUNT" for each drive's trash.
        qint64 kb = 0;
        int count = 0;
        int drives = 0;
        for (const QString &text : found.value(QStringLiteral("trash"))) {
            const QString one = text.simplified();
            const int things = one.section(QLatin1Char(' '), 1, 1).toInt();
            if (things == 0)
                continue;
            kb += one.section(QLatin1Char(' '), 0, 0).toLongLong();
            count += things;
            ++drives;
        }
        // "KB<tab>name", the size empty when it couldn't be read.
        QList<std::pair<QString, qint64>> things;
        for (const QString &text : found.value(QStringLiteral("trashfiles"))) {
            const qsizetype tab = text.indexOf(QLatin1Char('\t'));
            const QString name = tab >= 0 ? text.mid(tab + 1).section(QLatin1Char('/'), -1) : text;
            if (name.isEmpty())
                continue;
            bool ok = false;
            const qint64 thingKb = tab > 0 ? text.left(tab).toLongLong(&ok) : -1;
            things.append({name, ok ? thingKb : -1});
        }
        std::stable_sort(things.begin(), things.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
        QStringList list;
        for (const auto &[name, thingKb] : things)
            list.append(line(name, thingKb));
        if (count > 0)
            look.items.append({QStringLiteral("trash"), QStringLiteral("Trash"),
                               (count == 1 ? QStringLiteral("1 thing you deleted. Emptied for good")
                                           : QStringLiteral("%1 things you deleted. Emptied for good").arg(count))
                                   + (drives > 1 ? QStringLiteral(", on every drive.") : QStringLiteral(".")),
                               kb, count, false, false, capped(list), QStringLiteral("pink")});
    }

    // flatpak's own list, answered no: " 1.   org.kde.Platform   6.7   system   r".
    {
        static const QRegularExpression ref(QStringLiteral(R"(^\s*\d+\.\s+(\S+\.\S+)\s)"));
        Item item{QStringLiteral("apps"), QStringLiteral("App parts nothing uses"),
                  QStringLiteral("Shared parts left by apps from Discover or Flathub that are gone."),
                  -1, 0, false, true, {}, QStringLiteral("green")};
        for (const QString &line : output.section(QStringLiteral("@@ apps"), 1).section(QStringLiteral("@@ "), 0, 0)
                                       .split(QLatin1Char('\n'))) {
            const QRegularExpressionMatch m = ref.match(line);
            if (m.hasMatch())
                item.list.append(m.captured(1));
        }
        item.count = item.list.size();
        if (item.count > 0)
            look.items.append(item);
    }

    // Biggest first; an unknown size last.
    std::stable_sort(look.items.begin(), look.items.end(), [](const Item &a, const Item &b) { return a.kb > b.kb; });
    return look;
}

SpaceCleanup::Item SpaceCleanup::olderRestorePoints(const QString &list, const QString &output)
{
    // The list as Restore points reads it, with how the computer was started.
    QString both = list.section(QStringLiteral("@@ end"), 0, 0);
    both += QStringLiteral("\n@@ root\n") + sections(output).value(QStringLiteral("root")).join(QLatin1Char('\n'))
          + QStringLiteral("\n@@ end\n");
    const RestorePoints::Look look = RestorePoints::readLook(both);
    const qsizetype older = RestorePoints::olderIn(look).size();
    const QString detail = QStringLiteral("%1 of %2. The %3 always stay, so you can still go back to before the "
                                          "last change. How much comes free shows once they're gone.")
                               .arg(older)
                               .arg(look.points.size())
                               .arg(RestorePoints::stayingIn(look));
    return {QStringLiteral("restores"), QStringLiteral("Older restore points"), detail, -1, int(older), true, false, {},
            QStringLiteral("amber")};
}

QVariantList SpaceCleanup::itemList() const
{
    QVariantList list;
    for (const Item &item : m_look.items) {
        QString words = item.kb >= 0 ? size(item.kb) : QString();
        // How much an older restore point holds shows only once it's gone.
        if (item.kb < 0 && item.id != QLatin1String("restores")) {
            // Old versions count items, as their list does.
            const bool items = item.id == QLatin1String("pkgcache");
            words = item.count == 1 ? (items ? QStringLiteral("1 item") : QStringLiteral("1 part"))
                                    : (items ? QStringLiteral("%1 items") : QStringLiteral("%1 parts")).arg(item.count);
        }
        list.append(QVariantMap{{QStringLiteral("id"), item.id},
                                {QStringLiteral("title"), item.title},
                                {QStringLiteral("detail"), item.detail},
                                {QStringLiteral("size"), words},
                                {QStringLiteral("kb"), item.kb},
                                {QStringLiteral("count"), item.count},
                                {QStringLiteral("admin"), item.admin},
                                {QStringLiteral("chosen"), item.chosen},
                                {QStringLiteral("list"), item.list.join(QLatin1Char('\n'))},
                                {QStringLiteral("entries"), item.entries},
                                {QStringLiteral("tone"), item.tone}});
    }
    return list;
}

qint64 SpaceCleanup::chosenKb() const
{
    qint64 kb = 0;
    for (const Item &item : m_look.items) {
        if (item.chosen && item.kb > 0)
            kb += item.kb;
    }
    return kb;
}

bool SpaceCleanup::needsPassword() const
{
    return std::any_of(m_look.items.cbegin(), m_look.items.cend(), [](const Item &i) { return i.chosen && i.admin; });
}

void SpaceCleanup::check()
{
    if (busy())
        return;
    m_look = Look();
    m_changed.clear();
    m_yoursKb = 0;
    m_freed.clear();
    m_heldBack.clear();
    m_why.clear();
    clearProgress();
    setStage(QStringLiteral("looking"));
    run(asPerson(m_lookScript), 120000, [this](int, const QString &output) {
        m_whole = sections(output).contains(QStringLiteral("end"));
        // Then the parts nothing uses, as the administrator's job counts
        // them; none are offered when it can't run.
        run(asPersonJob(QStringLiteral("unused")), 120000, [this, output](int code, const QString &unused) {
            const QString look = code == 0 ? output + QLatin1Char('\n') + unused : output;
            // Then how much room the apps the person added take, for the
            // row that opens Your apps.
            run(asPerson(m_yoursScript), 120000, [this, look](int, const QString &yours) {
                m_yoursKb = AppInstall::totalKb(AppInstall::readYours(yours));
                // Then the restore points, where the system lets them be
                // read with no password; none are offered where it doesn't.
                if (!sections(look).value(QStringLiteral("restorefree")).contains(QStringLiteral("yes"))) {
                    looked(look, QString());
                    return;
                }
                run(asAdmin(QStringLiteral("restore-list")), 60000, [this, look](int code, const QString &list) {
                    looked(look, code == 0 ? list : QString());
                });
            });
        });
    });
}

void SpaceCleanup::looked(const QString &output, const QString &restoreList)
{
    m_look = readLook(output);
    if (!restoreList.isEmpty()) {
        const Item older = olderRestorePoints(restoreList, output);
        if (older.count > 0)
            m_look.items.append(older);
    }
    qInfo().noquote() << QStringLiteral("%1: %2 kinds of leftovers, %3").arg(productName()).arg(m_look.items.size())
                             .arg(size(chosenKb()));
    setStage(m_look.items.isEmpty() ? QStringLiteral("nothing") : QStringLiteral("ready"));
    Q_EMIT changed();
}

void SpaceCleanup::choose(const QString &id, bool chosen)
{
    if (stage() != QLatin1String("ready"))
        return;
    for (Item &item : m_look.items) {
        if (item.id == id)
            item.chosen = chosen;
    }
    m_changed.clear();
    Q_EMIT changed();
}

SpaceCleanup::Item *SpaceCleanup::chosenTrash()
{
    const auto it = std::find_if(m_look.items.begin(), m_look.items.end(),
                                 [](const Item &i) { return i.id == QLatin1String("trash") && i.chosen; });
    return it == m_look.items.end() ? nullptr : &*it;
}

// Emptying takes whatever is in the trash by then, on every drive there is by
// then. So it is looked at again first: with anything there that the list the
// person ticked didn't have, the row shows the new list, no longer ticked, and
// the trash is left alone.
void SpaceCleanup::lookAtTrash(std::function<void(bool asListed)> done)
{
    run(asPerson(m_trashScript), 120000, [this, done](int, const QString &output) {
        const Look now = readLook(output);
        const QSet<QString> listed(m_look.trash.cbegin(), m_look.trash.cend());
        const bool whole = sections(output).contains(QStringLiteral("trashend"));
        const bool asListed = whole
            && std::all_of(now.trash.cbegin(), now.trash.cend(), [&listed](const QString &place) { return listed.contains(place); });
        if (Item *item = asListed ? nullptr : chosenTrash()) {
            if (whole && !now.items.isEmpty())
                *item = now.items.first();
            item->chosen = false;
            if (whole)
                m_look.trash = now.trash;
            m_changed = whole
                ? QStringLiteral("The Trash holds something it didn't when you looked, so nothing was cleared. "
                                 "See what is in it now, then tick it again.")
                : QStringLiteral("What is in the Trash couldn't be checked again, so nothing was cleared. Try again in a moment.");
        }
        done(asListed);
    });
}

void SpaceCleanup::again()
{
    if (stage() == QLatin1String("failed"))
        clear();
}

void SpaceCleanup::start()
{
    if (stage() == QLatin1String("ready"))
        clear();
}

void SpaceCleanup::clear()
{
    m_changed.clear();
    if (!chosenTrash()) {
        clearChosen();
        return;
    }
    clearProgress();
    setStage(QStringLiteral("clearing"));
    setNow(QStringLiteral("Checking the trash"));
    lookAtTrash([this](bool asListed) {
        if (asListed) {
            clearChosen();
            return;
        }
        setNow(QString());
        setStage(QStringLiteral("ready"));
        Q_EMIT changed();
    });
}

void SpaceCleanup::clearChosen()
{
    QStringList adminJobs;
    QStringList personJobs;
    QStringList orphans;
    m_chosenTitles.clear();
    for (const Item &item : std::as_const(m_look.items)) {
        if (!item.chosen)
            continue;
        m_chosenTitles.append(item.title.toLower());
        if (item.id == QLatin1String("orphans"))
            orphans = item.list;
        else if (item.admin)
            adminJobs.append(item.id);
        else
            personJobs.append(item.id);
    }
    if (m_chosenTitles.isEmpty())
        return;

    m_id = QStringLiteral("space-%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    QString unrecorded;
    const QString undo = orphans.isEmpty()
        ? QString()
        : (pointed() ? QStringLiteral("Install again what was removed (%1), or go back to the restore point taken just before")
                     : QStringLiteral("Install again what was removed (%1)"))
              .arg(orphans.join(QStringLiteral(", ")));
    if (!writeDown(m_id, QStringLiteral("Freed up space: %1").arg(m_chosenTitles.join(QStringLiteral(", "))), undo,
                   &unrecorded)) {
        m_why = QStringLiteral("Nothing was changed: it couldn't be written in the notebook first. %1").arg(unrecorded);
        m_id.clear();
        setStage(QStringLiteral("failed"));
        return;
    }
    clearProgress();
    setProgress(0, adminJobs.size() + personJobs.size() + (orphans.isEmpty() ? 0 : 1));
    m_removed.clear();
    m_partsLeft = false;
    m_trashLeft = false;
    m_pre = -1;
    setStage(QStringLiteral("clearing"));

    // The trash goes first, right after it was looked at.
    if (personJobs.removeOne(QStringLiteral("trash")))
        personJobs.prepend(QStringLiteral("trash"));
    const auto person = [this](const QStringList &jobs, const QString &adminOutput) {
        if (jobs.isEmpty()) {
            runPerson(adminOutput);
            return;
        }
        run(asPerson(m_personScript, jobs), 30 * 60000,
            [this, adminOutput](int, const QString &output) { runPerson(adminOutput + QLatin1Char('\n') + output); },
            [this](const QString &line) { eachLine(line); });
    };
    if (adminJobs.isEmpty() && orphans.isEmpty()) {
        person(personJobs, QString());
        return;
    }
    setNow(QStringLiteral("Waiting for your password"));
    QStringList arguments{productName(), snap()};
    arguments << adminJobs << QStringLiteral("--") << orphans;
    // Never stopped by a timer: it may be removing packages.
    run(asAdmin(QStringLiteral("free-space"), arguments), -1,
        [this, person, personJobs](int exitCode, const QString &output) {
            if (exitCode != 0) {
                m_why = output.contains(QLatin1String("refused: no restore point (full)"))
                    ? QStringLiteral("The drive is too full for a restore point, so nothing was changed. Clear something else "
                                     "with the unused parts to make room, or carry on without one.")
                    : whyFailed(output, exitCode, QStringLiteral("Freeing up space"));
                finish(false, output);
                return;
            }
            if (!personJobs.contains(QStringLiteral("trash"))) {
                person(personJobs, output);
                return;
            }
            // The password and what came after it took a while: once more.
            lookAtTrash([this, person, personJobs, output](bool asListed) {
                QStringList jobs = personJobs;
                if (!asListed) {
                    jobs.removeOne(QStringLiteral("trash"));
                    m_chosenTitles.removeOne(QStringLiteral("trash"));
                    m_trashLeft = true;
                    setProgress(done(), total() - 1);
                }
                person(jobs, output);
            });
        },
        [this](const QString &line) { eachLine(line); });
}

void SpaceCleanup::eachLine(const QString &line)
{
    appendLog(line);
    static const QRegularExpression pre(QStringLiteral("^split-rock-pre=(\\d+)"));
    static const QRegularExpression removed(QStringLiteral("^split-rock-removed=(.*)"));
    if (line.startsWith(QLatin1String("@@ step "))) {
        setProgress(done() + 1, total());
        setNow(doing(line.mid(8).trimmed()));
    } else if (const QRegularExpressionMatch m = pre.match(line); m.hasMatch()) {
        m_pre = m.captured(1).toInt();
    } else if (const QRegularExpressionMatch m = removed.match(line); m.hasMatch()) {
        m_removed = m.captured(1).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    } else if (line.startsWith(QLatin1String("split-rock-parts-left="))) {
        m_partsLeft = true;
    } else {
        Q_EMIT progressChanged();
    }
}

void SpaceCleanup::runPerson(const QString &output)
{
    setNow(QStringLiteral("Measuring what came free"));
    run(asPerson(m_freeScript), 15000, [this, output](int, const QString &free) {
        bool ok = false;
        const qint64 after = free.trimmed().toLongLong(&ok);
        const qint64 kb = ok && m_look.freeKb >= 0 && after > m_look.freeKb ? after - m_look.freeKb : chosenKb();
        m_freed = size(kb);
        // Restore points keep their own copy of what they saw, so what was
        // cleared under them comes free only as the computer clears them.
        const bool restores = std::any_of(m_look.items.cbegin(), m_look.items.cend(), [](const Item &i) {
            return i.id == QLatin1String("restores") && i.chosen;
        });
        m_heldBack = ok && !restores && kb * 10 < chosenKb() * 7
            ? QStringLiteral("Some of it is still held by restore points, which keep their own copy of what they saw. "
                             "It comes free as the computer clears old ones by itself.")
            : QString();
        if (m_partsLeft)
            m_heldBack = QStringLiteral("The parts nothing uses were left: no restore point could be taken before removing them.")
                + (m_heldBack.isEmpty() ? QString() : QLatin1Char(' ') + m_heldBack);
        if (m_trashLeft)
            m_heldBack = QStringLiteral("The Trash was left: something was put in it while the rest was cleared.")
                + (m_heldBack.isEmpty() ? QString() : QLatin1Char(' ') + m_heldBack);
        if (ok)
            m_look.freeKb = after;
        finish(true, output);
    });
}

void SpaceCleanup::finish(bool ok, const QString &output)
{
    setNow(QString());
    setStage(ok ? QStringLiteral("done") : QStringLiteral("failed"));
    Q_EMIT changed();
    QString tail = output;
    if (tail.size() > 2000)
        tail = QStringLiteral("...") + tail.right(2000);
    report(std::exchange(m_id, QString()), ok,
           ok ? QStringLiteral("Freed up %1").arg(m_freed) : QStringLiteral("Freeing up space didn't finish"),
           QStringLiteral("%1 ran its own Free up space card, which the person started, clearing: %2. %3\n"
                          "Removed packages: %4.\nThe end of the output:\n%5\n\n"
                          "Tell the person in a sentence how it went. Don't propose clearing these again.")
               .arg(productName(), m_chosenTitles.join(QStringLiteral(", ")),
                    ok ? QStringLiteral("It finished; %1 came free.").arg(m_freed) : QStringLiteral("It failed: %1").arg(m_why),
                    m_removed.isEmpty() ? QStringLiteral("none") : m_removed.join(QStringLiteral(", ")),
                    tail.isEmpty() ? QStringLiteral("(none)") : tail));
}

} // namespace splitrock
