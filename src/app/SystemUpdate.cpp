// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/SystemUpdate.h"

#include "app/SettingRows.h"

#include "app/PackageNames.h"
#include "app/Product.h"
#include "settings/StartFiles.h"

#include <QDebug>
#include <QHash>
#include <QUrl>
#include <QSet>
#include <QLocale>
#include <QRegularExpression>
#include <QVariantList>
#include <QXmlStreamReader>

#include <algorithm>
#include <utility>

namespace splitrock {

namespace {

// Run as the person: each section starts with a line "@@ name" that readLook
// reads it by. Nothing here changes anything; checkupdates fetches the package
// lists into a folder of its own, never the system's, the one Core's own look
// fetches into (core::updatesListsFolder), so after Core has looked only what
// changed since is fetched.
// The download section asks pacman what the update would fetch, from the
// lists checkupdates fetched, without root and without fetching anything.
const QString LookScript = QStringLiteral(R"SH(echo "@@ system"
export CHECKUPDATES_DB="${XDG_CACHE_HOME:-$HOME/.cache}/split-rock/checkup-db"
updates=
if command -v checkupdates >/dev/null 2>&1; then
    # Core, this card and split-rock --look share these lists: wait for a look
    # already fetching them rather than fail on its lock and read as nothing waiting.
    # A lock older than ten minutes was left by a look that died: don't wait on it.
    n=0; while [ -n "$(find "$CHECKUPDATES_DB/db.lck" -mmin -10 2>/dev/null)" ] && [ $n -lt 30 ]; do sleep 1; n=$((n+1)); done
    # 0: updates listed; 2: none. Anything else, such as no network, means
    # the lists weren't fetched, which is not the same as nothing waiting.
    updates=$(checkupdates 2>/dev/null)
    case $? in 0|2) ;; *) echo "@@ unfetched" ;; esac
    [ -n "$updates" ] && printf '%s\n' "$updates"
    echo "@@ download"
    # pacman prints why it refuses an update beside what it would install,
    # not with its errors: both are read.
    planned=
    [ -d "$CHECKUPDATES_DB/sync" ] && planned=$(LC_ALL=C pacman -Sup --dbpath "$CHECKUPDATES_DB" --logfile /dev/null \
        --noconfirm --print-format '%n %v %s' 2>&1)
    [ -n "$planned" ] && printf '%s\n' "$planned"
    # pacman refused the update because something installed needs a package
    # at the version it has: what is installed, and what the update's
    # packages need and provide, so the card can tell what is tied to it.
    echo "@@ hold"
    if printf '%s\n' "$planned" | grep -a 'breaks dependency'; then
        echo "@@ local"
        LC_ALL=C pacman -Qi 2>/dev/null | @GRAPH@
        echo "@@ sync"
        printf '%s\n' "$updates" | awk '{ print $1 }' | LC_ALL=C xargs -r pacman -Si --dbpath "$CHECKUPDATES_DB" 2>/dev/null | @GRAPH@
    fi
else
    echo "@@ nochecker"
fi
echo "@@ launchers"
# Each package the update changes, by the name its launcher gives it.
[ -n "$updates" ] && printf '%s\n' "$updates" | awk '{ print $1 }' | @LAUNCHERS@
echo "@@ free"
df -Pk / 2>/dev/null | awk 'NR==2 {print $4}'
echo "@@ power"
for d in /sys/class/power_supply/*; do
    [ -r "$d/type" ] || continue
    case "$(cat "$d/type")" in
        Mains) echo "ac $(cat "$d/online" 2>/dev/null)" ;;
        Battery) [ "$(cat "$d/scope" 2>/dev/null)" = Device ] || echo "battery $(cat "$d/capacity" 2>/dev/null)" ;;
    esac
done
echo "@@ snapshots"
command -v snapper >/dev/null 2>&1 && [ -f /etc/snapper/configs/root ] && [ "$(stat -f -c %T / 2>/dev/null)" = btrfs ] && echo yes
echo "@@ inside"
# The restore point the computer is looking around in, by its number. One kept
# for good that still starts by its number can be written to, and isn't it.
[ "$(btrfs property get -ts / ro 2>/dev/null)" = ro=false ] \
    || sed -n 's|.*subvol=[^ ]*/\([0-9][0-9]*\)/snapshot.*|\1|p' /proc/cmdline 2>/dev/null | head -n 1
echo "@@ busy"
working=
if [ -e /var/lib/pacman/db.lck ]; then
    # A lock with no package manager running was left by one cut off. One older
    # than this start of the computer was too: a service that only waits, as
    # the app store's does, isn't what made it.
    managers='pacman|paru|yay|pamac'
    [ "$(stat -c %Y /var/lib/pacman/db.lck)" -lt "$(awk '/^btime/ {print $2}' /proc/stat)" ] || managers="$managers|pamac-daemon|packagekitd"
    if pgrep -x "$managers" >/dev/null 2>&1; then echo locked; working=1; else echo stuck; fi
fi
# inputOS looks over a cut-off update again at each start, for a few minutes.
awk 'FILENAME == "/proc/uptime" { early = $1 < 1800; next }
    FNR == 1 && early && $2 == "checking" { print "checking" }' /proc/uptime /var/lib/inputos/cut-off-update 2>/dev/null
echo "@@ halfway"
# What an update was unpacking when it was cut off is left in pacman's list
# with no description, and pacman refuses to touch it again. inputOS checks
# the rest at start-up and says so in its own note.
[ -n "$working" ] || {
    for d in /var/lib/pacman/local/*/; do [ ! -d "$d" ] || [ -f "$d/desc" ] || basename "$d"; done
    awk 'NR == 1 && $2 == "restore" { print "inputOS" }' /var/lib/inputos/cut-off-update 2>/dev/null
}
@RETURNS@echo "@@ unfinished"
# The lock went, and what the cut-off update had put in hasn't gone in again.
[ -s /var/lib/split-rock/cut-off-update ] && echo yes
echo "@@ shuffle"
pacman -Q shuffle-plasma 2>/dev/null
for d in "${XDG_DATA_HOME:-$HOME/.local/share}" /usr/share; do
    [ -e "$d/plasma/plasmoids/co.goodinput.shuffle.bottomsurface" ] && echo "shuffle $d"
done
echo "@@ lastupdate"
grep -a "starting full system upgrade" /var/log/pacman.log 2>/dev/null | tail -n 1
echo "@@ community"
if command -v paru >/dev/null 2>&1; then paru -Qua 2>/dev/null; elif command -v yay >/dev/null 2>&1; then yay -Qua 2>/dev/null; fi
echo "@@ apps"
command -v flatpak >/dev/null 2>&1 && flatpak remote-ls --updates --columns=application 2>/dev/null
echo "@@ news"
# inputOS's own releases take the steps Arch's notices ask for, so there they
# would only warn of what the person can't act on.
grep -qE '^ID="?inputos"?$' "${SPLIT_ROCK_OS_RELEASE:-/etc/os-release}" 2>/dev/null ||
    { command -v curl >/dev/null 2>&1 && curl -fsS --max-time 10 https://archlinux.org/feeds/news/ 2>/dev/null; }
echo
echo "@@ end"
)SH");

// pacman's package details, as "name|dependencies|provides", one package a
// line; the first of each name only.
const QString GraphScript = QStringLiteral(R"SH(awk '
function keep() { if (k == "Name") n = v; else if (k == "Depends On") d = v; else if (k == "Provides") p = v }
function out() { keep(); if (n != "" && !(n in seen)) { seen[n] = 1; print n "|" d "|" p }; n = d = p = k = "" }
/^$/ { out(); next }
/^[^ ]/ { keep(); k = $0; sub(/ *:.*$/, "", k); v = $0; sub(/^[^:]*: /, "", v); next }
{ v = v " " $0 }
END { out() }')SH");

// Run as the person: what the update installs without the packages held
// back, named comma-separated in $1, from the lists the look fetched. It
// fails, or lists one of them, when the rest can't go ahead without them.
const QString RestScript = QStringLiteral(R"SH(export CHECKUPDATES_DB="${XDG_CACHE_HOME:-$HOME/.cache}/split-rock/checkup-db"
exec pacman -Sup --dbpath "$CHECKUPDATES_DB" --logfile /dev/null --noconfirm --color never --ignore "$1" --print-format '%n %v %s'
)SH");

// The look again, from the lists the last fetch left, by Core's look or this
// card's, so it takes a moment and fetches nothing: pacman reads what is
// newer in those lists, Flatpak its own cached ones. No community apps and
// no news, which only the network has; the fresh look after it brings them.
// "@@ stale" when no fetch has left lists yet.
// The look, with how it reads launchers' names.
QString lookScript()
{
    return QString(LookScript)
        .replace(QStringLiteral("@LAUNCHERS@"), launcherNamesScript())
        .replace(QStringLiteral("@GRAPH@"), GraphScript)
        .replace(QStringLiteral("@RETURNS@"), Chore::returnsScript());
}

QString quickLookOf(QString script)
{
    script.replace(QStringLiteral("$(checkupdates 2>/dev/null)"),
                   QStringLiteral("$(pacman -Qu --dbpath \"$CHECKUPDATES_DB\" --logfile /dev/null 2>/dev/null)"));
    script.replace(QStringLiteral("if command -v paru >/dev/null 2>&1; then paru -Qua 2>/dev/null; elif command -v yay "
                                  ">/dev/null 2>&1; then yay -Qua 2>/dev/null; fi\n"),
                   QString());
    script.replace(QStringLiteral("flatpak remote-ls --updates "), QStringLiteral("flatpak remote-ls --updates --cached "));
    script.replace(QStringLiteral("    { command -v curl >/dev/null 2>&1 && curl -fsS --max-time 10 https://archlinux.org/feeds/news/ "
                                  "2>/dev/null; }\n"),
                   QStringLiteral("    true\n"));
    // The quick look only reads (pacman -Q takes no lock): it never waits for a fetch.
    script.replace(QStringLiteral("    n=0; while [ -n \"$(find \"$CHECKUPDATES_DB/db.lck\" -mmin -10 2>/dev/null)\" ] && [ $n -lt 30 ]; do sleep 1; n=$((n+1)); done\n"),
                   QString());
    // pacman's own answer for nothing newer reads as a failure, and nothing
    // is fetched here to fail.
    script.replace(QStringLiteral("    case $? in 0|2) ;; *) echo \"@@ unfetched\" ;; esac\n"), QString());
    const qsizetype lists = script.indexOf(QStringLiteral("if command -v checkupdates"));
    script.insert(lists, QStringLiteral("[ -d \"$CHECKUPDATES_DB/sync\" ] || { echo \"@@ stale\"; exit 0; }\n"));
    return script;
}

// Run as the person: their Flatpak apps.
const QString AppsScript = QStringLiteral(R"SH(flatpak update -y --noninteractive 2>&1
)SH");

// Run as the person after the update: whether the running kernel's modules
// are gone, settings files the update left beside the person's own, and
// services that failed.
const QString AfterScript = QStringLiteral(R"SH(echo "@@ kernel"
[ -d "/usr/lib/modules/$(uname -r)" ] || echo restart
echo "@@ settings"
find /etc -name '*.pacnew' 2>/dev/null
echo "@@ failed"
systemctl --failed --no-legend --plain 2>/dev/null | awk '{print $1}'
echo "@@ end"
)SH");

// Packages a person notices, in their words, whether they take effect only
// after a restart, and, for the big pieces of the desktop, what the list at
// the top of the card calls them and where. Tried in order; the first that
// fits names it.
struct Known {
    QRegularExpression name;
    QString words;
    bool restart;
    QString piece = QString();
    int pieceOrder = 0;
};

const QList<Known> &known()
{
    // The kernel, not its headers, documentation or the firmware files.
    static const QList<Known> list{
        {QRegularExpression(QStringLiteral("^linux(?!-firmware|-api-headers)(-[a-z0-9]+)*(?<!-headers)(?<!-docs)$")),
         QStringLiteral("A new Linux kernel"), true, QStringLiteral("Linux kernel"), 1},
        {QRegularExpression(QStringLiteral("^plasma-workspace$")), QStringLiteral("KDE Plasma"), true, QStringLiteral("KDE Plasma"), 2},
        {QRegularExpression(QStringLiteral("^(nvidia|nvidia-open|nvidia-dkms|nvidia-utils)$")), QStringLiteral("NVIDIA graphics drivers"), true,
         QStringLiteral("NVIDIA graphics drivers"), 5},
        {QRegularExpression(QStringLiteral("^mesa$")), QStringLiteral("Graphics drivers"), true, QStringLiteral("Graphics drivers"), 5},
        {QRegularExpression(QStringLiteral("^linux-firmware$")), QStringLiteral("Device firmware files"), true, QStringLiteral("Device firmware"), 8},
        {QRegularExpression(QStringLiteral("^systemd$")), QStringLiteral("System services"), true, QStringLiteral("System services"), 6},
        {QRegularExpression(QStringLiteral("^glibc$")), QStringLiteral("The core system library"), true, QStringLiteral("The core system library"), 7},
        {QRegularExpression(QStringLiteral("^firefox$")), QStringLiteral("Firefox"), false},
        {QRegularExpression(QStringLiteral("^chromium$")), QStringLiteral("Chromium"), false},
        {QRegularExpression(QStringLiteral("^thunderbird$")), QStringLiteral("Thunderbird"), false},
        {QRegularExpression(QStringLiteral("^libreoffice-(fresh|still)$")), QStringLiteral("LibreOffice"), false},
        {QRegularExpression(QStringLiteral("^steam$")), QStringLiteral("Steam"), false},
        {QRegularExpression(QStringLiteral("^shuffle-plasma$")), QStringLiteral("Shuffle"), true, QStringLiteral("Shuffle"), 9},
        {QRegularExpression(QStringLiteral("^kwin$")), QStringLiteral("KWin"), true, QStringLiteral("KWin, which draws the windows"), 3},
        {QRegularExpression(QStringLiteral("^qt6-base$")), QStringLiteral("Qt"), true, QStringLiteral("Qt, which apps are drawn with"), 4},
    };
    return list;
}

// The first Known that fits name, or -1.
qsizetype knownIndex(const QString &name)
{
    for (qsizetype i = 0; i < known().size(); ++i) {
        if (known().at(i).name.match(name).hasMatch())
            return i;
    }
    return -1;
}

// A version as a person reads it: "1:25.2.4-1" to "25.2.4". The package's
// own release number stays when only it changed, so the two never read the
// same.
std::pair<QString, QString> readable(const QString &from, const QString &to)
{
    const auto plain = [](QString v) {
        v = v.section(QLatin1Char(':'), -1);
        return v.section(QLatin1Char('-'), 0, 0);
    };
    if (!from.isEmpty() && plain(from) == plain(to))
        return {from.section(QLatin1Char(':'), -1), to.section(QLatin1Char(':'), -1)};
    return {from.isEmpty() ? QString() : plain(from), plain(to)};
}

// "6.7.5-1" to "6.7".
QString minorOf(const QString &version)
{
    const QStringList parts = version.section(QLatin1Char(':'), -1).section(QLatin1Char('-'), 0, 0).split(QLatin1Char('.'));
    return parts.size() >= 2 ? parts.at(0) + QLatin1Char('.') + parts.at(1) : parts.value(0);
}

// A version a person can read: "6.12.1" stays, a build's own string such as
// "1.1.20261130.r978.ga844d48" reads as its release, "1.1".
QString tidy(const QString &version)
{
    static const QRegularExpression plain(QStringLiteral("^\\d+(\\.\\d+){0,2}$"));
    return plain.match(version).hasMatch() ? version : minorOf(version);
}

// What a big piece's row says of its version: the versions it moves between,
// as people read them; a test build, whose own string has no clean number,
// is a small update.
QString pieceVersion(const QString &from, const QString &to, bool step)
{
    static const QRegularExpression clean(QStringLiteral("^\\d+(\\.\\d+){0,2}$"));
    const auto plain = [](const QString &v) { return v.section(QLatin1Char(':'), -1).section(QLatin1Char('-'), 0, 0); };
    // A test build's own string has no clean number to show.
    if (!clean.match(plain(to)).hasMatch() || (!from.isEmpty() && !clean.match(plain(from)).hasMatch()))
        return QStringLiteral("Small update");
    if (from.isEmpty())
        return QStringLiteral("New · %1").arg(plain(to));
    if (plain(from) == plain(to))
        return QStringLiteral("%1 · new build").arg(plain(to));
    return QStringLiteral("%1 → %2").arg(plain(from), plain(to));
}

// A big piece's name: a long-term kernel beside the usual one says so.
QString pieceName(const QString &package, const QString &piece)
{
    if (piece == QLatin1String("Linux kernel") && package.contains(QLatin1String("-lts")))
        return QStringLiteral("Linux kernel (LTS)");
    return piece;
}

// pacman.log's "[2026-10-01T10:00:00-0500]".
QDateTime logTime(const QString &line)
{
    static const QRegularExpression stamp(QStringLiteral(R"(^\[(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d)([+-]\d\d)(\d\d)\])"));
    const QRegularExpressionMatch m = stamp.match(line);
    if (!m.hasMatch())
        return {};
    return QDateTime::fromString(m.captured(1) + m.captured(2) + QLatin1Char(':') + m.captured(3), Qt::ISODate);
}

// pacman's refusal of an update for a package something installed needs at
// the version it has: the package, and what holds it.
const QRegularExpression &holdLine()
{
    static const QRegularExpression line(
        QStringLiteral(R"((?:installing|removing) (\S+) \((\S+)\) breaks dependency '[^']+' required by (\S+))"));
    return line;
}

// A package's row for the card: its name, the versions, its size.
QVariantMap packageRow(const SystemUpdate::Package &p);

QVariantList newsList(const QList<SystemUpdate::News> &news)
{
    QVariantList list;
    for (const SystemUpdate::News &n : news)
        list.append(QVariantMap{{QStringLiteral("title"), n.title},
                                {QStringLiteral("link"), n.link},
                                {QStringLiteral("date"), n.posted.toString(QStringLiteral("d MMMM"))}});
    return list;
}

// An app's own icon, as AppIconProvider draws it.
QString appPicture(const QStringList &names)
{
    return names.isEmpty() ? QString()
                           : QStringLiteral("image://appicon/") + QString::fromLatin1(QUrl::toPercentEncoding(names.join(QLatin1Char('|'))));
}

QVariantMap packageRow(const SystemUpdate::Package &p)
{
    const auto [from, to] = readable(p.from, p.to);
    return {{QStringLiteral("name"), p.name},
            {QStringLiteral("from"), from},
            {QStringLiteral("to"), to},
            {QStringLiteral("size"), p.size > 0 ? Chore::size(std::max<qint64>(1, p.size / 1024)) : QString()},
            {QStringLiteral("piece"), p.piece},
            {QStringLiteral("known"), p.known},
            {QStringLiteral("version"), pieceVersion(p.from, p.to, p.step)},
            {QStringLiteral("step"), p.step}};
}

// What an update holds back says, in the card's words.
QVariantMap heldMap(const SystemUpdate::Plan &plan)
{
    if (plan.held.isEmpty())
        return {};
    // What set it off, as people know it: "Qt 6.12.1".
    QStringList what;
    QStringList words;
    QVariantList first;
    for (const SystemUpdate::Package &p : plan.held) {
        if (!plan.heldFirst.contains(p.name))
            continue;
        const qsizetype i = knownIndex(p.name);
        const QString word = i >= 0 ? known().at(i).words : p.name;
        const auto [from, to] = readable(p.from, p.to);
        words.append(word);
        what.append(word + QLatin1Char(' ') + tidy(to));
        QVariantMap row = packageRow(p);
        row[QStringLiteral("name")] = word;
        row[QStringLiteral("from")] = from.isEmpty() ? QString() : tidy(from);
        row[QStringLiteral("to")] = tidy(to);
        first.append(row);
    }
    if (what.isEmpty()) {
        words.append(plan.heldFirst.value(0));
        what.append(plan.heldFirst.value(0));
    }
    const bool many = what.size() > 1;
    const QString whatText = what.join(QStringLiteral(" and "));
    const QString wordsText = words.join(QStringLiteral(" and "));
    const QString forWhom = plan.heldFor;
    const bool shuffle = forWhom == QLatin1String("Shuffle");
    const QString keeps = shuffle ? QStringLiteral(", so Cards, Search and Status keep working") : QString();
    const QString soon = shuffle ? QStringLiteral(", usually within a few hours") : QString();
    const bool rest = plan.restOk && !plan.rest.isEmpty();
    const QString out = QStringLiteral("%1 %2 out, and %3's matching build isn't yet.")
                            .arg(whatText, many ? QStringLiteral("are") : QStringLiteral("is"), forWhom);

    QVariantMap map;
    map[QStringLiteral("for")] = forWhom;
    map[QStringLiteral("restOk")] = rest;
    map[QStringLiteral("first")] = first;
    QVariantList all;
    for (const SystemUpdate::Package &p : plan.held)
        all.append(packageRow(p));
    map[QStringLiteral("list")] = all;
    const int more = plan.held.size() - first.size();
    map[QStringLiteral("more")] = more;
    if (rest) {
        map[QStringLiteral("heading")] = QStringLiteral("Some updates are waiting for %1").arg(forWhom);
        map[QStringLiteral("sub")] = QStringLiteral("%1 Until it is, %2 and everything built on %3 stay as they are%4. "
                                                    "Everything else can update now.")
                                         .arg(out, wordsText, many ? QStringLiteral("them") : QStringLiteral("it"), keeps);
        map[QStringLiteral("moreLabel")] = QStringLiteral("Parts that use %1").arg(wordsText);
        map[QStringLiteral("note")] = QStringLiteral("%1When %2's build is out%3, Update brings the waiting ones too.")
                                          .arg(plan.snapshots ? QStringLiteral("A restore point is taken first. ")
                                                                              : QString(),
                                               forWhom, soon);
    } else {
        map[QStringLiteral("heading")] = QStringLiteral("System updates are waiting for %1").arg(forWhom);
        map[QStringLiteral("sub")] = QStringLiteral("%1 Everything in this system update is tied to %2, so it all waits%3.%4")
                                         .arg(out, wordsText, keeps,
                                              plan.apps > 0 ? QStringLiteral(" Your apps can update now.") : QString());
        map[QStringLiteral("moreLabel")] = QStringLiteral("Everything else in this update");
        map[QStringLiteral("note")] = QStringLiteral("System updates resume once %1's build is out%2. Open Update again then.")
                                          .arg(forWhom, soon);
    }
    // What can go ahead: the apps by name, and the rest of the system.
    QStringList apps;
    for (const QString &id : plan.appIds) {
        if (apps.size() == 3) {
            apps.append(QStringLiteral("…"));
            break;
        }
        apps.append(SettingRows::flatpakName(id));
    }
    map[QStringLiteral("apps")] = apps.isEmpty() ? QString() : QStringLiteral("Apps: ") + apps.join(QStringLiteral(", "));
    map[QStringLiteral("appsCount")] = plan.apps == 1 ? QStringLiteral("1 app") : QStringLiteral("%1 apps").arg(plan.apps);
    QStringList like;
    QVariantList restRows;
    for (const SystemUpdate::Package &p : plan.rest) {
        restRows.append(packageRow(p));
        if (like.size() >= 2)
            continue;
        if (p.piece == QLatin1String("Linux kernel") && !like.contains(QStringLiteral("the Linux kernel")))
            like.prepend(QStringLiteral("the Linux kernel"));
        else if (p.piece.isEmpty() && !p.known.isEmpty() && !like.contains(p.known))
            like.append(p.known);
    }
    map[QStringLiteral("rest")] = rest ? QStringLiteral("The rest of the system")
                                             + (like.isEmpty() ? QString() : QStringLiteral(", like ") + like.join(QStringLiteral(" and ")))
                                       : QString();
    map[QStringLiteral("restCount")] = plan.rest.size() == 1 ? QStringLiteral("1 package")
                                                             : QStringLiteral("%1 packages").arg(plan.rest.size());
    map[QStringLiteral("restList")] = rest ? restRows : QVariantList();
    map[QStringLiteral("moreCount")] = more == 1 ? QStringLiteral("1 package") : QStringLiteral("%1 packages").arg(more);
    return map;
}

} // namespace

QStringList SystemUpdate::Plan::fingerprint() const
{
    QStringList found;
    for (const Package &p : list)
        found.append(p.name + QLatin1Char(' ') + p.to);
    for (const QString &app : appIds)
        found.append(QStringLiteral("app ") + app);
    found.sort();
    return found;
}

namespace {
struct Parcel {
    QString name;
    qint64 bytes = 0;
    int count = 0;
};
} // namespace

QVariantMap SystemUpdate::Plan::toMap() const
{
    QVariantList pieces;
    QVariantList rows;
    // The apps people know by name, one row each, biggest first; the rest
    // are the system's own parts, counted.
    QList<std::pair<QString, qint64>> named;
    // The names each one's icon may go by.
    QHash<QString, QStringList> packagesOf;
    int parts = 0;
    for (const Package &p : list) {
        if (p.known.isEmpty() || !p.piece.isEmpty()) {
            if (p.piece.isEmpty())
                ++parts;
            continue;
        }
        if (!p.icon.isEmpty())
            packagesOf[p.known].append(p.icon);
        packagesOf[p.known].append(p.name);
        if (auto it = std::find_if(named.begin(), named.end(), [&p](const auto &n) { return n.first == p.known; });
                   it != named.end()) {
            it->second += std::max<qint64>(0, p.size);
        } else {
            named.append({p.known, std::max<qint64>(0, p.size)});
        }
    }
    std::stable_sort(named.begin(), named.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
    // What the card's picture stacks up: each big piece and each app with
    // what it costs to download, and the system's own parts together.
    QList<Parcel> parcels;
    Parcel rest;
    for (const Package &p : list) {
        const QString name = p.piece.isEmpty() ? p.known : p.piece;
        Parcel *parcel = &rest;
        if (!name.isEmpty()) {
            auto same = std::find_if(parcels.begin(), parcels.end(), [&name](const Parcel &known) { return known.name == name; });
            if (same == parcels.end())
                same = parcels.insert(parcels.end(), {name});
            parcel = &*same;
        }
        parcel->bytes += std::max<qint64>(0, p.size);
        ++parcel->count;
    }
    if (rest.count > 0)
        parcels.append(rest);
    QVariantList parcelRows;
    for (const Parcel &p : std::as_const(parcels))
        parcelRows.append(QVariantMap{{QStringLiteral("name"), p.name}, {QStringLiteral("bytes"), p.bytes}, {QStringLiteral("count"), p.count}});
    QVariantList namedRows;
    for (const auto &[name, bytes] : std::as_const(named))
        namedRows.append(QVariantMap{{QStringLiteral("name"), name},
                                     {QStringLiteral("icon"), appPicture(packagesOf.value(name))},
                                     {QStringLiteral("size"), bytes > 0 ? Chore::size(std::max<qint64>(1, bytes / 1024)) : QString()}});
    for (const Package &p : list) {
        const QVariantMap row = packageRow(p);
        // One row a piece: two kernels updating together read as one, which
        // says the step when either takes one.
        if (!p.piece.isEmpty()) {
            auto same = std::find_if(pieces.begin(), pieces.end(),
                                     [&p](const QVariant &r) { return r.toMap().value(QStringLiteral("piece")) == p.piece; });
            if (same == pieces.end())
                pieces.append(row);
            else if (p.step && !same->toMap().value(QStringLiteral("step")).toBool())
                *same = row;
        }
        rows.append(row);
    }
    return {{QStringLiteral("system"), system},
            {QStringLiteral("list"), rows},
            {QStringLiteral("pieces"), pieces},
            {QStringLiteral("named"), namedRows},
            {QStringLiteral("parts"), parts},
            {QStringLiteral("parcels"), parcelRows},
            {QStringLiteral("appIds"), appIds},
            {QStringLiteral("appRows"), [this] {
                 QVariantList flathub;
                 for (const QString &id : appIds)
                     flathub.append(QVariantMap{{QStringLiteral("name"), SettingRows::flatpakName(id)}, {QStringLiteral("icon"), appPicture({id})}, {QStringLiteral("flathub"), true}});
                 return flathub;
             }()},
            {QStringLiteral("download"), download > 0 ? Chore::size(std::max<qint64>(1, download / 1024)) : QString()},
            {QStringLiteral("desktopRisk"), desktopRisk},
            {QStringLiteral("changed"), changed},
            {QStringLiteral("community"), community},
            {QStringLiteral("apps"), apps},
            {QStringLiteral("highlights"), highlights},
            {QStringLiteral("packages"), packages.join(QLatin1Char('\n'))},
            {QStringLiteral("restartLikely"), restartLikely},
            {QStringLiteral("snapshots"), snapshots},
            {QStringLiteral("news"), newsList(news)},
            {QStringLiteral("warnings"), warnings},
            {QStringLiteral("blockers"), blockers},
            {QStringLiteral("cutOff"), cutOff},
            {QStringLiteral("halfway"), halfway},
            {QStringLiteral("returns"), returns},
            {QStringLiteral("inside"), inside},
            {QStringLiteral("held"), heldMap(*this)},
            {QStringLiteral("lastUpdate"), lastUpdate},
            {QStringLiteral("nothing"), nothing()}};
}

QVariantMap SystemUpdate::Result::toMap() const
{
    return {{QStringLiteral("ok"), ok},
            {QStringLiteral("why"), why},
            {QStringLiteral("installed"), installed},
            {QStringLiteral("restorePoint"), pre},
            {QStringLiteral("restart"), restart},
            {QStringLiteral("appsUpdated"), appsUpdated},
            {QStringLiteral("settingsFiles"), settingsFiles},
            {QStringLiteral("failedServices"), failedServices},
            {QStringLiteral("heldBack"), heldBack},
            {QStringLiteral("heldFor"), heldFor},
            {QStringLiteral("passwordWrong"), passwordWrong}};
}

SystemUpdate::SystemUpdate(QObject *parent)
    : Chore(parent)
    , m_lookScript(lookScript())
    , m_quickScript(quickLookOf(lookScript()))
    , m_appsScript(AppsScript)
    , m_afterScript(AfterScript)
    , m_restScript(RestScript)
{
}

QString SystemUpdate::fullLook()
{
    return lookScript();
}

QString SystemUpdate::quickLook()
{
    return quickLookOf(lookScript());
}

bool SystemUpdate::busy() const
{
    return repairing() || stage() == QLatin1String("looking") || stage() == QLatin1String("rechecking")
        || stage() == QLatin1String("updating") || stage() == QLatin1String("clearing");
}

bool SystemUpdate::onlyLooking() const
{
    return Chore::onlyLooking() || (stage() == QLatin1String("rechecking") && !repairing());
}

void SystemUpdate::close()
{
    if (!canClose())
        return;
    Chore::close();
    // The fresh look behind the list ended with it.
    m_refreshing = false;
    m_peeking = false;
    m_recheckRead.reset();
}

void SystemUpdate::clearCutOff()
{
    if (stage() != QLatin1String("cutoff") || (m_plan.halfway && m_plan.snapshots))
        return;
    m_cutOffNote.clear();
    const QString id = QStringLiteral("cutoff-%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    QString unrecorded;
    if (!writeDown(id, QStringLiteral("Put right an update that was cut off"),
                   m_plan.snapshots && snap() == QLatin1String("1")
                       ? QStringLiteral("Go back to the restore point taken just before, from the Restore points card")
                       : QString(),
                   &unrecorded)) {
        m_cutOffNote = QStringLiteral("Nothing was changed: it couldn't be written in the notebook first. %1").arg(unrecorded);
        Q_EMIT changed();
        return;
    }
    setStage(QStringLiteral("clearing"));
    // Never stopped by a timer: the password prompt waits for the person.
    run(asAdmin(QStringLiteral("clear-lock"), {productName(), snap()}), -1, [this, id](int exitCode, const QString &output) {
        const bool ok = exitCode == 0;
        // The lock went, or was gone already, and the rest of it stopped.
        const bool partly = !ok
            && (output.contains(QLatin1String("The lock an update left behind is cleared."))
                || output.contains(QLatin1String("split-rock-finishing")));
        m_cutOffNote = ok ? QString()
            : exitCode == 126 || exitCode == 127 ? QStringLiteral("The password prompt was closed, so nothing was changed.")
            : output.contains(QLatin1String("refused: something is installing"))
            ? QStringLiteral("Something is installing right now, so nothing was changed. Try again when it has finished.")
            : partly && output.contains(QLatin1String("refused: no restore point"))
            ? QStringLiteral("The update isn't finished: a restore point couldn't be taken first. Open Restore points to put that "
                             "right, then come back here. Don't restart before then.")
            : partly ? QStringLiteral("The update isn't finished yet. Check that this computer is online, then put it right once more. "
                                      "Don't restart before then.")
            : QStringLiteral("It couldn't be put right, and nothing was changed.");
        const QString note = m_cutOffNote;
        report(id, ok, ok ? QStringLiteral("Put right an update that was cut off") : QStringLiteral("Putting right a cut-off update didn't finish"),
               QStringLiteral("%1 cleared the lock left by an update that was cut off and finished that update, as the person asked. %2\n"
                              "The end of the output:\n%3")
                   .arg(productName(), m_cutOffNote, output.right(2000)));
        if (ok || partly)
            keepStartFilesNote(output);
        setStage(QStringLiteral("cutoff"));
        // The update itself is offered again, from a fresh look.
        if (ok || partly) {
            check();
            m_cutOffNote = note;
        }
        Q_EMIT changed();
    });
}

QList<SystemUpdate::News> SystemUpdate::readNews(const QString &rss)
{
    QList<News> list;
    QXmlStreamReader xml(rss);
    News item;
    bool inItem = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            if (xml.name() == QLatin1String("item")) {
                inItem = true;
                item = News();
            } else if (inItem && xml.name() == QLatin1String("title")) {
                item.title = xml.readElementText().simplified();
            } else if (inItem && xml.name() == QLatin1String("link")) {
                item.link = xml.readElementText().trimmed();
            } else if (inItem && xml.name() == QLatin1String("pubDate")) {
                item.posted = QDateTime::fromString(xml.readElementText().trimmed(), Qt::RFC2822Date);
            }
        } else if (xml.isEndElement() && xml.name() == QLatin1String("item")) {
            inItem = false;
            if (!item.title.isEmpty() && item.posted.isValid())
                list.append(item);
        }
    }
    std::sort(list.begin(), list.end(), [](const News &a, const News &b) { return a.posted > b.posted; });
    return list;
}

SystemUpdate::Plan SystemUpdate::readLook(const QString &output, const QDateTime &now)
{
    QMap<QString, QStringList> sections;
    QString section;
    QString news;
    for (const QString &line : output.split(QLatin1Char('\n'))) {
        if (line.startsWith(QLatin1String("@@ "))) {
            section = line.mid(3).trimmed();
            sections[section];
            continue;
        }
        if (section == QLatin1String("news"))
            news += line + QLatin1Char('\n');
        else if (!line.trimmed().isEmpty())
            sections[section].append(line.trimmed());
    }

    Plan plan;
    static const QRegularExpression update(QStringLiteral(R"(^(\S+)\s+(\S+)\s+->\s+(\S+))"));

    // The system's own packages, and the ones a person notices, most
    // noticeable first.
    QList<std::pair<qsizetype, QString>> noticed;
    if (sections.contains(QStringLiteral("nochecker"))) {
        plan.system = -1;
    } else if (sections.contains(QStringLiteral("unfetched"))
               || (!sections.contains(QStringLiteral("community")) && !sections.contains(QStringLiteral("end")))) {
        // The lists couldn't be fetched, or the look ran out of time before
        // it got past them and past what an update has to wait for.
        plan.system = -1;
        plan.unfetched = true;
    } else {
        for (const QString &line : sections.value(QStringLiteral("system"))) {
            const QRegularExpressionMatch m = update.match(line);
            if (!m.hasMatch())
                continue;
            ++plan.system;
            const QString name = m.captured(1);
            plan.packages.append(QStringLiteral("%1  %2 → %3").arg(name, m.captured(2), m.captured(3)));
            Package package;
            package.name = name;
            package.from = m.captured(2);
            package.to = m.captured(3);
            package.step = minorOf(package.from) != minorOf(package.to);
            if (const qsizetype i = knownIndex(name); i >= 0)
                package.piece = pieceName(package.name, known().at(i).piece);
            plan.list.append(package);
            for (qsizetype i = 0; i < known().size(); ++i) {
                const Known &k = known().at(i);
                if (!k.name.match(name).hasMatch())
                    continue;
                plan.restartLikely = plan.restartLikely || k.restart;
                QString words = k.words;
                if (name == QLatin1String("plasma-workspace")) {
                    plan.plasmaFrom = minorOf(m.captured(2));
                    plan.plasmaTo = minorOf(m.captured(3));
                    words = QStringLiteral("KDE Plasma %1").arg(m.captured(3).section(QLatin1Char('-'), 0, 0));
                } else if (name == QLatin1String("firefox")) {
                    words = QStringLiteral("Firefox %1").arg(m.captured(3).section(QLatin1Char('.'), 0, 0));
                }
                if (std::none_of(noticed.cbegin(), noticed.cend(), [&words](const auto &n) { return n.second == words; }))
                    noticed.append({i, words});
                break;
            }
        }
    }
    // What each costs to download, and the packages the update brings new,
    // such as a new dependency, which checkupdates doesn't list.
    static const QRegularExpression fetched(QStringLiteral(R"(^(\S+)\s+(\S+)\s+(\d+)$)"));
    if (sections.contains(QStringLiteral("download")) && plan.system > 0) {
        qint64 total = 0;
        bool any = false;
        for (const QString &line : sections.value(QStringLiteral("download"))) {
            const QRegularExpressionMatch m = fetched.match(line);
            if (!m.hasMatch())
                continue;
            any = true;
            const qint64 size = m.captured(3).toLongLong();
            total += size;
            auto it = std::find_if(plan.list.begin(), plan.list.end(), [&m](const Package &p) { return p.name == m.captured(1); });
            if (it != plan.list.end()) {
                it->size = size;
                continue;
            }
            Package package;
            package.name = m.captured(1);
            package.to = m.captured(2);
            package.size = size;
            if (const qsizetype i = knownIndex(package.name); i >= 0)
                package.piece = pieceName(package.name, known().at(i).piece);
            plan.list.append(package);
        }
        if (any)
            plan.download = total;
    }
    // Each by the name people know it by, where it has one.
    const QMap<QString, QString> launchers = readLauncherNames(sections.value(QStringLiteral("launchers")));
    const QMap<QString, QString> icons = readLauncherIcons(sections.value(QStringLiteral("launchers")));
    for (Package &p : plan.list) {
        p.known = packageName(p.name, launchers);
        p.icon = ownPackageIcon(p.name, icons.value(p.name));
    }

    // The big pieces first, then by name.
    const auto order = [](const Package &p) {
        const qsizetype i = knownIndex(p.name);
        return i >= 0 && !p.piece.isEmpty() ? known().at(i).pieceOrder : 100;
    };
    std::stable_sort(plan.list.begin(), plan.list.end(), [&order](const Package &a, const Package &b) {
        const int oa = order(a);
        const int ob = order(b);
        return oa != ob ? oa < ob : a.name < b.name;
    });

    std::stable_sort(noticed.begin(), noticed.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (const auto &n : std::as_const(noticed)) {
        if (plan.highlights.size() < 4)
            plan.highlights.append(n.second);
    }
    for (const QString &line : sections.value(QStringLiteral("community"))) {
        if (update.match(line).hasMatch() && !line.contains(QLatin1String("[ignored]")))
            ++plan.community;
    }
    plan.appIds = sections.value(QStringLiteral("apps"));
    plan.apps = plan.appIds.size();
    // Cut short while asking for apps, the look can't say nothing is waiting.
    if (plan.nothing() && !sections.contains(QStringLiteral("news")) && !sections.contains(QStringLiteral("end"))) {
        plan.system = -1;
        plan.unfetched = true;
    }

    // Whether the update can start, and what to read first.
    const QStringList snapshots = sections.value(QStringLiteral("snapshots"));
    plan.snapshots = snapshots.contains(QStringLiteral("yes"));
    // Looking around in a restore point: its lock came with it, taken while
    // pacman ran, and is no cut-off update.
    plan.inside = !sections.value(QStringLiteral("inside")).isEmpty();
    plan.cutOff = !plan.inside && sections.value(QStringLiteral("busy")).contains(QStringLiteral("stuck"));
    // Going back is the only way to finish one that left a package half
    // changed; with no restore points, the rest can still update.
    plan.returns = sections.value(QStringLiteral("returns")).value(0).toInt();
    const bool checking = sections.value(QStringLiteral("busy")).contains(QStringLiteral("checking"));
    plan.halfway = !plan.inside && !checking && !sections.value(QStringLiteral("halfway")).isEmpty();
    if (plan.halfway && (plan.snapshots || plan.returns > 0))
        plan.cutOff = true;
    else if (plan.halfway)
        plan.warnings.append(QStringLiteral("An earlier update was cut off and left part of the system half changed. "
                                            "Health check says what to ask."));
    if (plan.inside && plan.returns > 0)
        plan.blockers.append(QStringLiteral("An update was cut off, so this computer started from the restore point taken just before "
                                            "it, and updates wait. Keep it from Restore points, restart, then update again."));
    else if (plan.inside)
        plan.blockers.append(QStringLiteral("This computer was started from a restore point, so updates wait. Keep it from Restore "
                                            "points, or restart as usual, then update."));
    else if (plan.halfway && plan.returns > 0)
        plan.blockers.append(QStringLiteral("An update was cut off and left part of the system half changed. Restart to go back to "
                                            "the restore point taken just before it, keep that one, then update again."));
    else if (plan.halfway && plan.snapshots)
        plan.blockers.append(QStringLiteral("An update was cut off and left part of the system half changed. Go back to the "
                                            "restore point from before that update, then update again."));
    else if (plan.cutOff)
        plan.blockers.append(QStringLiteral("An update or install was cut off, so nothing can install until it's put right. "
                                            "Open Update to do that."));
    else if (checking)
        plan.blockers.append(QStringLiteral("inputOS is checking what the last update left when it was cut off. "
                                            "Try again in a few minutes."));
    else if (!sections.value(QStringLiteral("busy")).isEmpty())
        plan.blockers.append(QStringLiteral("Something else is installing right now. Try again when it has finished."));

    bool ok = false;
    const qint64 freeKb = sections.value(QStringLiteral("free")).value(0).toLongLong(&ok);
    if (ok) {
        const double gb = freeKb / 1024.0 / 1024.0;
        if (gb < 2)
            plan.blockers.append(QStringLiteral("Only %1 GB is free, and an update needs room to unpack. "
                                                "Free up some space first.").arg(gb, 0, 'f', 1));
        else if (gb < 5)
            plan.warnings.append(QStringLiteral("Space is getting low: %1 GB free.").arg(gb, 0, 'f', 1));
    }

    bool onMains = false;
    bool hasMains = false;
    int battery = -1;
    for (const QString &line : sections.value(QStringLiteral("power"))) {
        if (line.startsWith(QLatin1String("ac "))) {
            hasMains = true;
            onMains = onMains || line.mid(3).trimmed() == QLatin1String("1");
        } else if (line.startsWith(QLatin1String("battery "))) {
            const int level = line.mid(8).trimmed().toInt(&ok);
            if (ok)
                battery = battery < 0 ? level : std::min(battery, level);
        }
    }
    if (hasMains && !onMains && battery >= 0) {
        if (battery < 50)
            plan.blockers.append(QStringLiteral("Plug in first: the battery is at %1%, and an update that stops "
                                                "halfway can leave the computer unable to start.").arg(battery));
        else
            plan.warnings.append(QStringLiteral("Plugging in is safer. The battery is at %1%.").arg(battery));
    }

    if (!plan.snapshots)
        plan.warnings.append(QStringLiteral("This computer doesn't take restore points, so this update can't be "
                                            "gone back from."));

    // Shuffle is installed as a package, or from its own folder: either way
    // its panels and Cards are built for the Plasma and KWin there now.
    const bool shuffle = !sections.value(QStringLiteral("shuffle")).isEmpty();
    const auto kwin = std::find_if(plan.list.cbegin(), plan.list.cend(), [](const Package &p) {
        return p.name == QLatin1String("kwin") && !p.from.isEmpty();
    });
    if (shuffle && !plan.plasmaTo.isEmpty() && plan.plasmaTo != plan.plasmaFrom) {
        plan.desktopRisk = true;
        plan.warnings.append(QStringLiteral("This brings KDE Plasma %1. Check Shuffle has its update for Plasma %1 "
                                            "first, or parts of Shuffle may not start after the restart.")
                                 .arg(plan.plasmaTo));
    } else if (shuffle && kwin != plan.list.cend() && kwin->step) {
        plan.desktopRisk = true;
        plan.warnings.append(QStringLiteral("This brings KWin %1, which draws the windows. Check Shuffle has its "
                                            "update for it first, or Shuffle's Cards may not start after the restart.")
                                 .arg(minorOf(kwin->to.section(QLatin1Char(':'), -1))));
    }

    // Something installed holds part of the update back: pacman named what
    // it can't update yet, and the rest of the update is sorted into what is
    // tied to those and what can go ahead without them.
    QStringList holders;
    for (const QString &line : sections.value(QStringLiteral("hold"))) {
        const QRegularExpressionMatch m = holdLine().match(line);
        if (!m.hasMatch())
            continue;
        if (!plan.heldFirst.contains(m.captured(1)))
            plan.heldFirst.append(m.captured(1));
        if (!holders.contains(m.captured(3)))
            holders.append(m.captured(3));
    }
    if (!plan.heldFirst.isEmpty() && plan.system > 0) {
        QStringList candidates;
        for (const Package &p : std::as_const(plan.list))
            candidates.append(p.name);
        const QStringList held = heldClosure(plan.heldFirst, candidates, sections.value(QStringLiteral("local")),
                                             sections.value(QStringLiteral("sync")));
        for (const Package &p : std::as_const(plan.list))
            (held.contains(p.name) ? plan.held : plan.rest).append(p);
        plan.heldFor = heldForName(holders.value(0), shuffle);
        // Shuffle's own warning before a desktop step is the hold's to say.
        if (plan.heldFor == QLatin1String("Shuffle")) {
            plan.desktopRisk = false;
            plan.warnings.removeIf([](const QString &w) { return w.contains(QLatin1String("Check Shuffle has its")); });
        }
    }

    // The lock is gone, but the cut-off update's last steps weren't taken: the
    // next update takes them, and with none to install they are offered alone.
    if (!plan.inside && !plan.cutOff && !plan.halfway && !checking && !sections.value(QStringLiteral("unfinished")).isEmpty()) {
        if (plan.system > 0 && (plan.held.isEmpty() || !plan.rest.isEmpty())) {
            plan.warnings.append(QStringLiteral("An earlier update was cut off before its last steps. This one takes them. "
                                                "Don't restart before it's done."));
        } else {
            plan.cutOff = true;
            plan.blockers.append(QStringLiteral("An update was cut off before its last steps. Open Update to finish it, and don't "
                                                "restart before then."));
        }
    }

    // News Arch posted since the last update, or in the last two weeks when
    // the last update isn't known.
    QDateTime since = logTime(sections.value(QStringLiteral("lastupdate")).value(0));
    if (since.isValid())
        plan.lastUpdate = QLocale().toString(since.toLocalTime().date(), QStringLiteral("dddd, d MMMM"));
    else
        since = now.addDays(-14);
    for (const News &n : readNews(news)) {
        if (n.posted > since)
            plan.news.append(n);
    }
    if (!plan.news.isEmpty())
        plan.warnings.prepend(plan.news.size() == 1
                                  ? QStringLiteral("Arch posted a notice since your last update. Read it first: "
                                                   "some updates need a step by hand.")
                                  : QStringLiteral("Arch posted %1 notices since your last update. Read them first: "
                                                   "some updates need a step by hand.").arg(plan.news.size()));
    return plan;
}

QStringList SystemUpdate::heldClosure(const QStringList &first, const QStringList &candidates, const QStringList &local,
                                      const QStringList &sync)
{
    struct Node {
        QStringList deps;
        QStringList provides;
    };
    const auto read = [](const QStringList &lines) {
        QHash<QString, Node> graph;
        for (const QString &line : lines) {
            const QStringList fields = line.split(QLatin1Char('|'));
            if (fields.size() < 3 || fields.at(0).trimmed().isEmpty())
                continue;
            const QString name = fields.at(0).trimmed();
            if (graph.contains(name))
                continue;
            const auto names = [](const QString &field) {
                QStringList found;
                for (const QString &word : field.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
                    if (word == QLatin1String("None"))
                        continue;
                    // The name without its version: "glibc>=2.40" to "glibc".
                    static const QRegularExpression version(QStringLiteral("[<>=].*$"));
                    found.append(QString(word).remove(version));
                }
                return found;
            };
            graph.insert(name, Node{names(fields.at(1)), names(fields.at(2))});
        }
        return graph;
    };
    const QHash<QString, Node> installed = read(local);
    const QHash<QString, Node> coming = read(sync);
    const QSet<QString> update(candidates.cbegin(), candidates.cend());

    // Which packages answer to a name, now and after the update.
    QHash<QString, QStringList> providersNow;
    QHash<QString, QStringList> providersAfter;
    for (auto it = installed.cbegin(); it != installed.cend(); ++it) {
        providersNow[it.key()].append(it.key());
        for (const QString &name : it->provides)
            providersNow[name].append(it.key());
        if (!coming.contains(it.key())) {
            providersAfter[it.key()].append(it.key());
            for (const QString &name : it->provides)
                providersAfter[name].append(it.key());
        }
    }
    for (auto it = coming.cbegin(); it != coming.cend(); ++it) {
        providersAfter[it.key()].append(it.key());
        for (const QString &name : it->provides)
            providersAfter[name].append(it.key());
    }
    // Every package reached from those given, through what each needs: as
    // installed now, or as the update brings it.
    const auto reach = [&](const QStringList &from, bool after, const std::function<bool(const QString &)> &stop) {
        QSet<QString> seen;
        QStringList queue = from;
        while (!queue.isEmpty()) {
            const QString name = queue.takeLast();
            if (seen.contains(name))
                continue;
            seen.insert(name);
            if (stop && stop(name))
                return seen;
            const Node *node = nullptr;
            if (const auto c = coming.constFind(name); after && c != coming.cend())
                node = &*c;
            else if (const auto i = installed.constFind(name); i != installed.cend())
                node = &*i;
            if (!node)
                continue;
            const QHash<QString, QStringList> &providers = after ? providersAfter : providersNow;
            for (const QString &dep : node->deps)
                queue.append(providers.value(dep, QStringList{dep}));
        }
        return seen;
    };

    QSet<QString> held(first.cbegin(), first.cend());
    for (bool grew = true; grew;) {
        grew = false;
        // What the held packages use, as installed: updating it could take
        // something they need from under them.
        const QSet<QString> used = reach(QStringList(held.cbegin(), held.cend()), false, {});
        for (const QString &name : used) {
            if (update.contains(name) && !held.contains(name)) {
                held.insert(name);
                grew = true;
            }
        }
        // What uses the held packages, as the update brings it: built
        // against their new versions, it can't run on the ones kept.
        for (const QString &name : candidates) {
            if (held.contains(name))
                continue;
            const QSet<QString> path = reach({name}, true, [&](const QString &n) { return n != name && held.contains(n); });
            if (std::any_of(path.cbegin(), path.cend(), [&](const QString &n) { return n != name && held.contains(n); })) {
                held.insert(name);
                grew = true;
            }
        }
    }
    QStringList found;
    for (const QString &name : candidates) {
        if (held.contains(name))
            found.append(name);
    }
    return found;
}

QString SystemUpdate::whyFailed(const QString &output, int exitCode)
{
    if (exitCode != 126 && exitCode != 127) {
        if (output.contains(QLatin1String("split-rock-admin: held:")))
            return QStringLiteral("Something new arrived that's tied to the updates still waiting, so nothing was changed. "
                                  "Open Update again to see what can go ahead now.");
        if (const QRegularExpressionMatch m = holdLine().match(output); m.hasMatch())
            return QStringLiteral("Some updates are waiting for %1's matching build, so nothing was changed. "
                                  "Open Update again to update the rest.")
                .arg(heldForName(m.captured(3), true));
        // Its lists are the newest there are, so a package missing from the
        // server is one still being copied there.
        if (output.contains(QLatin1String("failed to retrieve some files")) && output.contains(QLatin1String("returned error: 404")))
            return QStringLiteral("Some updates haven't reached the download server yet, so nothing was changed. "
                                  "Try again in a few hours.");
    }
    return Chore::whyFailed(output, exitCode, QStringLiteral("The update"));
}

bool SystemUpdate::startFilesFailed(const QString &output)
{
    // pacman ends well even when a last step fails. Other steps fail without
    // harm, so only the start-up files count: an image that wasn't made, or no room.
    static const QRegularExpression step(QStringLiteral("^error: command failed to execute correctly"), QRegularExpression::MultilineOption);
    static const QRegularExpression files(QStringLiteral("^==> ERROR: .*generation FAILED|(initramfs|vmlinuz|/boot|/efi).*No space left on device"),
                                          QRegularExpression::MultilineOption);
    return step.match(output).hasMatch() && files.match(output).hasMatch();
}

bool SystemUpdate::keepStartFilesNote(const QString &output)
{
    static const QRegularExpression made(QStringLiteral("image generation successful"), QRegularExpression::CaseInsensitiveOption);
    const bool failed = startFilesFailed(output);
    if (failed)
        noteStartFilesMissing();
    else if (made.match(output).hasMatch())
        forgetStartFilesMissing();
    return failed;
}

void SystemUpdate::readAfter(const QString &output, Result &result)
{
    QString section;
    for (const QString &raw : output.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1String("@@ "))) {
            section = line.mid(3);
            continue;
        }
        if (line.isEmpty())
            continue;
        if (section == QLatin1String("kernel") && line == QLatin1String("restart"))
            result.restart = true;
        else if (section == QLatin1String("settings"))
            result.settingsFiles.append(line);
        else if (section == QLatin1String("failed"))
            result.failedServices.append(line);
    }
}

void SystemUpdate::check()
{
    if (busy() || m_refreshing)
        return;
    m_plan = Plan();
    m_result = Result();
    m_cutOffNote.clear();
    m_mode = Mode::Everything;
    clearProgress();
    setStage(QStringLiteral("looking"));
    if (m_quickScript.isEmpty()) {
        look();
        return;
    }
    // The list the last fetch left shows at once, Core's every few hours or
    // this card's; the fresh look follows and puts it right in place.
    run(asPerson(m_quickScript), 15000, [this](int, const QString &output) {
        const Plan quick = readLook(output);
        if (output.startsWith(QLatin1String("@@ stale")) || quick.system < 0) {
            look();
            return;
        }
        settle(quick, [this](Plan settled) {
            // An old list can show what waits, never that nothing does: the
            // card kept looking until the fresh look said so, or it read "up
            // to date" and then "1 update is waiting" (0.2.test6 E11).
            if (settled.nothing() && !settled.cutOff && !settled.inside) {
                refresh();
                return;
            }
            m_plan = settled;
            settleStage();
            Q_EMIT changed();
            // What was cut off comes first; the fresh look follows it.
            if (!m_plan.cutOff && !m_plan.inside)
                refresh();
        });
    }, {}, AtTimeLimit::WholeGroup);
}

void SystemUpdate::refresh()
{
    m_refreshing = true;
    run(asPerson(m_lookScript), 90000, [this](int, const QString &output) { settle(readLook(output), [this](Plan now) {
        m_refreshing = false;
        if (!now.unfetched)
            Q_EMIT looked();
        if (stage() == QLatin1String("rechecking") && m_recheckRead) {
            const QStringList read = *m_recheckRead;
            m_recheckRead.reset();
            afterRecheck(read, now);
            return;
        }
        // The person may have read on, to the question before a desktop
        // step: it stands while the list is the same.
        if (stage() == QLatin1String("confirming") && now.fingerprint() == m_plan.fingerprint() && now.blockers.isEmpty())
            return;
        const bool stillLooking = stage() == QLatin1String("looking");
        if (!stillLooking && stage() != QLatin1String("ready") && stage() != QLatin1String("nothing") && stage() != QLatin1String("confirming")
            && !(stage() == QLatin1String("failed") && m_startFilesHeld))
            return;
        // The list the last fetch left still stands when this one fails, and
        // Update looks again before it installs. That nothing is waiting
        // can't be said from an old list.
        if (!stillLooking && now.unfetched && !now.cutOff && !now.inside && stage() != QLatin1String("nothing"))
            return;
        m_plan = now;
        settleStage();
        setWaiting(m_plan);
        Q_EMIT changed();
    }); });
}

void SystemUpdate::settleStage()
{
    // "Nothing needs doing" isn't so while the last update's start-up files are missing.
    m_startFilesHeld = stageFor(m_plan) == QLatin1String("nothing") && startFilesMissing();
    if (m_startFilesHeld) {
        m_result.ok = false;
        m_result.why = startFilesWords(false);
    }
    setStage(m_startFilesHeld ? QStringLiteral("failed") : stageFor(m_plan));
}

QString SystemUpdate::stageFor(const Plan &plan)
{
    if (plan.inside)
        return QStringLiteral("inside");
    // Nothing installs until it's put right, whatever is waiting.
    if (plan.cutOff)
        return QStringLiteral("cutoff");
    return plan.unfetched ? QStringLiteral("unfetched") : plan.nothing() ? QStringLiteral("nothing") : QStringLiteral("ready");
}

void SystemUpdate::look()
{
    // checkupdates fetches the lists, so it may take a while on a slow line.
    run(asPerson(m_lookScript), 90000, [this](int, const QString &output) { settle(readLook(output), [this](Plan plan) {
        m_plan = plan;
        qInfo().noquote() << (m_plan.unfetched ? QStringLiteral("%1: the lists of updates couldn't be fetched").arg(productName())
                                               : QStringLiteral("%1: %2 system updates, %3 apps, %4 community waiting")
                                                     .arg(productName()).arg(m_plan.system).arg(m_plan.apps).arg(m_plan.community));
        settleStage();
        setWaiting(m_plan);
        Q_EMIT changed();
        if (!m_plan.unfetched)
            Q_EMIT looked();
    }); });
}

void SystemUpdate::lookOnce(std::function<void(const Plan &)> done)
{
    run(asPerson(m_lookScript), 90000, [this, done](int, const QString &output) {
        settle(readLook(output), [done](Plan plan) { done(plan); });
    });
}

void SystemUpdate::settle(Plan plan, std::function<void(Plan)> then)
{
    if (plan.held.isEmpty() || plan.rest.isEmpty() || m_restScript.isEmpty()) {
        then(plan);
        return;
    }
    QStringList names;
    for (const Package &p : std::as_const(plan.held))
        names.append(p.name);
    run(asPerson(m_restScript, {names.join(QLatin1Char(','))}), 30000, [plan, names, then](int exitCode, const QString &output) mutable {
        // pacman's own look at the rest: it went through, and brings none
        // of what is held.
        static const QRegularExpression fetched(QStringLiteral(R"(^(\S+)\s+(\S+)\s+(\d+)$)"));
        bool ok = exitCode == 0;
        for (const QString &line : output.split(QLatin1Char('\n'))) {
            const QRegularExpressionMatch m = fetched.match(line.trimmed());
            if (!m.hasMatch())
                continue;
            if (names.contains(m.captured(1))) {
                ok = false;
                break;
            }
            for (Package &p : plan.rest) {
                if (p.name == m.captured(1))
                    p.size = m.captured(3).toLongLong();
            }
        }
        plan.restOk = ok;
        then(plan);
    });
}

void SystemUpdate::peek()
{
    if (m_peeking || busy() || !stage().isEmpty())
        return;
    m_peeking = true;
    run(asPerson(m_lookScript), 90000, [this](int, const QString &output) {
        m_peeking = false;
        setWaiting(readLook(output));
    });
}

void SystemUpdate::setWaiting(const Plan &plan)
{
    // A look that fails leaves the last count standing.
    if (plan.unfetched)
        return;
    const int waiting = plan.system < 0 ? -1 : plan.system + plan.apps;
    if (waiting == m_waiting)
        return;
    m_waiting = waiting;
    Q_EMIT waitingChanged();
}

void SystemUpdate::startRest()
{
    if (stage() != QLatin1String("ready") || !m_plan.blockers.isEmpty() || m_plan.held.isEmpty() || !m_plan.restOk
        || m_plan.rest.isEmpty())
        return;
    m_mode = Mode::Rest;
    recheck();
}

void SystemUpdate::startApps()
{
    if (stage() != QLatin1String("ready") || !m_plan.blockers.isEmpty() || m_plan.apps <= 0)
        return;
    m_mode = Mode::Apps;
    recheck();
}

void SystemUpdate::start()
{
    if (stage() != QLatin1String("ready") || !m_plan.blockers.isEmpty())
        return;
    m_mode = Mode::Everything;
    if (m_plan.desktopRisk) {
        setStage(QStringLiteral("confirming"));
        return;
    }
    recheck();
}

void SystemUpdate::confirm()
{
    if (stage() == QLatin1String("confirming"))
        recheck();
}

void SystemUpdate::again()
{
    // The same update, looked at once more first: something new can have
    // arrived while the person decided.
    if (stage() == QLatin1String("failed"))
        recheck();
}

void SystemUpdate::passwordAgain()
{
    if (stage() != QLatin1String("failed") || !m_result.passwordWrong)
        return;
    // A wrong password changed nothing, and the list was checked a moment
    // ago: the password is asked again at once (0.2.test4 W1: a minute's
    // look before each try). Later than that, the list is looked at first.
    if (m_checkedAt.isValid() && m_checkedAt.elapsed() < 120000)
        update();
    else
        recheck();
}

void SystemUpdate::recheck()
{
    // The update installs what is newest when it runs, so the list the person
    // read is checked again first: something new can arrive in between.
    setStage(QStringLiteral("rechecking"));
    const QStringList read = m_plan.fingerprint();
    if (m_refreshing) {
        m_recheckRead = read;
        return;
    }
    run(asPerson(m_lookScript), 90000, [this, read](int, const QString &output) {
        settle(readLook(output), [this, read](Plan now) { afterRecheck(read, now); });
    });
}

void SystemUpdate::afterRecheck(const QStringList &read, Plan now)
{
    if (!now.unfetched && now.fingerprint() == read && now.blockers.isEmpty() && (m_mode != Mode::Rest || now.restOk)) {
        m_plan = now;
        m_checkedAt.start();
        update();
        return;
    }
    now.changed = !now.unfetched && now.fingerprint() != read;
    qInfo().noquote() << QStringLiteral("%1: the update changed since it was read, %2 system updates now")
                             .arg(productName()).arg(now.system);
    m_plan = now;
    settleStage();
    setWaiting(m_plan);
    Q_EMIT changed();
}

void SystemUpdate::update()
{
    // Written down, with how to go back, before anything changes.
    m_id = QStringLiteral("update-%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    const bool restorePoints = m_plan.snapshots && snap() == QLatin1String("1");
    // What this update installs: everything, all but what is held, or only
    // the apps.
    const int system = m_mode == Mode::Apps ? 0 : m_mode == Mode::Rest ? int(m_plan.rest.size()) : m_plan.system;
    QString title = system > 0 ? QStringLiteral("Updated the computer (%1 packages)").arg(system) : QStringLiteral("Updated the computer");
    if (m_mode == Mode::Apps)
        title = QStringLiteral("Updated the apps (%1)").arg(m_plan.apps);
    else if (m_mode == Mode::Rest)
        title = QStringLiteral("Updated the computer (%1 packages; %2 left waiting for %3)")
                    .arg(system).arg(m_plan.held.size()).arg(m_plan.heldFor);
    QString unrecorded;
    if (!writeDown(m_id, title,
                   restorePoints && system > 0
                       ? QStringLiteral("Go back to the restore point taken just before, from the Restore points card")
                       : QString(),
                   &unrecorded)) {
        m_result = Result();
        m_result.why = QStringLiteral("Nothing was changed: it couldn't be written in the notebook first. %1").arg(unrecorded);
        finish(QString());
        return;
    }
    clearProgress();
    m_arrived.clear();
    m_arriving.clear();
    m_fetching = false;
    m_count = std::max(0, system);
    setProgress(0, m_count);
    m_output.clear();
    m_result.heldBack = m_mode == Mode::Everything ? 0 : m_mode == Mode::Rest ? int(m_plan.held.size()) : m_plan.system;
    m_result.heldFor = m_result.heldBack > 0 ? m_plan.heldFor : QString();
    setStage(QStringLiteral("updating"));

    if (system == 0) {
        afterSystem(0, QString());
        return;
    }
    setNow(QStringLiteral("Waiting for your password"));
    QStringList program;
    if (m_mode == Mode::Rest) {
        QStringList arguments{productName(), snap()};
        for (const Package &p : std::as_const(m_plan.held))
            arguments.append(p.name);
        program = asAdmin(QStringLiteral("update-rest"), arguments);
    } else {
        program = asAdmin(QStringLiteral("update"), {productName(), snap()});
    }
    qInfo().noquote() << QStringLiteral("%1: updating the system").arg(productName());
    // Never stopped by a timer: an update cut off halfway can leave the
    // computer unable to start.
    run(program, -1, [this](int exitCode, const QString &output) { afterSystem(exitCode, output); },
        [this](const QString &line) {
            appendLog(line);
            const Step step = pacmanStep(line, done(), m_count);
            // pacman names a package as it begins it, so one is in once the
            // next begins, or once pacman goes on to finish up.
            if (step.counts)
                nextArrives(step.name);
            else if (line.trimmed().startsWith(QLatin1String(":: Running post-transaction hooks")))
                nextArrives(QString());
            if (step.total > 0)
                m_count = step.total;
            if (line.startsWith(QLatin1String(":: Retrieving packages")))
                m_fetching = true;
            else if (step.counts)
                m_fetching = false;
            setProgress(done() + (step.counts ? 1 : 0), m_fetching ? 0 : m_count);
            if (!step.now.isEmpty())
                setNow(step.now);
        });
}

void SystemUpdate::nextArrives(const QString &name)
{
    if (!m_arriving.isEmpty())
        m_arrived.append(m_arriving);
    m_arriving = name;
}

void SystemUpdate::afterSystem(int exitCode, const QString &output)
{
    m_output = output;
    static const QRegularExpression pre(QStringLiteral("split-rock-pre=(\\d+)"));
    static const QRegularExpression post(QStringLiteral("split-rock-post=(\\d+)"));
    if (const QRegularExpressionMatch m = pre.match(output); m.hasMatch())
        m_result.pre = m.captured(1).toInt();
    if (const QRegularExpressionMatch m = post.match(output); m.hasMatch())
        m_result.post = m.captured(1).toInt();
    // Nothing changed, so its restore points are gone again.
    if (output.contains(QLatin1String("split-rock-dropped=")))
        m_result.pre = m_result.post = -1;
    m_result.installed = done();
    if (exitCode == 0)
        nextArrives(QString());
    m_result.passwordWrong = exitCode == 126 && output.contains(QLatin1String("Not allowed: the password wasn't right."));
    if (exitCode != 0) {
        m_result.ok = false;
        m_result.why = whyFailed(output, exitCode);
        qInfo().noquote() << QStringLiteral("%1: the update failed, exit code %2").arg(productName()).arg(exitCode);
        finish(output);
        return;
    }
    const bool failed = keepStartFilesNote(output);
    // Also from an update before this one, where this one didn't make them either.
    if (failed || startFilesMissing()) {
        m_result.ok = false;
        m_result.why = startFilesWords(failed && m_result.pre > 0);
        finish(output);
        return;
    }
    const auto after = [this] {
        setNow(QStringLiteral("Looking over the computer"));
        run(asPerson(m_afterScript), 30000, [this](int, const QString &afterOutput) {
            readAfter(afterOutput, m_result);
            m_result.restart = m_result.restart || (m_plan.restartLikely && m_result.installed > 0);
            // pacman ends well when its lists show nothing to do.
            m_result.ok = m_result.installed > 0 || !m_output.contains(QLatin1String("there is nothing to do"));
            if (!m_result.ok)
                m_result.why = QStringLiteral("The system found nothing to install for itself. Its lists of "
                                              "updates may be behind. Try again in a few hours.");
            finish(m_output);
        });
    };
    if (m_plan.apps <= 0) {
        after();
        return;
    }
    setNow(QStringLiteral("Updating your apps"));
    run(asPerson(m_appsScript), 30 * 60000,
        [this, after](int appsExit, const QString &appsOutput) {
            m_result.appsUpdated = appsExit == 0;
            m_output += QLatin1Char('\n') + appsOutput;
            after();
        },
        [this](const QString &line) {
            appendLog(line);
            Q_EMIT progressChanged();
        });
}

void SystemUpdate::finish(const QString &output)
{
    setNow(QString());
    setStage(m_result.ok ? QStringLiteral("done") : QStringLiteral("failed"));
    if (m_result.ok && m_waiting != m_result.heldBack) {
        m_waiting = m_result.heldBack;
        Q_EMIT waitingChanged();
    }
    Q_EMIT changed();
    Q_EMIT finished(m_result, output);
    if (m_id.isEmpty())
        return;
    QString tail = output;
    if (tail.size() > 3000)
        tail = QStringLiteral("...") + tail.right(3000);
    report(std::exchange(m_id, QString()), m_result.ok,
           m_result.ok ? QStringLiteral("Updated the computer") : QStringLiteral("The update didn't finish"),
           QStringLiteral("%1 ran its own Update card, which the person started. %2\n"
                          "Restart needed: %3. Settings files left beside the person's own (.pacnew): %4. "
                          "Services that failed after: %5.\nThe end of the output:\n%6\n\n"
                          "Tell the person in plain words what needs them, if anything. Don't propose the "
                          "update again.")
               .arg(productName(),
                    m_result.ok ? QStringLiteral("It finished, %1 packages installed.%2")
                                      .arg(m_result.installed)
                                      .arg(m_result.heldBack > 0
                                               ? QStringLiteral(" %1 updates were left waiting for %2's matching build, which "
                                                                "the person chose.")
                                                     .arg(m_result.heldBack)
                                                     .arg(m_result.heldFor)
                                               : QString())
                                : QStringLiteral("It failed: %1").arg(m_result.why),
                    m_result.restart ? QStringLiteral("yes") : QStringLiteral("no"),
                    m_result.settingsFiles.isEmpty() ? QStringLiteral("none") : m_result.settingsFiles.join(QStringLiteral(", ")),
                    m_result.failedServices.isEmpty() ? QStringLiteral("none") : m_result.failedServices.join(QStringLiteral(", ")),
                    tail.isEmpty() ? QStringLiteral("(none)") : tail));
}

} // namespace splitrock
