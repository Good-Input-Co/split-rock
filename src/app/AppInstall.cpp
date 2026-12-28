// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/AppInstall.h"

#include "app/Product.h"
#include "app/SpaceCleanup.h"
#include "core/AppStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDebug>
#include <QHash>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <utility>

#include <signal.h>
#include <unistd.h>

namespace splitrock {

namespace {

// Shell, run as the person: the web apps and Android apps in their own app
// menu, as "web<TAB>desktop file id<TAB>name<TAB>icon" and
// "android<TAB>package<TAB>name<TAB>icon". A Chromium-family browser writes a web
// app's entry with --app-id= in its command; Waydroid writes an Android app's
// as "waydroid app launch" and its package.
// The system's launchers, as "file<TAB>Name<TAB>Icon", then who owns each.
#define SPLITROCK_MENU R"SH(echo "@@ menu"
for f in /usr/share/applications/*.desktop; do
    [ -f "$f" ] || continue
    grep -qiE '^(NoDisplay|Hidden)=true' "$f" && continue
    printf '%s\t%s\t%s\n' "${f##*/}" "$(sed -n 's/^Name=//p' "$f" | head -n 1)" "$(sed -n 's/^Icon=//p' "$f" | head -n 1)"
done
echo "@@ owners"
pacman -Qo /usr/share/applications/*.desktop 2>/dev/null
)SH"

#define SPLITROCK_LOCAL_APPS R"SH(for f in "${XDG_DATA_HOME:-$HOME/.local/share}"/applications/*.desktop; do
    [ -f "$f" ] || continue
    grep -qiE '^(NoDisplay|Hidden)=true' "$f" && continue
    name=$(sed -n 's/^Name=//p' "$f" | head -n 1)
    icon=$(sed -n 's/^Icon=//p' "$f" | head -n 1)
    command=$(sed -n 's/^Exec=//p' "$f" | head -n 1)
    case $command in
    *--app-id=*) printf 'web\t%s\t%s\t%s\n' "${f##*/}" "$name" "$icon" ;;
    *"waydroid app launch "*) printf 'android\t%s\t%s\t%s\n' "${command##*waydroid app launch }" "$name" "$icon" ;;
    esac
done
)SH"

// Run as the person, with what they asked for as $1: the apps the system's
// shelf describes for it, and what is installed already. It ends in "@@ more"
// where Flathub can be looked through too, which FlathubSearchScript does
// after: loading its list the first time takes far longer than all of this.
const QString SearchScript = QStringLiteral(R"SH(export LANG=C LC_ALL=C
echo "@@ shelf"
command -v appstreamcli >/dev/null 2>&1 && appstreamcli search -- "$1" 2>/dev/null
# A package asked for by its exact name, such as llama.cpp, which no app
# description lists, as a block shaped like appstreamcli's.
case $1 in
*[!A-Za-z0-9.+_-]*) ;;
*)
    for name in "$1" "$(printf '%s' "$1" | tr . -)"; do
        summary=$(pacman -Si -- "$name" 2>/dev/null | sed -n 's/^Description *: //p' | head -n 1)
        [ -n "$summary" ] || continue
        printf 'Identifier: %s\nName: %s\nSummary: %s\nPackage: %s\n---\n' "$name" "$name" "$summary" "$name"
        break
    done
    ;;
esac
echo "@@ installed"
pacman -Qq 2>/dev/null
command -v flatpak >/dev/null 2>&1 && flatpak list --app --columns=application 2>/dev/null
echo "@@ owned"
pacman -Qqe 2>/dev/null
command -v flatpak >/dev/null 2>&1 && flatpak list --app --columns=application,name 2>/dev/null
)SH" SPLITROCK_MENU R"SH(echo "@@ local"
)SH" SPLITROCK_LOCAL_APPS R"SH(command -v flatpak >/dev/null 2>&1 && echo "@@ more"
echo "@@ end"
)SH");

// Run as the person: Flathub's apps for $1, in the columns readSearch takes.
// Flatpak says "No matches found", and that all is well, when it never got
// Flathub's list, as without a connection: with no list here and nothing
// found, this fails instead.
const QString FlathubSearchScript = QStringLiteral(R"SH(export LANG=C LC_ALL=C
found=$(flatpak search --columns=application,name,description,remotes -- "$1" 2>/dev/null) || exit 1
printf '%s\n' "$found"
case $found in
*"	"*) exit 0 ;;
esac
for list in "${XDG_DATA_HOME:-$HOME/.local/share}"/flatpak/appstream/*/*/active/appstream.xml* \
    /var/lib/flatpak/appstream/*/*/active/appstream.xml*; do
    [ -s "$list" ] && exit 0
done
exit 3
)SH");

// Run as the person when the card opens: the same search for a word nothing
// has, so Flatpak brings its list of Flathub's apps up to date before it is
// needed. It does that once a day. Not on a connection NetworkManager calls
// metered (1), or guesses is (3), where a search the person asks for still does.
const QString FlathubListScript = QStringLiteral(R"SH(command -v flatpak >/dev/null 2>&1 || exit 0
case $(busctl --system get-property org.freedesktop.NetworkManager /org/freedesktop/NetworkManager org.freedesktop.NetworkManager Metered 2>/dev/null) in
"u 1" | "u 3") exit 0 ;;
esac
flatpak search --columns=application -- zzsplitrockzz >/dev/null 2>&1
)SH");

// Run as the person: removes a web app, $1 its desktop file id, through the
// browser that installed it, as the browser's own uninstall does; deleting
// only the entry would see the browser write it again. The rest of the
// arguments are that command, read from the entry by AppInstall::webUninstall:
// it opens the app itself, as its own entry does, and the person picks
// Uninstall from the app window's own menu, which asks the browser's own
// Remove. Chromium's --uninstall-app-id isn't used, since a running browser
// ignores it, and it won't open chrome:// pages from a command. The browser
// stays open after, so it is left running, and the entry going is what says
// it's done.
const QString WebRemoveScript = QStringLiteral(R"SH(export LANG=C LC_ALL=C
file=${XDG_DATA_HOME:-$HOME/.local/share}/applications/$1
[ -f "$file" ] || exit 0
shift
command -v "$1" >/dev/null 2>&1 || { echo "refused: the browser is gone"; exit 1; }
echo "Opening the app"
# A browser already running takes the app over and the command ends at
# once; otherwise the command is the browser itself, and its ending, however
# soon, means the app's window was closed. Whether one runs is looked at
# before, by the names its programs run under; a Flatpak browser counts as
# running. Either way the app's window is watched too, and Stop waiting is
# there if neither can tell.
names=${1##*/}
case $names in
google-chrome*) names="$names chrome" ;;
brave*) names="$names brave" ;;
microsoft-edge*) names="$names msedge" ;;
vivaldi*) names="$names vivaldi-bin" ;;
flatpak) names= ;;
esac
own=
if [ -n "$names" ]; then
    own=1
    for name in $names; do
        pgrep -u "$(id -u)" -x "$name" >/dev/null 2>&1 && own=
    done
fi
"$@" >/dev/null 2>&1 &
pid=$!
alive() { [ -d "/proc/$pid" ] && ! grep -q '^State:[[:space:]]*Z' "/proc/$pid/status" 2>/dev/null; }
# KWin's own window search finds the app's window by its desktop file id,
# whichever browser process draws it: once seen, its going means closed.
stem=${file##*/}
stem=${stem%.desktop}
qdbus=$(command -v qdbus6 || command -v qdbus)
shown() {
    [ -n "$qdbus" ] || return 2
    found=$("$qdbus" --literal org.kde.KWin /WindowsRunner org.kde.krunner1.Match "$stem" 2>/dev/null) || return 2
    found=$(printf '%s' "$found" | sed 's/^[[:space:]]*//; s/[[:space:]]*$//')
    # A match row is printed as "[Argument: (sssida{sv}) ...]"; no match is
    # exactly the empty list, "[Argument: a(sssida{sv}) {}]". Anything else is read as not knowing.
    case $found in
    *'[Argument: (sssida{sv})'*) return 0 ;;
    '[Argument: a(sssida{sv}) {}]' | 'a(sssida{sv}) {}') return 1 ;;
    *) return 2 ;;
    esac
}
seen=
closed=
i=0
while [ -f "$file" ] && [ $i -lt 240 ]; do
    sleep 1
    i=$((i + 1))
    if [ -n "$own" ] && ! alive; then sleep 2; closed=1; break; fi
    shown
    state=$?
    if [ $state -eq 0 ]; then
        seen=1
    elif [ -n "$seen" ] && [ $state -eq 1 ]; then
        sleep 3
        closed=1
        break
    fi
done
if [ -f "$file" ]; then
    [ -n "$closed" ] && echo "refused: closed without Uninstall" || echo "refused: Uninstall wasn't picked in time"
    exit 1
fi
echo "Removed"
)SH");

// Run as the person: removes an Android app, $1 its package, from Waydroid.
// Waydroid only removes one while Android runs, so Android is started for it
// if it wasn't, and stopped again after.
const QString AndroidRemoveScript = QStringLiteral(R"SH(export LANG=C LC_ALL=C
command -v waydroid >/dev/null 2>&1 || { echo "refused: Waydroid is gone"; exit 1; }
running() { waydroid status 2>/dev/null | grep -q '^Session:.*RUNNING'; }
installed() { waydroid app list 2>/dev/null | grep -qx "packageName: $1"; }
started=
if ! running; then
    echo "Starting Android"
    waydroid session start >/dev/null 2>&1 &
    started=1
    i=0
    while ! running && [ $i -lt 90 ]; do sleep 1; i=$((i + 1)); done
    if ! running; then
        waydroid session stop >/dev/null 2>&1
        echo "refused: Android didn't start"
        exit 1
    fi
fi
gone=
i=0
while [ $i -lt 12 ]; do
    waydroid app remove "$1" 2>&1
    sleep 2
    if ! installed "$1"; then gone=1; break; fi
    sleep 5
    i=$((i + 1))
done
entry=${XDG_DATA_HOME:-$HOME/.local/share}/applications/waydroid.$1.desktop
[ -n "$gone" ] && rm -f -- "$entry"
[ -n "$started" ] && waydroid session stop >/dev/null 2>&1
if [ -z "$gone" ]; then
    echo "refused: Android kept it"
    exit 1
fi
echo "Removed"
)SH");

