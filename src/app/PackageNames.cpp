// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/PackageNames.h"

#include "app/Product.h"

#include <QList>
#include <QRegularExpression>

#include <utility>

namespace splitrock {

QString ownPackageName(const QString &package)
{
    // The suite's own parts, by the names Shuffle gives them inside it.
    static const QMap<QString, std::pair<QString, QString>> suite{
        {QStringLiteral("kadunce"), {QStringLiteral("Shuffle Cards"), QStringLiteral("Kadunce")}},
        {QStringLiteral("tettegouche"), {QStringLiteral("Shuffle Search"), QStringLiteral("Tettegouche")}},
        {QStringLiteral("temperance"), {QStringLiteral("Shuffle Status"), QStringLiteral("Temperance")}},
        {QStringLiteral("gooseberry"), {QStringLiteral("Shuffle Notes"), QStringLiteral("Gooseberry")}},
        {QStringLiteral("shuffle-keyboard"), {QStringLiteral("Shuffle Keyboard"), QStringLiteral("Shuffle Keyboard")}},
        {QStringLiteral("shuffle-plasma"), {QStringLiteral("Shuffle"), QStringLiteral("Shuffle")}},
    };
    if (const auto it = suite.constFind(package); it != suite.constEnd())
        return insideShuffle() ? it->first : it->second;
    if (package == QLatin1String("split-rock") || package.startsWith(QLatin1String("split-rock-")))
        return productName();
    if (package.startsWith(QLatin1String("inputos-")))
        return QStringLiteral("inputOS");
    return QString();
}

QString ownPackageIcon(const QString &package, const QString &launchers)
{
    if (package == QLatin1String("tettegouche"))
        return QStringLiteral("co.goodinput.tettegouche-logo");
    return package.startsWith(QLatin1String("inputos-")) ? QString() : launchers;
}

QString knownPackageName(const QString &package)
{
    static const QList<std::pair<QRegularExpression, QString>> names{
        {QRegularExpression(QStringLiteral("^(man-pages|man-db)$")), QStringLiteral("Manual pages")},
        {QRegularExpression(QStringLiteral("^limine$")), QStringLiteral("Startup menu (Limine)")},
        {QRegularExpression(QStringLiteral("^grub$")), QStringLiteral("Startup menu (GRUB)")},
        {QRegularExpression(QStringLiteral("^linux(-cachyos[a-z0-9-]*|-lts|-zen|-hardened)?$")),
         QStringLiteral("The system's core (Linux)")},
        {QRegularExpression(QStringLiteral("^linux-firmware")), QStringLiteral("Device firmware")},
        {QRegularExpression(QStringLiteral("^hunspell")), QStringLiteral("Spell checking (Hunspell)")},
        {QRegularExpression(QStringLiteral("^(lib32-)?mesa$")), QStringLiteral("Graphics drivers (Mesa)")},
        {QRegularExpression(QStringLiteral("^(lib32-)?nvidia")), QStringLiteral("Graphics drivers (NVIDIA)")},
        {QRegularExpression(QStringLiteral("^pipewire")), QStringLiteral("Sound (PipeWire)")},
        {QRegularExpression(QStringLiteral("^networkmanager$")), QStringLiteral("Network connections")},
        {QRegularExpression(QStringLiteral("^bluez")), QStringLiteral("Bluetooth")},
        {QRegularExpression(QStringLiteral("^(plasma-workspace|plasma-desktop|kwin)$")), QStringLiteral("Plasma desktop")},
    };
    if (const QString own = ownPackageName(package); !own.isEmpty())
        return own;
    for (const auto &[pattern, name] : names) {
        if (pattern.match(package).hasMatch())
            return name;
    }
    return QString();
}

namespace {
// One column of the lines, by the package in the first.
QMap<QString, QString> column(const QStringList &lines, int which)
{
    QMap<QString, QString> found;
    for (const QString &text : lines) {
        const QStringList columns = text.split(QLatin1Char('\t'));
        const QString value = columns.value(which).trimmed();
        if (!columns.constFirst().isEmpty() && !value.isEmpty())
            found.insert(columns.constFirst(), value);
    }
    return found;
}
} // namespace

QMap<QString, QString> readLauncherNames(const QStringList &lines)
{
    return column(lines, 1);
}

QMap<QString, QString> readLauncherIcons(const QStringList &lines)
{
    return column(lines, 2);
}

QString launcherNamesScript()
{
    // One pacman call for every package: one call per package took about a second
    // each, which with 213 updates waiting kept the card listing for minutes
    // (0.2.test4 W1).
    return QStringLiteral(R"SH(sort -u | grep -E '^[a-z0-9@._+][a-z0-9@._+-]*$' | LC_ALL=C xargs -r pacman -Ql 2>/dev/null \
    | awk '{ p = $1; d = substr($0, length(p) + 2) }
        d ~ /^\/usr\/share\/applications\/[^\/]+\.desktop$/ { print p " " d }' \
    | while read -r p d; do
    [ "$p" = "$named" ] && continue
    grep -qiE '^(NoDisplay|Hidden)=true' "$d" 2>/dev/null && continue
    n=$(sed -n 's/^Name=//p' "$d" 2>/dev/null | head -n 1)
    [ -n "$n" ] || continue
    named=$p
    printf '%s\t%s\t%s\n' "$p" "$n" "$(sed -n 's/^Icon=//p' "$d" | head -n 1)"
done)SH");
}

QString packageName(const QString &package, const QMap<QString, QString> &launchers)
{
    if (const QString own = ownPackageName(package); !own.isEmpty())
        return own;
    const QString launcher = launchers.value(package);
    return launcher.isEmpty() ? knownPackageName(package) : launcher;
}

} // namespace splitrock