// Run as the person: removes a Flatpak app, $1 its id. Flatpak asks for the
// password itself when the system's apps need it. Each installation that has
// it is named: with the app in both the person's and the system's, Flatpak
// asks which and, unable to, removes nothing. One already gone is done.
const QString FlathubRemoveScript = QStringLiteral(R"SH(export LANG=C LC_ALL=C
command -v flatpak >/dev/null 2>&1 || { echo "refused: Flatpak is gone"; exit 1; }
app=$1
has() { flatpak list "$@" --app --columns=application 2>/dev/null; }
found=
gone=
for where in --user --system; do
    has $where | grep -qxF -- "$app" || continue
    found=1
    flatpak uninstall $where -y --noninteractive "$app" 2>&1 || { [ -n "$gone" ] && echo "refused: only the person's copy went"; exit 1; }
    gone=1
done
# In an installation of another name.
if [ -z "$found" ] && has | grep -qxF -- "$app"; then
    flatpak uninstall -y --noninteractive "$app" 2>&1 || exit 1
fi
echo "Removed"
)SH");

// Run as the person: whether what made an app's entry is still here. $1 is
// web, then the command its entry opens it with, or android. Prints "gone"
// when it isn't. A Flatpak browser is one of Flatpak's apps, named by the
// first word after "run" that isn't an option.
const QString MakerScript = QStringLiteral(R"SH(export LANG=C LC_ALL=C
if [ "$1" = android ]; then
    command -v waydroid >/dev/null 2>&1 || echo gone
    exit 0
fi
shift
command -v "$1" >/dev/null 2>&1 || { echo gone; exit 0; }
[ "${1##*/}" = flatpak ] && [ "$2" = run ] || exit 0
shift 2
for word in "$@"; do
    case $word in
    -*) continue ;;
    esac
    # Only Flatpak's own word that it isn't installed counts: any other
    # trouble leaves the browser to be tried.
    LANGUAGE=C flatpak info "$word" 2>&1 >/dev/null | grep -q 'not installed$' && echo gone
    exit 0
done
)SH");

// Run as the person: a Flathub app, $1 the remote and $2 its id. The
// person's own installation is used where it has the remote, which needs no
// password, else the system's, where Flatpak asks for the password itself.
// Named either way: with the remote in both, Flatpak asks which and, unable
// to, installs nothing.
const QString FlathubScript = QStringLiteral(R"SH(export LANG=C LC_ALL=C
where=
if flatpak remotes --user --columns=name 2>/dev/null | grep -qxF -- "$1"; then where=--user
elif flatpak remotes --system --columns=name 2>/dev/null | grep -qxF -- "$1"; then where=--system
fi
# The source rule (docs/REGISTER.md § Where apps come from): the Flatpak
# sources register.conf's [Sources] Flatpak= names, or on inputOS Flathub.
conf=${SPLIT_ROCK_SETTINGS:-/etc/split-rock/register.conf}
set=
[ -f "$conf" ] && set=$(awk -F= '/^[ \t]*\[/ { h = $0; gsub(/[ \t]/, "", h); on = (h == "[Sources]"); next }
    on && $1 ~ /^[ \t]*Flatpak[ \t]*$/ { sub(/^[^=]*=/, ""); print "set " $0; exit }' "$conf")
allowed=
if [ -n "$set" ]; then
    allowed=$(printf '%s\n' "${set#set }" | tr ',' ' ')
elif grep -qE '^ID="?inputos"?$' "${SPLIT_ROCK_OS_RELEASE:-/etc/os-release}" 2>/dev/null; then
    allowed=https://dl.flathub.org/repo/
fi
if [ -n "$allowed" ]; then
    url=$(flatpak remotes $where --columns=name,url 2>/dev/null | awk -v n="$1" '$1 == n { print $2; exit }')
    case " $allowed " in
    *" $url "*) ;;
    *) echo "only inputOS's own shelf and Flathub install from here, and this needs $2 (from $1)"; exit 2 ;;
    esac
fi
flatpak install $where -y --noninteractive "$1" "$2" 2>&1
)SH");

// Run as the person: what owns the app with the desktop file id $1, as
// "shelf<TAB>package<TAB>name", "flathub<TAB>id<TAB>name",
// "web<TAB>desktop file id<TAB>name" or "android<TAB>package<TAB>name", or
// nothing. The
// first copy of the file on the desktop's own search path is the one the app
// menu shows; one of the person's own that no package owns, such as a menu
// entry they edited, is passed over for the one beneath it.
const QString OwnerScript = QStringLiteral(R"SH(export LANG=C LC_ALL=C
IFS=:
for dir in "${XDG_DATA_HOME:-$HOME/.local/share}" ${XDG_DATA_DIRS:-/usr/local/share:/usr/share}; do
    file=$dir/applications/$1
    [ -f "$file" ] || continue
    name=$(sed -n 's/^Name=//p' "$file" | head -n 1)
    icon=$(sed -n 's/^Icon=//p' "$file" | head -n 1)
    if [ "$dir" = "${XDG_DATA_HOME:-$HOME/.local/share}" ]; then
        command=$(sed -n 's/^Exec=//p' "$file" | head -n 1)
        case $command in
        *--app-id=*)
            printf 'web\t%s\t%s\t%s\n' "$1" "$name" "$icon"
            exit 0
            ;;
        *"waydroid app launch "*)
            printf 'android\t%s\t%s\t%s\n' "${command##*waydroid app launch }" "$name" "$icon"
            exit 0
            ;;
        esac
    fi
    case $file in
    */flatpak/exports/share/applications/*)
        app=${1%.desktop}
        flatpak info "$app" >/dev/null 2>&1 && printf 'flathub	%s	%s	%s
' "$app" "$name" "$icon"
        exit 0
        ;;
    esac
    package=$(pacman -Qqo "$(readlink -f "$file")" 2>/dev/null | head -n 1)
    # An entry inputOS brings for an app of another package stands for that
    # app (AppInstall::entryPackage).
    case $1 in
    co.goodinput.inputos.terminal.desktop) pacman -Qq ghostty >/dev/null 2>&1 && package=ghostty ;;
    esac
    if [ -n "$package" ]; then
        printf 'shelf	%s	%s	%s
' "$package" "$name" "$icon"
        exit 0
    fi
done
)SH");

// Run as the person: opens an installed app by its package or its Flatpak
// id, its web app's desktop file id or its Android package: $1 shelf,
// flathub, web or android, and $2 the name.
const QString OpenScript = QStringLiteral(R"SH(if [ "$1" = flathub ]; then
    exec flatpak run "$2"
fi
case $1 in
web) id=${2%.desktop} ;;
android) id=waydroid.$2 ;;
*)
    desktop=$(pacman -Qlq "$2" 2>/dev/null | grep '^/usr/share/applications/.*\.desktop$' | head -n 1)
    [ -n "$desktop" ] || exit 1
    id=$(basename "$desktop" .desktop)
    ;;
esac
if command -v kstart >/dev/null 2>&1; then exec kstart --application "$id"; fi
exec gtk-launch "$id"
)SH");

// Run as the person: what Your apps lists. Each section starts with a line
// "@@ name": the packages installed on purpose, the app menu's entries as
// "file<TAB>Name<TAB>Icon", who owns each entry, each package's size, Flathub's apps
// as "id<TAB>name<TAB>size", and the person's web apps and Android apps.
// Nothing here changes anything.
const QString YoursScript = QStringLiteral(R"SH(export LANG=C LC_ALL=C
echo "@@ explicit"
pacman -Qqe 2>/dev/null
)SH" SPLITROCK_MENU R"SH(echo "@@ sizes"
pacman -Qqe 2>/dev/null | xargs -r pacman -Qi 2>/dev/null | grep -E '^(Name|Installed Size) '
echo "@@ flathub"
command -v flatpak >/dev/null 2>&1 && flatpak list --app --columns=application,name,size 2>/dev/null
echo "@@ local"
)SH" SPLITROCK_LOCAL_APPS R"SH(echo "@@ end"
)SH");

const QRegularExpression &packageName()
{
    static const QRegularExpression name(QStringLiteral("^[a-z0-9@_+][a-z0-9@._+-]*$"));
    return name;
}

const QRegularExpression &flatpakId()
{
    static const QRegularExpression id(QStringLiteral("^[A-Za-z0-9_-]+(\\.[A-Za-z0-9_-]+)+$"));
    return id;
}

const QRegularExpression &desktopFileId()
{
    static const QRegularExpression id(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9._+-]{0,200}\\.desktop$"));
    return id;
}

// The folders the person's own app entries and icons are in.
QString dataHome()
{
    return qEnvironmentVariable("XDG_DATA_HOME", QDir::homePath() + QStringLiteral("/.local/share"));
}

// The command an entry opens its app with: the first Exec= under
// [Desktop Entry], as desktops read it.
QString entryExec(const QString &path)
{
    QFile entry(path);
    if (!entry.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    bool main = false;
    while (!entry.atEnd()) {
        const QString line = QString::fromUtf8(entry.readLine()).trimmed();
        if (line.startsWith(QLatin1Char('[')))
            main = line == QLatin1String("[Desktop Entry]");
        else if (main && line.startsWith(QLatin1String("Exec=")))
            return line.mid(5);
    }
    return {};
}

// A web app or an Android app, from its "web|android<TAB>id<TAB>name" line,
// or an empty App when the line is neither or its id is shaped otherwise.
AppInstall::App localApp(const QString &line)
{
    const QStringList columns = line.split(QLatin1Char('\t'));
    AppInstall::App app;
    if (columns.size() < 2)
        return app;
    const QString source = columns.at(0).trimmed();
    const QString id = columns.at(1).trimmed();
    const bool web = source == QLatin1String("web") && desktopFileId().match(id).hasMatch();
    const bool android = source == QLatin1String("android") && flatpakId().match(id).hasMatch();
    if (!web && !android)
        return app;
    app.source = source;
    app.package = id;
    app.name = columns.value(2).trimmed();
    if (app.name.isEmpty())
        app.name = web ? id.chopped(8) : id;
    app.key = source + QLatin1Char(':') + id;
    app.icons = QStringList{columns.value(3).trimmed(), web ? id.chopped(8) : id};
    app.icons.removeAll(QString());
    app.installed = true;
    return app;
}

// The system's launchers, from SPLITROCK_MENU's "menu" and "owners" lines:
// each package's first launcher in the menu, by file, name and icon.
struct Launcher {
    QString file;
    QString name;
    QString icon;
};
QHash<QString, Launcher> launchersByPackage(const QStringList &menu, const QStringList &owners)
{
    QHash<QString, Launcher> byFile;
    for (const QString &line : menu) {
        const QStringList columns = line.split(QLatin1Char('\t'));
        if (columns.size() >= 2 && !columns.at(0).isEmpty())
            byFile.insert(columns.at(0), {columns.at(0), columns.at(1).trimmed(), columns.value(2).trimmed()});
    }
    // "/usr/share/applications/org.kde.okular.desktop is owned by okular 25.08.1-1"
    static const QRegularExpression owner(QStringLiteral(R"(^/usr/share/applications/(\S+\.desktop) is owned by (\S+) )"));
    QHash<QString, Launcher> byPackage;
    for (const QString &line : owners) {
        const QRegularExpressionMatch m = owner.match(line);
        if (!m.hasMatch())
            continue;
        const QString package = AppInstall::entryPackage(m.captured(1), m.captured(2));
        if (byPackage.contains(package))
            continue;
        const Launcher launcher = byFile.value(m.captured(1));
        if (!launcher.name.isEmpty())
            byPackage.insert(package, launcher);
    }
    return byPackage;
}

// The names an app's icon may go by, best first, without repeats or blanks.
QStringList iconNames(std::initializer_list<QString> names)
{
    QStringList list;
    for (const QString &name : names) {
        if (!name.trimmed().isEmpty() && !list.contains(name.trimmed()))
            list.append(name.trimmed());
    }
    return list;
}

} // namespace

bool AppInstall::madeForGnome(const App &app)
{
    static const QRegularExpression gnome(QStringLiteral("\\bgnome\\b"), QRegularExpression::CaseInsensitiveOption);
    const auto gnomeId = [](const QString &id) {
        return id.startsWith(QLatin1String("org.gnome.")) || id.startsWith(QLatin1String("gnome-"));
    };
    return gnomeId(app.package) || std::any_of(app.icons.cbegin(), app.icons.cend(), gnomeId)
        || gnome.match(app.name).hasMatch() || gnome.match(app.summary).hasMatch();
}

QString AppInstall::shelfName()
{
    // The system's name, as its own release file gives it: "CachyOS" from
    // "CachyOS Linux".
    static const QString name = [] {
        QFile file(QStringLiteral("/etc/os-release"));
        if (!file.open(QIODevice::ReadOnly))
            return QStringLiteral("this system");
        static const QRegularExpression line(QStringLiteral("^NAME=\"?([^\"\n]+)\"?$"), QRegularExpression::MultilineOption);
        QString found = line.match(QString::fromUtf8(file.readAll())).captured(1).trimmed();
        if (found.endsWith(QLatin1String(" Linux")))
            found.chop(6);
        return found.isEmpty() ? QStringLiteral("this system") : found;
    }();
    return name;
}

QVariantMap AppInstall::App::toMap() const
{
    return {{QStringLiteral("key"), key},
            {QStringLiteral("name"), name},
            {QStringLiteral("summary"), summary},
            {QStringLiteral("source"), source},
            {QStringLiteral("sourceName"), source == QLatin1String("flathub")  ? QStringLiteral("Flathub")
                                           : source == QLatin1String("web")     ? QStringLiteral("Web app")
                                           : source == QLatin1String("android") ? QStringLiteral("Android app")
                                                                                : AppInstall::shelfName()},
            {QStringLiteral("package"), package},
            // Drawn by the program's app icon provider (src/desktop/AppIcons.h).
            {QStringLiteral("icon"), icons.isEmpty() ? QString()
                                                     : QStringLiteral("image://appicon/")
                                                           + QString::fromLatin1(QUrl::toPercentEncoding(icons.join(QLatin1Char('|'))))},
            {QStringLiteral("installed"), installed},
            {QStringLiteral("gone"), gone},
            {QStringLiteral("leftover"), !left.isEmpty()},
            {QStringLiteral("leftIcons"), std::max<qsizetype>(0, left.size() - 1)},
            {QStringLiteral("kb"), kb},
            {QStringLiteral("size"), kb < 0 ? QString() : kb < 1024 ? QStringLiteral("Under 1 MB") : Chore::size(kb)}};
}

AppInstall::AppInstall(QObject *parent)
    : Chore(parent)
    , m_searchScript(SearchScript)
    , m_flathubSearchScript(FlathubSearchScript)
    , m_flathubListScript(FlathubListScript)
    , m_flathubScript(FlathubScript)
    , m_openScript(OpenScript)
    , m_flathubRemoveScript(FlathubRemoveScript)
    , m_webRemoveScript(WebRemoveScript)
    , m_androidRemoveScript(AndroidRemoveScript)
    , m_ownerScript(OwnerScript)
    , m_makerScript(MakerScript)
    , m_yoursScript(YoursScript)
    , m_storeProbe([] { return core::AppStore::look().missing(); })
{
}

QString AppInstall::flathubInstallScript()
{
    return FlathubScript;
}

bool AppInstall::busy() const
{
    // Waiting for Flathub alone, other words can be asked for.
    return repairing() || (stage() == QLatin1String("searching") && !m_waiting) || stage() == QLatin1String("installing")
        || stage() == QLatin1String("removing") || stage() == QLatin1String("adding");
}

bool AppInstall::onlyLooking() const
{
    return stage() == QLatin1String("searching") && !repairing();
}

QVariantList AppInstall::resultList() const
{
    QVariantList list;
    for (const App &app : m_results)
        list.append(app.toMap());
    return list;
}

QList<AppInstall::App> AppInstall::readSearch(const QString &output, const QString &query)
{
    QString section;
    QStringList shelf;
    QStringList flathub;
    QStringList owned;
    QStringList local;
    QStringList menu;
    QStringList owners;
    QSet<QString> installed;
    for (const QString &line : output.split(QLatin1Char('\n'))) {
        if (line.startsWith(QLatin1String("@@ "))) {
            section = line.mid(3).trimmed();
            continue;
        }
        if (section == QLatin1String("shelf"))
            shelf.append(line);
        else if (section == QLatin1String("flathub"))
            flathub.append(line);
        else if (section == QLatin1String("installed") && !line.trimmed().isEmpty())
            installed.insert(line.trimmed());
        else if (section == QLatin1String("owned") && !line.trimmed().isEmpty())
            owned.append(line);
        else if (section == QLatin1String("local") && !line.trimmed().isEmpty())
            local.append(line);
        else if (section == QLatin1String("menu") && !line.trimmed().isEmpty())
            menu.append(line);
        else if (section == QLatin1String("owners") && !line.trimmed().isEmpty())
            owners.append(line);
    }
    const QHash<QString, Launcher> launchers = launchersByPackage(menu, owners);

    QList<App> apps;
    // appstreamcli's blocks: "Identifier: org.kde.okular [desktop-application]",
    // "Name:", "Summary:", "Package:", each ended by "---".
    App app;
    bool desktopApp = false;
    QString identifier;
    QString cachedIcon;
    const auto endBlock = [&] {
        if (desktopApp && !app.name.isEmpty() && packageName().match(app.package).hasMatch()) {
            app.source = QStringLiteral("shelf");
            app.key = QStringLiteral("shelf:") + app.package;
            app.installed = installed.contains(app.package);
            app.icons = iconNames({launchers.value(app.package).icon, cachedIcon, identifier, app.package});
            const auto same = std::find_if(apps.begin(), apps.end(), [&](const App &a) { return a.key == app.key; });
            if (same == apps.end()) {
                apps.append(app);
            } else {
                // One package, several apps (LibreOffice's Base, Impress,
                // Writer…): named by the words they share (0.2.test5 D4).
                const QStringList a = same->name.split(QLatin1Char(' '), Qt::SkipEmptyParts);
                const QStringList b = app.name.split(QLatin1Char(' '), Qt::SkipEmptyParts);
                QStringList shared;
                for (qsizetype i = 0; i < std::min(a.size(), b.size()) && a.at(i) == b.at(i); ++i)
                    shared << a.at(i);
                // A general first word alone ("Qt" for Qt Assistant and Qt
                // Designer) names nothing: the first app's name stays.
                if (!shared.isEmpty() && shared.size() < a.size() && shared.join(QString()).size() >= 4)
                    same->name = shared.join(QLatin1Char(' '));
            }
        }
        app = App();
        desktopApp = false;
        identifier.clear();
        cachedIcon.clear();
    };
    for (const QString &line : std::as_const(shelf)) {
        const QString trimmed = line.trimmed();
        if (trimmed == QLatin1String("---")) {
            endBlock();
            continue;
        }
        const qsizetype colon = trimmed.indexOf(QLatin1Char(':'));
        if (colon < 0)
            continue;
        const QString key = trimmed.left(colon);
        const QString value = trimmed.mid(colon + 1).trimmed();
        if (key == QLatin1String("Identifier")) {
            if (!app.name.isEmpty())
                endBlock();
            desktopApp = value.contains(QLatin1String("[desktop-application]")) || !value.contains(QLatin1Char('['));
            identifier = value.section(QLatin1Char(' '), 0, 0);
            if (identifier.endsWith(QLatin1String(".desktop")))
                identifier.chop(8);
        } else if (key == QLatin1String("Icon")) {
            cachedIcon = value;
        } else if (key == QLatin1String("Name")) {
            app.name = value;
        } else if (key == QLatin1String("Summary")) {
            app.summary = value;
        } else if (key == QLatin1String("Package")) {
            app.package = value;
        }
    }
    endBlock();

    // flatpak's columns, separated by tabs: id, name, description, remotes.
    for (const QString &line : std::as_const(flathub)) {
        const QStringList columns = line.split(QLatin1Char('\t'));
        if (columns.size() < 4)
            continue;
        App f;
        f.package = columns.at(0).trimmed();
        f.name = columns.at(1).trimmed();
        f.summary = columns.at(2).trimmed();
        f.remote = columns.at(3).split(QLatin1Char(',')).value(0).trimmed();
        static const QRegularExpression remote(QStringLiteral("^[A-Za-z0-9_-]+$"));
        if (!flatpakId().match(f.package).hasMatch() || !remote.match(f.remote).hasMatch() || f.name.isEmpty())
            continue;
        f.source = QStringLiteral("flathub");
        f.key = QStringLiteral("flathub:") + f.package;
        f.icons = {f.package};
        f.installed = installed.contains(f.package);
        // The shelf's copy is kept when both have it.
        if (std::any_of(apps.cbegin(), apps.cend(), [&f](const App &a) {
                return a.source == QLatin1String("shelf") && a.name.compare(f.name, Qt::CaseInsensitive) == 0;
            }))
            continue;
        if (std::none_of(apps.cbegin(), apps.cend(), [&f](const App &a) { return a.key == f.key; }))
            apps.append(f);
    }

    // What the person installed themselves, by its own name, where the words
    // asked for fit it: an app from outside the shelf, such as
    // main-keyboard-git, has no description to be found by.
    const QStringList words = withoutRemoveWords(query).toLower().split(QRegularExpression(QStringLiteral("\\W+")),
                                                                        Qt::SkipEmptyParts);
    const auto squeeze = [](const QString &text) {
        QString squeezed;
        for (const QChar c : text.toLower()) {
            if (c.isLetterOrNumber())
                squeezed += c;
        }
        return squeezed;
    };
    const QString asked = squeeze(words.join(QString()));
    const auto fits = [&](const QString &name) {
        if (asked.size() < 3)
            return false;
        const QString squeezed = squeeze(name);
        return squeezed.contains(asked)
            || std::all_of(words.cbegin(), words.cend(), [&](const QString &w) { return name.toLower().contains(w); });
    };
    for (const QString &line : std::as_const(owned)) {
        const QStringList columns = line.split(QLatin1Char('\t'));
        App o;
        o.installed = true;
        if (columns.size() >= 2) {
            o.package = columns.at(0).trimmed();
            o.name = columns.at(1).trimmed();
            o.source = QStringLiteral("flathub");
            if (!flatpakId().match(o.package).hasMatch() || !(fits(o.name) || fits(o.package)))
                continue;
            o.icons = {o.package};
        } else {
            // By its launcher's name and icon, where it has a launcher.
            o.package = line.trimmed();
            const Launcher launcher = launchers.value(o.package);
            o.name = launcher.name.isEmpty() ? o.package : launcher.name;
            o.source = QStringLiteral("shelf");
            if (!packageName().match(o.package).hasMatch() || !(fits(o.package) || fits(o.name)))
                continue;
            o.icons = iconNames({launcher.icon, launcher.file.chopped(qMin<qsizetype>(launcher.file.size(), 8)), o.package});
        }
        o.key = o.source + QLatin1Char(':') + o.package;
        o.summary = QStringLiteral("Installed on this computer");
        if (std::none_of(apps.cbegin(), apps.cend(), [&o](const App &a) { return a.key == o.key; }))
            apps.append(o);
    }
    // The person's web apps and Android apps, by the name the app menu shows.
    for (const QString &line : std::as_const(local)) {
        App o = localApp(line);
        if (o.key.isEmpty() || !fits(o.name))
            continue;
        o.summary = QStringLiteral("Installed on this computer");
        if (std::none_of(apps.cbegin(), apps.cend(), [&o](const App &a) { return a.key == o.key; }))
            apps.append(o);
    }

    // Best first: the words asked for in its name, then in its summary, then
    // the system's shelf ahead of Flathub.
    const auto score = [&words](const App &a) {
        int s = 0;
        for (const QString &w : words) {
            if (a.name.toLower().contains(w))
                s += 4;
            if (a.summary.toLower().contains(w))
                s += 2;
        }
        return s + (a.source == QLatin1String("shelf") ? 1 : 0);
    };
    // An app made for GNOME, such as a GNOME extension tool, goes after the
    // rest on this desktop, unless GNOME is what was asked for.
    const bool askedGnome = words.contains(QStringLiteral("gnome"));
    const auto gnome = [askedGnome](const App &a) { return !askedGnome && madeForGnome(a); };
    // What is here already goes after what could be installed, unless it was
    // asked for by its name.
    const auto here = [&words](const App &a) {
        return a.installed && std::none_of(words.cbegin(), words.cend(), [&a](const QString &w) { return a.name.toLower().contains(w); });
    };
    std::stable_sort(apps.begin(), apps.end(), [&score, &gnome, &here](const App &a, const App &b) {
        if (here(a) != here(b))
            return here(b);
        if (gnome(a) != gnome(b))
            return gnome(b);
        return score(a) > score(b);
    });
    if (apps.size() > 8)
        apps.resize(8);
    return apps;
}

QString AppInstall::yoursScript()
{
    return YoursScript;
}

qint64 AppInstall::totalKb(const QList<App> &apps)
{
    qint64 kb = 0;
    for (const App &app : apps)
        kb += std::max<qint64>(app.kb, 0);
    return kb;
}

QString AppInstall::yoursSize() const
{
    return size(totalKb(m_results));
}

QList<AppInstall::App> AppInstall::readYours(const QString &output)
{
    const QMap<QString, QStringList> found = sections(output);
    const auto kbOf = [](QString text) {
        text.replace(QChar(0xA0), QLatin1Char(' ')).replace(QLatin1String("kB"), QLatin1String("KB"));
        const qint64 kb = SpaceCleanup::readSize(text);
        return kb >= 0 ? kb : text.contains(QLatin1String("byte")) ? qint64(0) : qint64(-1);
    };

    QSet<QString> explicitly;
    for (const QString &line : found.value(QStringLiteral("explicit")))
        explicitly.insert(line);
    QHash<QString, QString> menuNames;
    QHash<QString, QString> menuIcons;
    for (const QString &line : found.value(QStringLiteral("menu"))) {
        const QStringList columns = line.split(QLatin1Char('\t'));
        if (columns.size() >= 2 && !columns.at(0).isEmpty()) {
            menuNames.insert(columns.at(0), columns.at(1).trimmed());
            menuIcons.insert(columns.at(0), columns.value(2).trimmed());
        }
    }
    QHash<QString, qint64> sizes;
    QString named;
    for (const QString &line : found.value(QStringLiteral("sizes"))) {
        const QString value = line.section(QLatin1Char(':'), 1).trimmed();
        if (line.startsWith(QLatin1String("Name ")))
            named = value;
        else if (line.startsWith(QLatin1String("Installed Size ")) && !named.isEmpty())
            sizes.insert(named, kbOf(value));
    }

    QList<App> apps;
    // "/usr/share/applications/org.kde.okular.desktop is owned by okular 25.08.1-1"
    static const QRegularExpression owner(QStringLiteral(R"(^/usr/share/applications/(\S+\.desktop) is owned by (\S+) )"));
    for (const QString &line : found.value(QStringLiteral("owners"))) {
        const QRegularExpressionMatch m = owner.match(line);
        if (!m.hasMatch())
            continue;
        const QString file = m.captured(1);
        App app;
        app.package = entryPackage(file, m.captured(2));
        app.name = menuNames.value(file);
        // An entry the menu hides, or a package that came with another
        // rather than on purpose, isn't one the person added.
        if (app.name.isEmpty() || !explicitly.contains(app.package) || !packageName().match(app.package).hasMatch()
            || keptBySystem(app.package))
            continue;
        app.source = QStringLiteral("shelf");
        app.key = QStringLiteral("shelf:") + app.package;
        if (std::any_of(apps.cbegin(), apps.cend(), [&app](const App &a) { return a.key == app.key; }))
            continue;
        app.installed = true;
        app.kb = sizes.value(app.package, -1);
        app.icons = iconNames({menuIcons.value(file), file.chopped(8), app.package});
        apps.append(app);
    }
    for (const QString &line : found.value(QStringLiteral("flathub"))) {
        const QStringList columns = line.split(QLatin1Char('\t'));
        if (columns.size() < 2 || !flatpakId().match(columns.at(0).trimmed()).hasMatch())
            continue;
        App app;
        app.package = columns.at(0).trimmed();
        app.name = columns.at(1).trimmed();
        if (app.name.isEmpty())
            app.name = app.package;
        app.source = QStringLiteral("flathub");
        app.key = QStringLiteral("flathub:") + app.package;
        app.icons = {app.package};
        app.installed = true;
        app.kb = kbOf(columns.value(2));
        if (std::none_of(apps.cbegin(), apps.cend(), [&app](const App &a) { return a.key == app.key; }))
            apps.append(app);
    }
    // Web apps and Android apps take room the list doesn't know; they sort
    // with the other unknown sizes, by name.
    for (const QString &line : found.value(QStringLiteral("local"))) {
        const App app = localApp(line);
        if (app.key.isEmpty() || (app.source == QLatin1String("android") && keptByAndroid(app.package)))
            continue;
        if (std::none_of(apps.cbegin(), apps.cend(), [&app](const App &a) { return a.key == app.key; }))
            apps.append(app);
    }
    // Biggest first; an unknown size last, then by name.
    std::stable_sort(apps.begin(), apps.end(), [](const App &a, const App &b) {
        if (a.kb != b.kb)
            return a.kb > b.kb;
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return apps;
}

void AppInstall::listYours()
{
    if (busy())
        return;
    leaveStore();
    m_removing = true;
    m_yours = true;
    m_query.clear();
    m_results.clear();
    m_picked = App();
    m_why.clear();
    clearProgress();
    setStage(QStringLiteral("searching"));
    Q_EMIT changed();
    run(asPerson(m_yoursScript), 120000, [this](int, const QString &output) {
        m_results = readYours(output);
        qInfo().noquote() << QStringLiteral("%1: %2 apps added, %3").arg(productName()).arg(m_results.size()).arg(yoursSize());
        setStage(QStringLiteral("results"));
        Q_EMIT changed();
    });
}

bool AppInstall::asksToRemove(const QString &words)
{
    static const QRegularExpression remove(QStringLiteral(
        "\\b(uninstall|remove|delete|get rid of|take off|deinstall)\\b"), QRegularExpression::CaseInsensitiveOption);
    return remove.match(words).hasMatch();
}

QString AppInstall::withoutRemoveWords(const QString &words)
{
    static const QRegularExpression filler(QStringLiteral(
        "\\b((from|on|off) (this|my|the) (computer|laptop|tablet|device|pc|system|machine)|"
        "please|pls|kindly|can you|could you|would you|will you|go ahead and|i want to|i'd like to|i need to|help me|"
        "uninstall|remove|delete|get rid of|take off|deinstall|completely|entirely|for me|for us|for good|now|just|"
        "thanks|thank you|the|an|a|my|this|that|it|app|apps|program|programs|application)\\b"),
        QRegularExpression::CaseInsensitiveOption);
    QString left = words;
    left.replace(filler, QStringLiteral(" "));
    left.remove(QRegularExpression(QStringLiteral("[?!.,]")));
    return left.simplified();
}

QString AppInstall::withoutInstallWords(const QString &words)
{
    // The Helper's own name, or a way of saying it, at the start: "install an
    // app", "install a new app", "add an app"; what follows is the search.
    static const QRegularExpression name(QStringLiteral(
        "^\\s*(?:please\\s+)?(?:install|add|get|download|find)\\b"
        "(?:\\s+(?:a|an|some)\\b)?(?:\\s+new\\b)?(?:\\s+(?:app|apps|application|applications|program|programs)\\b)?"
        "[\\s:,.-]*"),
        QRegularExpression::CaseInsensitiveOption);
    QString left = words.simplified();
    const QRegularExpressionMatch m = name.match(left);
    if (m.hasMatch())
        left = left.mid(m.capturedLength());
    return left.simplified();
}

QString AppInstall::entryPackage(const QString &file, const QString &owner)
{
    // inputOS's own entry for Ghostty, in inputos-defaults, which holds the
    // computer's starting settings: the app is Ghostty's package.
    if (file == QLatin1String("co.goodinput.inputos.terminal.desktop"))
        return QStringLiteral("ghostty");
    return owner;
}

bool AppInstall::keptBySystem(const QString &package)
{
    static const QSet<QString> kept{
        QStringLiteral("base"), QStringLiteral("filesystem"), QStringLiteral("glibc"), QStringLiteral("bash"),
        QStringLiteral("coreutils"), QStringLiteral("pacman"), QStringLiteral("sudo"), QStringLiteral("dbus"),
        QStringLiteral("polkit"), QStringLiteral("mesa"), QStringLiteral("snapper"), QStringLiteral("btrfs-progs"),
        QStringLiteral("networkmanager"), QStringLiteral("grub"), QStringLiteral("plasma-desktop"),
        QStringLiteral("plasma-workspace"), QStringLiteral("plasma-meta"), QStringLiteral("plasma"),
        QStringLiteral("kwin"), QStringLiteral("sddm"), QStringLiteral("plasma-login-manager"), QStringLiteral("pipewire"),
        QStringLiteral("wireplumber"), QStringLiteral("flatpak"), QStringLiteral("kadunce"), QStringLiteral("tettegouche"),
        QStringLiteral("temperance"), QStringLiteral("gooseberry"), QStringLiteral("konsole"), QStringLiteral("dolphin"),
        QStringLiteral("systemsettings"), QStringLiteral("kinfocenter"), QStringLiteral("plasma-systemmonitor")};
    static const QRegularExpression family(QStringLiteral(
        "^(linux|linux-.*|systemd.*|limine.*|cachyos-.*|split-rock.*|shuffle.*|pipewire-.*|xorg-server.*|"
        "xdg-desktop-portal.*|qt6-.*|kf6.*|nvidia.*|.*-firmware|base-.*|plasma.*|kwin.*|breeze.*|kde-.*|kscreen.*|"
        "libplasma.*|polkit-.*|sddm-.*|inputos.*)$"));
    return kept.contains(package) || family.match(package).hasMatch();
}

QStringList AppInstall::execWords(const QString &exec)
{
    // The value's own escapes first (\s, \n, \t, \r, \\), then the
    // command's: words split at spaces outside double quotes; inside them a
    // backslash keeps the next character as it is.
    QString value;
    for (qsizetype i = 0; i < exec.size(); ++i) {
        const QChar c = exec.at(i);
        if (c != QLatin1Char('\\') || i + 1 >= exec.size()) {
            value += c;
            continue;
        }
        const QChar next = exec.at(++i);
        if (next == QLatin1Char('s'))
            value += QLatin1Char(' ');
        else if (next == QLatin1Char('n'))
            value += QLatin1Char('\n');
        else if (next == QLatin1Char('t'))
            value += QLatin1Char('\t');
        else if (next == QLatin1Char('r'))
            value += QLatin1Char('\r');
        else if (next == QLatin1Char('\\'))
            value += QLatin1Char('\\');
        else
            value += QString(QLatin1Char('\\')) + next;
    }
    QStringList words;
    QString word;
    bool inWord = false;
    bool quoted = false;
    for (qsizetype i = 0; i < value.size(); ++i) {
        const QChar c = value.at(i);
        if (quoted) {
            if (c == QLatin1Char('"'))
                quoted = false;
            else if (c == QLatin1Char('\\') && i + 1 < value.size())
                word += value.at(++i);
            else
                word += c;
        } else if (c == QLatin1Char('"')) {
            quoted = true;
            inWord = true;
        } else if (c == QLatin1Char(' ') || c == QLatin1Char('\t')) {
            if (inWord)
                words.append(word);
            word.clear();
            inWord = false;
        } else if (c == QLatin1Char('\\') && i + 1 < value.size()) {
            word += value.at(++i);
            inWord = true;
        } else {
            word += c;
            inWord = true;
        }
    }
    if (quoted)
        return {};
    if (inWord)
        words.append(word);
    // Field codes such as %U stand for what the app is opened with; %% is a
    // percent sign.
    static const QRegularExpression fieldCode(QStringLiteral("^%[A-Za-z]$"));
    words.removeIf([](const QString &w) { return fieldCode.match(w).hasMatch(); });
    for (QString &w : words)
        w.replace(QStringLiteral("%%"), QStringLiteral("%"));
    return words;
}

QStringList AppInstall::webUninstall(const QString &exec)
{
    static const QRegularExpression appId(QStringLiteral("^--app-id=([a-p]{32})$"));
    static const QRegularExpression profile(QStringLiteral("^--profile-directory=([^/]+)$"));
    const QStringList words = execWords(exec);
    QStringList browser;
    QString app;
    QString inProfile;
    bool flags = false;
    for (const QString &w : words) {
        const QRegularExpressionMatch a = appId.match(w);
        const QRegularExpressionMatch p = profile.match(w);
        if (a.hasMatch()) {
            app = a.captured(1);
            flags = true;
        } else if (p.hasMatch()) {
            inProfile = p.captured(1);
            flags = true;
        } else if (!flags && w != QLatin1String("@@u") && w != QLatin1String("@@")) {
            // Flatpak's file forwarding marks carry no file here.
            browser.append(w);
        }
    }
    if (app.isEmpty() || browser.isEmpty())
        return {};
    QStringList command = browser;
    if (!inProfile.isEmpty())
        command.append(QStringLiteral("--profile-directory=") + inProfile);
    command.append(QStringLiteral("--app-id=") + app);
    return command;
}

bool AppInstall::keptByAndroid(const QString &package)
{
    static const QRegularExpression own(QStringLiteral(
        "^(android|com\\.android\\..*|org\\.lineageos\\..*|com\\.lineageos\\..*|lineageos\\..*|id\\.waydro\\..*)$"));
    return own.match(package).hasMatch();
}

void AppInstall::askRemove()
{
    if (busy())
        return;
    ask();
    m_removing = true;
    Q_EMIT changed();
}

void AppInstall::removeApp(const QString &desktopId)
{
    if (busy())
        return;
    leaveStore();
    static const QRegularExpression shape(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9._+-]{0,200}\\.desktop$"));
    if (!shape.match(desktopId).hasMatch()) {
        askRemove();
        return;
    }
    m_removing = true;
    m_yours = false;
    m_query = desktopId.chopped(8);
    m_results.clear();
    m_picked = App();
    m_why.clear();
    clearProgress();
    setStage(QStringLiteral("searching"));
    Q_EMIT changed();
    run(asPerson(m_ownerScript, {desktopId}), 60000, [this, desktopId](int, const QString &output) {
        const QStringList columns = output.trimmed().split(QLatin1Char('\n')).value(0).split(QLatin1Char('\t'));
        App app;
        if (columns.size() >= 2) {
            app.source = columns.at(0);
            app.package = columns.at(1).trimmed();
            app.name = columns.value(2).trimmed();
            app.icons = iconNames({columns.value(3), desktopId.chopped(8), app.package});
        }
        const bool shelf = app.source == QLatin1String("shelf") && packageName().match(app.package).hasMatch();
        const bool flathub = app.source == QLatin1String("flathub") && flatpakId().match(app.package).hasMatch();
        const bool web = app.source == QLatin1String("web") && app.package == desktopId;
        const bool android = app.source == QLatin1String("android") && flatpakId().match(app.package).hasMatch();
        if (app.name.isEmpty())
            app.name = shelf || flathub || android ? app.package : m_query;
        if (android && keptByAndroid(app.package)) {
            m_picked.name = app.name;
            m_why = QStringLiteral("%1 is part of Android, so it stays.").arg(app.name);
            setStage(QStringLiteral("failed"));
        } else if (!shelf && !flathub && !web && !android) {
            m_picked.name = app.name;
            m_why = QStringLiteral("No package on this computer owns %1, so nothing was removed.").arg(app.name);
            setStage(QStringLiteral("failed"));
        } else if (shelf && keptBySystem(app.package)) {
            m_picked.name = app.name;
            m_why = QStringLiteral("%1 is part of what the system runs on, so it stays.").arg(app.name);
            setStage(QStringLiteral("failed"));
        } else {
            app.key = app.source + QLatin1Char(':') + app.package;
            app.installed = true;
            app.summary = QStringLiteral("Installed on this computer");
            m_query = app.name;
            m_results = {app};
            qInfo().noquote() << QStringLiteral("%1: removing %2 asks for %3").arg(productName(), m_query, app.key);
            askToRemove(app);
            return;
        }
        Q_EMIT changed();
    });
}

void AppInstall::askToRemove(const App &app)
{
    m_picked = app;
    m_picked.left.clear();
    if (app.source == QLatin1String("web") || app.source == QLatin1String("android")) {
        askMaker();
        return;
    }
    if (app.source != QLatin1String("shelf")) {
        setStage(QStringLiteral("confirm"));
        Q_EMIT changed();
        return;
    }
    setStage(QStringLiteral("searching"));
    Q_EMIT changed();
    run(asPersonJob(QStringLiteral("kept"), {app.package}), 30000, [this](int exitCode, const QString &output) {
        if (exitCode != 0) {
            m_why = QStringLiteral("Nothing was removed: it couldn't be checked whether the system runs on %1.").arg(m_picked.name);
            setStage(QStringLiteral("failed"));
        } else if (output.contains(QLatin1String("@@ kept ")) || keptBySystem(m_picked.package)) {
            m_why = QStringLiteral("%1 is part of what the system runs on, so it stays.").arg(m_picked.name);
            m_results.removeIf([this](const App &a) { return a.key == m_picked.key; });
            setStage(QStringLiteral("failed"));
        } else {
            setStage(QStringLiteral("confirm"));
        }
        Q_EMIT changed();
    });
}

void AppInstall::askMaker()
{
    const bool web = m_picked.source == QLatin1String("web");
    const QString entry = entryPath(m_picked);
    const QStringList command = web ? webUninstall(entryExec(entry)) : QStringList();
    const auto stays = [this](const QString &why, bool listed) {
        m_why = why;
        if (!listed)
            m_results.removeIf([this](const App &a) { return a.key == m_picked.key; });
        setStage(QStringLiteral("failed"));
        Q_EMIT changed();
    };
    if (web && !QFileInfo::exists(entry) && !QFileInfo(entry).isSymLink()) {
        m_picked.gone = true;
        stays(QStringLiteral("Its shortcut isn't in your apps any more, so there was nothing to remove."), false);
        return;
    }
    if (web && command.isEmpty()) {
        stays(QStringLiteral("The browser that made %1 couldn't be told from its shortcut, so nothing was removed. To remove it, "
                             "open that browser and uninstall it there.").arg(m_picked.name), true);
        return;
    }
    setStage(QStringLiteral("searching"));
    Q_EMIT changed();
    run(asPerson(m_makerScript, QStringList{m_picked.source} + command), 30000, [this, stays](int, const QString &output) {
        if (output.trimmed() == QLatin1String("gone")) {
            m_picked.left = leftovers(m_picked);
            if (m_picked.left.isEmpty()) {
                stays(goneWords() + QStringLiteral(" Its shortcut isn't an ordinary file of its own, so it was left as it is."), true);
                return;
            }
            qInfo().noquote() << QStringLiteral("%1: what made %2 is gone, %3 files are left").arg(productName(), m_picked.key).arg(m_picked.left.size());
        }
        setStage(QStringLiteral("confirm"));
        Q_EMIT changed();
    });
}

QString AppInstall::entryPath(const App &app)
{
    const QString name = app.source == QLatin1String("android") ? QStringLiteral("waydroid.%1.desktop").arg(app.package) : app.package;
    return dataHome() + QStringLiteral("/applications/") + name;
}

QStringList AppInstall::leftovers(const App &app)
{
    // Only an ordinary file: a link's own file is somebody else's to keep.
    const auto plain = [](const QString &path) {
        const QFileInfo info(path);
        return !info.isSymLink() && info.isFile();
    };
    const bool web = app.source == QLatin1String("web");
    const QString entry = entryPath(app);
    if ((!web && app.source != QLatin1String("android")) || !desktopFileId().match(QFileInfo(entry).fileName()).hasMatch() || !plain(entry))
        return {};
    const QString exec = entryExec(entry);
    if (!web)
        return execWords(exec).endsWith(app.package) && exec.contains(QLatin1String("waydroid app launch ")) ? QStringList{entry} : QStringList();
    const QStringList command = webUninstall(exec);
    if (command.isEmpty())
        return {};
    QStringList files{entry};
    // Its browser names the entry and its icons alike, by the web app's own
    // 32 letters and the browser's profile. An entry named otherwise goes
    // alone: icons of that name may be another app's.
    const QString stem = QFileInfo(entry).fileName().chopped(8);
    const QString id = command.last().section(QLatin1Char('='), 1);
    if (!stem.contains(id))
        return files;
    static const QRegularExpression size(QStringLiteral("^([0-9]+x[0-9]+(@[0-9]+x?)?|scalable)$"));
    const QDir theme(dataHome() + QStringLiteral("/icons/hicolor"));
    for (const QString &folder : theme.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name)) {
        if (!size.match(folder).hasMatch() || QFileInfo(theme.filePath(folder + QStringLiteral("/apps"))).isSymLink())
            continue;
        for (const char *kind : {".png", ".svg"}) {
            const QString icon = theme.filePath(folder + QStringLiteral("/apps/") + stem + QLatin1String(kind));
            if (plain(icon))
                files.append(icon);
        }
    }
    // The same shortcut on the desktop, or opening it at sign-in, where the
    // person asked the browser for one: only where it opens the same app.
    const QString config = qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + QStringLiteral("/.config"));
    for (const QString &folder : {QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), config + QStringLiteral("/autostart")}) {
        const QString copy = folder + QLatin1Char('/') + stem + QStringLiteral(".desktop");
        if (plain(copy) && webUninstall(entryExec(copy)) == command)
            files.append(copy);
    }
    return files;
}

QString AppInstall::goneWords() const
{
    return m_picked.source == QLatin1String("web")
        ? QStringLiteral("The browser that made %1 isn't on this computer any more.").arg(m_picked.name)
        : QStringLiteral("Waydroid, which runs Android apps, isn't on this computer any more.");
}

void AppInstall::clearLeftovers()
{
    // Looked at again: only what is still there, and still its own, goes.
    m_picked.left = leftovers(m_picked);
    ChangeProposal change;
    change.title = QStringLiteral("Cleared what was left of %1").arg(m_picked.name);
    change.what = QStringLiteral("Its shortcut and icons");
    change.why = goneWords();
    change.files = m_picked.left;
    change.command = QStringLiteral("rm -f --");
    for (QString file : std::as_const(m_picked.left))
        change.command += QStringLiteral(" '") + file.replace(QLatin1Char('\''), QStringLiteral("'\\''")) + QLatin1Char('\'');
    clearProgress();
    setNow(QStringLiteral("Clearing its shortcut"));
    setStage(QStringLiteral("removing"));
    Q_EMIT changed();
    m_clearing = m_picked.left.isEmpty() || !m_makeChange ? QString() : m_makeChange(change);
    if (!m_clearing.isEmpty())
        return;
    m_why = m_picked.left.isEmpty()
        ? QStringLiteral("Nothing was cleared: its shortcut has changed since you were asked.")
        : QStringLiteral("Nothing was cleared: it couldn't be started with a way back. If another change is being made, try again when it has finished.");
    setNow(QString());
    setStage(QStringLiteral("failed"));
    Q_EMIT changed();
}

void AppInstall::changeMade(const QString &id, const QString &output)
{
    if (m_clearing.isEmpty() || id != m_clearing)
        return;
    m_clearing.clear();
    if (!output.isEmpty())
        appendLog(output);
    // The shortcut itself is what kept it in the list.
    const bool gone = !QFileInfo::exists(entryPath(m_picked));
    if (!gone)
        m_why = QStringLiteral("The shortcut of %1 couldn't be cleared, so it stays in your apps.").arg(m_picked.name);
    finishRemoving(gone, output);
}

QString AppInstall::whyStays(const QString &output, int exitCode) const
{
    const QString name = m_picked.name;
    const auto says = [&output](const char *words) { return output.contains(QLatin1String(words)); };
    if (says("refused: the browser is gone") || says("refused: Waydroid is gone"))
        return goneWords() + QStringLiteral(" Pick %1 again to clear the shortcut it left.").arg(name);
    if (says("refused: closed without Uninstall"))
        return QStringLiteral("%1 stays: it was closed before Uninstall was picked from its menu.").arg(name);
    if (says("refused: Uninstall wasn't picked in time"))
        return QStringLiteral("%1 stays: Uninstall wasn't picked from its menu in time. Try again when you're ready.").arg(name);
    if (says("refused: Android didn't start"))
        return QStringLiteral("%1 stays: Android has to run to remove it, and it didn't start. Open any Android app, then try again.").arg(name);
    if (says("refused: Android kept it"))
        return QStringLiteral("%1 stays: Android was asked to remove it and didn't. Try uninstalling it inside Android.").arg(name);
    if (says("refused: Flatpak is gone"))
        return QStringLiteral("Flatpak, which keeps Flathub's apps, isn't on this computer any more, so %1 couldn't be removed.").arg(name);
    if (m_picked.source == QLatin1String("shelf")) {
        if (says("is part of what the system runs on"))
            return QStringLiteral("%1 is part of what the system runs on, so it stays.").arg(name);
        if (says("error: target not found:"))
            return QStringLiteral("%1 is already gone from this computer, so there was nothing to remove.").arg(name);
        return whyFailed(output, exitCode, QStringLiteral("Removing %1").arg(name));
    }
    // The system's own Flatpak apps ask for the password themselves, and a
    // prompt that was closed ends in these words.
    if (says("refused: only the person's copy went"))
        return QStringLiteral("Your own copy of %1 is removed. The one for everyone on this computer stays: the password prompt was closed, or Flatpak kept it.").arg(name);
    if (says("not allowed for user"))
        return QStringLiteral("The password prompt was closed, so nothing was removed.");
    if (exitCode == -2)
        return QStringLiteral("Removing %1 couldn't start, so nothing was changed.").arg(name);
    if (says("Stopped: it was still running"))
        return QStringLiteral("Removing %1 took too long, so it was stopped.").arg(name);
    // No system log holds what ran as the person: the card does.
    return m_picked.source == QLatin1String("flathub") && !output.isEmpty()
        ? QStringLiteral("Flathub's own tool couldn't remove %1. What it said is under Show what it did.").arg(name)
        : QStringLiteral("Removing %1 didn't finish, so it may still be in your apps.").arg(name);
}

void AppInstall::ask()
{
    if (busy())
        return;
    leaveStore();
    m_removing = false;
    m_yours = false;
    m_query.clear();
    m_results.clear();
    m_picked = App();
    m_why.clear();
    clearProgress();
    setStage(QStringLiteral("asking"));
    Q_EMIT changed();
    if (m_loadsAhead)
        lookInFlathub(QString());
}

void AppInstall::search(const QString &query)
{
    if (busy())
        return;
    const bool removing = m_removing || asksToRemove(query);
    const QString words = (removing ? withoutRemoveWords(query) : withoutInstallWords(query)).left(80);
    if (words.isEmpty()) {
        removing ? askRemove() : ask();
        return;
    }
    leaveStore();
    // Without the app store, only the system's own shelf is searched; the
    // results say so, and offer it.
    m_storeMissing = m_storeProbe && m_storeProbe();
    m_removing = removing;
    m_yours = false;
    m_query = words;
    m_results.clear();
    m_picked = App();
    m_why.clear();
    clearProgress();
    setStage(QStringLiteral("searching"));
    run(asPerson(m_searchScript, {words}), 60000, [this](int, const QString &output) {
        m_found = output;
        m_results = searched(output);
        qInfo().noquote() << QStringLiteral("%1: %2 apps found").arg(productName()).arg(m_results.size());
        if (sections(output).contains(QStringLiteral("more"))) {
            // These show now; Flathub's go under them once it answers. With
            // none of these, the card keeps looking.
            m_flathub = QStringLiteral("looking");
            m_first = m_results.size();
            m_waiting = m_results.isEmpty();
            lookInFlathub(m_query);
        }
        if (!m_waiting)
            setStage(QStringLiteral("results"));
        Q_EMIT changed();
    });
}

QList<AppInstall::App> AppInstall::searched(const QString &output) const
{
    QList<App> apps = readSearch(output, m_query);
    // Only what is installed can be removed, and never what the system runs on.
    if (m_removing)
        apps.removeIf([](const App &a) {
            return !a.installed || (a.source == QLatin1String("android") ? keptByAndroid(a.package) : keptBySystem(a.package));
        });
    return apps;
}

void AppInstall::lookInFlathub(const QString &words)
{
    // One at a time: a second would load the same list beside the first. What
    // is asked for meanwhile is looked for next, and only the newest.
    if (m_flathubLook) {
        if (!words.isEmpty())
            m_flathubNext = words;
        return;
    }
    QStringList program = words.isEmpty() ? asPerson(m_flathubListScript) : asPerson(m_flathubSearchScript, {words});
    auto *look = new QProcess(this);
    m_flathubLook = look;
    look->setProgram(program.takeFirst());
    look->setArguments(program);
    look->setStandardErrorFile(QProcess::nullDevice());
    look->setChildProcessModifier([] { ::setpgid(0, 0); });
    const auto ended = [this, look, words](bool ok) {
        const QString output = QString::fromUtf8(look->readAllStandardOutput());
        look->disconnect(this);
        look->deleteLater();
        m_flathubLook = nullptr;
        if (!m_flathubNext.isEmpty())
            lookInFlathub(std::exchange(m_flathubNext, QString()));
        else if (!words.isEmpty() && words == m_query && m_flathub == QLatin1String("looking"))
            flathubAnswered(ok, output);
    };
    connect(look, &QProcess::finished, this, [ended](int exitCode, QProcess::ExitStatus status) {
        ended(status == QProcess::NormalExit && exitCode == 0);
    });
    connect(look, &QProcess::errorOccurred, this, [ended](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            ended(false);
    });
    auto *limit = new QTimer(look);
    limit->setSingleShot(true);
    connect(limit, &QTimer::timeout, look, [look] {
        // One that has ended has no id, and 0 would be Split Rock's own group.
        if (look->processId() > 0)
            ::kill(-pid_t(look->processId()), SIGKILL);
    });
    limit->start(m_flathubLimit);
    look->start(QIODevice::ReadOnly);
}

void AppInstall::flathubAnswered(bool ok, const QString &output)
{
    m_flathub = ok ? QStringLiteral("done") : QStringLiteral("failed");
    // The rows already shown stay where they are, whatever fits better:
    // someone may be pressing one.
    // A line of Flathub's own that looks like a section's start isn't one.
    QStringList lines = output.split(QLatin1Char('\n'));
    lines.removeIf([](const QString &line) { return line.startsWith(QLatin1String("@@")); });
    const QList<App> all = ok ? searched(m_found + QStringLiteral("\n@@ flathub\n") + lines.join(QLatin1Char('\n'))) : QList<App>();
    for (const App &app : all) {
        if (app.source == QLatin1String("flathub")
            && std::none_of(m_results.cbegin(), m_results.cend(), [&app](const App &a) { return a.key == app.key; }))
            m_results.append(app);
    }
    qInfo().noquote() << QStringLiteral("%1: Flathub %2, %3 apps in all").arg(productName(), m_flathub).arg(m_results.size());
    if (std::exchange(m_waiting, false))
        setStage(QStringLiteral("results"));
    Q_EMIT changed();
}

void AppInstall::stopFlathub()
{
    m_flathubNext.clear();
    if (!m_flathubLook)
        return;
    QProcess *look = std::exchange(m_flathubLook, nullptr);
    look->disconnect(this);
    if (look->processId() > 0)
        ::kill(-pid_t(look->processId()), SIGTERM);
    look->kill();
    look->waitForFinished(1000);
    look->deleteLater();
}

void AppInstall::forgetFlathub()
{
    m_flathub.clear();
    m_found.clear();
    m_first = -1;
    m_waiting = false;
}

void AppInstall::close()
{
    if (!canClose())
        return;
    stopFlathub();
    forgetFlathub();
    Chore::close();
}

QString AppInstall::flathubScript()
{
    return FlathubScript;
}

void AppInstall::install(const QString &key)
{
    if (stage() != QLatin1String("results"))
        return;
    const auto found = std::find_if(m_results.cbegin(), m_results.cend(), [&key](const App &a) { return a.key == key; });
    if (found == m_results.cend() || found->installed)
        return;
    m_picked = *found;
    installPicked();
}

void AppInstall::again()
{
    if (stage() != QLatin1String("failed"))
        return;
    if (m_store)
        addMissingStore();
    else if (m_removing)
        removePicked();
    else
        installPicked();
}

void AppInstall::installPicked()
{
    const bool shelf = m_picked.source == QLatin1String("shelf");
    m_id = QStringLiteral("install-%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    QString unrecorded;
    const QString undo = shelf ? QStringLiteral("Remove the package %1, from Discover or with Remove an app").arg(m_picked.package)
                               : QStringLiteral("Remove %1 from Discover's Installed page").arg(m_picked.name);
    if (!writeDown(m_id, QStringLiteral("Installed %1").arg(m_picked.name), undo, &unrecorded)) {
        m_why = QStringLiteral("Nothing was changed: it couldn't be written in the notebook first. %1").arg(unrecorded);
        m_id.clear();
        setStage(QStringLiteral("failed"));
        Q_EMIT changed();
        return;
    }
    clearProgress();
    setNow(shelf ? QStringLiteral("Waiting for your password") : QStringLiteral("Getting it from Flathub"));
    setStage(QStringLiteral("installing"));
    Q_EMIT changed();

    const auto eachLine = [this](const QString &line) {
        appendLog(line);
        const Step step = pacmanStep(line, done(), total());
        setProgress(done() + (step.counts ? 1 : 0), step.total > 0 ? step.total : total());
        if (!step.now.isEmpty())
            setNow(step.now);
        else if (line.contains(QLatin1String("Installing")) || line.contains(QLatin1String("Downloading")))
            setNow(line.trimmed().left(80));
    };
    const auto finished = [this](int exitCode, const QString &output) {
        if (exitCode != 0)
            m_why = whyFailed(output, exitCode, QStringLiteral("Installing %1").arg(m_picked.name));
        finish(exitCode == 0, output);
    };
    if (shelf) {
        run(asAdmin(QStringLiteral("install"), {productName(), snap(), m_picked.package}), -1, finished,
            eachLine);
    } else {
        run(asPerson(m_flathubScript, {m_picked.remote, m_picked.package}), 60 * 60000, finished, eachLine);
    }
}

void AppInstall::finish(bool ok, const QString &output)
{
    if (ok) {
        m_picked.installed = true;
        for (App &app : m_results) {
            if (app.key == m_picked.key)
                app.installed = true;
        }
    }
    setNow(QString());
    setStage(ok ? QStringLiteral("done") : QStringLiteral("failed"));
    Q_EMIT changed();
    QString tail = output;
    if (tail.size() > 2000)
        tail = QStringLiteral("...") + tail.right(2000);
    report(std::exchange(m_id, QString()), ok,
           ok ? QStringLiteral("Installed %1").arg(m_picked.name) : QStringLiteral("Installing %1 didn't finish").arg(m_picked.name),
           QStringLiteral("%1 ran its own Install an app card: the person asked for \"%2\" and picked %3 from %4 (%5). %6\n"
                          "The end of the output:\n%7\n\nTell the person in a sentence how it went.")
               .arg(productName(), m_query, m_picked.name, m_picked.toMap().value(QStringLiteral("sourceName")).toString(),
                    m_picked.package, ok ? QStringLiteral("It installed.") : QStringLiteral("It failed: %1").arg(m_why),
                    tail.isEmpty() ? QStringLiteral("(none)") : tail));
}

void AppInstall::remove(const QString &key)
{
    if (stage() != QLatin1String("results"))
        return;
    const auto found = std::find_if(m_results.cbegin(), m_results.cend(), [&key](const App &a) { return a.key == key; });
    if (found == m_results.cend() || !found->installed || keptBySystem(found->package))
        return;
    askToRemove(*found);
}

void AppInstall::back()
{
    if (stage() != QLatin1String("confirm"))
        return;
    m_picked = App();
    setStage(QStringLiteral("results"));
    Q_EMIT changed();
}

void AppInstall::confirmRemove()
{
    if (stage() == QLatin1String("confirm"))
        removePicked();
}

void AppInstall::removePicked()
{
    if (!m_picked.left.isEmpty()) {
        clearLeftovers();
        return;
    }
    const bool shelf = m_picked.source == QLatin1String("shelf");
    const bool web = m_picked.source == QLatin1String("web");
    const bool android = m_picked.source == QLatin1String("android");
    // A web app's browser, read from its entry before anything is written
    // down, so one that can't be told changes nothing.
    QStringList uninstall;
    if (web) {
        uninstall = webUninstall(entryExec(entryPath(m_picked)));
        if (uninstall.isEmpty()) {
            m_why = QStringLiteral("The browser that installed %1 couldn't be told from its entry, so nothing was removed.")
                        .arg(m_picked.name);
            setStage(QStringLiteral("failed"));
            Q_EMIT changed();
            return;
        }
    }
    m_id = QStringLiteral("remove-%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    QString unrecorded;
    const QString undo = shelf     ? (pointed() ? QStringLiteral("Install %1 again, or go back to the restore point taken before")
                                                 : QStringLiteral("Install %1 again")).arg(m_picked.package)
                         : web     ? QStringLiteral("Install %1 again from its website, in the browser's menu").arg(m_picked.name)
                         : android ? QStringLiteral("Install %1 again from Android's app store").arg(m_picked.name)
                                   : QStringLiteral("Install %1 again from Flathub").arg(m_picked.name);
    if (!writeDown(m_id, QStringLiteral("Removed %1").arg(m_picked.name), undo, &unrecorded)) {
        m_why = QStringLiteral("Nothing was changed: it couldn't be written in the notebook first. %1").arg(unrecorded);
        m_id.clear();
        setStage(QStringLiteral("failed"));
        Q_EMIT changed();
        return;
    }
    clearProgress();
    setNow(shelf ? QStringLiteral("Waiting for your password")
           : web ? QStringLiteral("%1 opened: tap ⋮ at its top right, then Uninstall %1").arg(m_picked.name)
                 : QStringLiteral("Removing it"));
    setStage(QStringLiteral("removing"));
    Q_EMIT changed();

    const auto eachLine = [this](const QString &line) {
        appendLog(line);
        const Step step = pacmanStep(line, done(), total());
        setProgress(done() + (step.counts ? 1 : 0), step.total > 0 ? step.total : total());
        if (!step.now.isEmpty())
            setNow(step.now);
    };
    const auto finished = [this](int exitCode, const QString &output) {
        if (exitCode != 0)
            m_why = whyStays(output, exitCode);
        finishRemoving(exitCode == 0, output);
    };
    if (shelf) {
        // Only the app and its settings files under /etc; what came with it
        // stays, for Free up space to list. Anything another app needs stops
        // it, and nothing is removed.
        run(asAdmin(QStringLiteral("remove"), {productName(), snap(), m_picked.package}), -1, finished,
            eachLine);
    } else if (web) {
        run(asPerson(m_webRemoveScript, QStringList{m_picked.package} + uninstall), 5 * 60000, finished, eachLine);
    } else if (android) {
        run(asPerson(m_androidRemoveScript, {m_picked.package}), 10 * 60000, finished, eachLine);
    } else {
        run(asPerson(m_flathubRemoveScript, {m_picked.package}), 30 * 60000, finished, eachLine);
    }
}

void AppInstall::stopWaiting()
{
    if (stage() != QLatin1String("removing") || m_picked.source != QLatin1String("web") || !m_picked.left.isEmpty())
        return;
    stopRunning();
    const bool gone = !QFile::exists(entryPath(m_picked));
    if (!gone)
        m_why = QStringLiteral("%1 stays: Uninstall wasn't picked from its menu.").arg(m_picked.name);
    finishRemoving(gone, QStringLiteral("Stopped waiting for the browser."));
}

void AppInstall::finishRemoving(bool ok, const QString &output)
{
    if (ok)
        m_results.removeIf([this](const App &a) { return a.key == m_picked.key; });
    setNow(QString());
    setStage(ok ? QStringLiteral("removed") : QStringLiteral("failed"));
    Q_EMIT changed();
    QString tail = output;
    if (tail.size() > 2000)
        tail = QStringLiteral("...") + tail.right(2000);
    report(std::exchange(m_id, QString()), ok,
           ok ? QStringLiteral("Removed %1").arg(m_picked.name) : QStringLiteral("Removing %1 didn't finish").arg(m_picked.name),
           QStringLiteral("%1 ran its own card to remove an app: the person asked to remove \"%2\" and picked %3 (%4). %5\n"
                          "The end of the output:\n%6\n\nTell the person in a sentence how it went.")
               .arg(productName(), m_query, m_picked.name, m_picked.package,
                    ok ? QStringLiteral("It was removed.") : QStringLiteral("It failed: %1").arg(m_why),
                    tail.isEmpty() ? QStringLiteral("(none)") : tail));
}

void AppInstall::openApp(const QString &key)
{
    App app = m_picked;
    if (!key.isEmpty()) {
        const auto found = std::find_if(m_results.cbegin(), m_results.cend(), [&key](const App &a) { return a.key == key; });
        if (found == m_results.cend())
            return;
        app = *found;
    }
    if (!app.installed || app.package.isEmpty())
        return;
    QStringList program = asPerson(m_openScript, {app.source, app.package});
    QProcess::startDetached(program.takeFirst(), program);
}

void AppInstall::leaveStore()
{
    m_store = false;
    forgetFlathub();
}

void AppInstall::askStore()
{
    if (busy())
        return;
    forgetFlathub();
    m_store = true;
    m_removing = false;
    m_yours = false;
    m_query.clear();
    m_results.clear();
    m_picked = App();
    m_why.clear();
    clearProgress();
    m_storeMissing = m_storeProbe && m_storeProbe();
    setStage(QStringLiteral("store"));
    Q_EMIT changed();
}

void AppInstall::addStore()
{
    if (m_store && stage() == QLatin1String("store") && m_storeMissing)
        addMissingStore();
}

void AppInstall::addMissingStore()
{
    m_id = QStringLiteral("appstore-%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    QString unrecorded;
    if (!writeDown(m_id, QStringLiteral("Added the app store"),
                   pointed() ? QStringLiteral("Remove Discover with Remove an app, or go back to the restore point taken before")
                             : QStringLiteral("Remove Discover with Remove an app"),
                   &unrecorded)) {
        m_why = QStringLiteral("Nothing was changed: it couldn't be written in the notebook first. %1").arg(unrecorded);
        m_id.clear();
        setStage(QStringLiteral("failed"));
        Q_EMIT changed();
        return;
    }
    clearProgress();
    setNow(QStringLiteral("Waiting for your password"));
    setStage(QStringLiteral("adding"));
    Q_EMIT changed();
    const auto eachLine = [this](const QString &line) {
        appendLog(line);
        const Step step = pacmanStep(line, done(), total());
        setProgress(done() + (step.counts ? 1 : 0), step.total > 0 ? step.total : total());
        if (!step.now.isEmpty())
            setNow(step.now);
        else if (line.startsWith(QLatin1String("Fetching the package lists")))
            setNow(QStringLiteral("Fetching the list of apps"));
        else if (line.contains(QLatin1String("flathub")))
            setNow(QStringLiteral("Adding Flathub's apps"));
    };
    run(asAdmin(QStringLiteral("appstore"), {productName(), snap()}), -1,
        [this](int exitCode, const QString &output) {
            if (exitCode != 0)
                m_why = whyFailed(output, exitCode, QStringLiteral("Adding the app store"));
            finishStore(exitCode == 0, output);
        },
        eachLine);
}

void AppInstall::finishStore(bool ok, const QString &output)
{
    m_storeMissing = m_storeProbe && m_storeProbe();
    setNow(QString());
    setStage(ok ? QStringLiteral("added") : QStringLiteral("failed"));
    Q_EMIT changed();
    QString tail = output;
    if (tail.size() > 2000)
        tail = QStringLiteral("...") + tail.right(2000);
    report(std::exchange(m_id, QString()), ok,
           ok ? QStringLiteral("Added the app store") : QStringLiteral("Adding the app store didn't finish"),
           QStringLiteral("%1 ran its own Add the app store card: Discover and Flatpak from the system's shelf, then "
                          "Flathub. %2\nThe end of the output:\n%3\n\nTell the person in a sentence how it went.")
               .arg(productName(), ok ? QStringLiteral("It finished.") : QStringLiteral("It failed: %1").arg(m_why),
                    tail.isEmpty() ? QStringLiteral("(none)") : tail));
}

void AppInstall::openStore()
{
    QProcess::startDetached(QStringLiteral("plasma-discover"), {});
}

} // namespace splitrock
