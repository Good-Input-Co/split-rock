// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/PcCheck.h"

#include "app/Admin.h"
#include "app/Product.h"

#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

namespace splitrock {

namespace {

// Run as the person: nothing here changes anything. No serial number, address
// or name of the person's is ever read, so none can be sent.
const QString LookScript = QStringLiteral(R"SH(export LANG=C LC_ALL=C
echo "@@ dmi"
for f in sys_vendor product_name product_family product_version board_vendor board_name chassis_type; do
    printf '%s=%s\n' "$f" "$(cat /sys/class/dmi/id/$f 2>/dev/null)"
done
echo "@@ pci"
# class|vendor|device|driver|name, for graphics, Wi-Fi and sound.
for d in /sys/bus/pci/devices/*; do
    c=$(cat "$d/class" 2>/dev/null)
    case "$c" in 0x03*|0x0280*|0x0401*|0x0403*) ;; *) continue ;; esac
    drv=; [ -e "$d/driver" ] && drv=$(basename "$(readlink -f "$d/driver")")
    name=$(command -v lspci >/dev/null 2>&1 && lspci -s "${d##*/}" 2>/dev/null | sed 's/^[^ ]* [^:]*: //; s/ (rev [0-9a-f]*)$//')
    printf '%s|%s|%s|%s|%s\n' "$c" "$(cat "$d/vendor")" "$(cat "$d/device")" "$drv" "$name"
done
echo "@@ render"
ls /dev/dri 2>/dev/null | grep '^renderD'
echo "@@ backlight"
ls /sys/class/backlight 2>/dev/null
echo "@@ wifi"
for n in /sys/class/net/*; do
    { [ -d "$n/wireless" ] || [ -e "$n/phy80211" ]; } && cat "$n/operstate" 2>/dev/null
done
echo "@@ bluetooth"
ls /sys/class/bluetooth 2>/dev/null | grep '^hci[0-9]*$'
echo "@@ playback"
grep -h 'playback' /proc/asound/pcm 2>/dev/null
echo "@@ battery"
for b in /sys/class/power_supply/*; do
    [ "$(cat "$b/type" 2>/dev/null)" = Battery ] && [ "$(cat "$b/scope" 2>/dev/null)" != Device ] \
        && [ "$(cat "$b/present" 2>/dev/null || echo 1)" != 0 ] && printf 'charge %s\n' "$(cat "$b/capacity" 2>/dev/null)"
done
echo "@@ keylight"
ls /sys/class/leds 2>/dev/null | grep 'kbd_backlight'
echo "@@ camera"
cat /sys/class/video4linux/*/name 2>/dev/null | sort -u
echo "@@ input"
udevadm info --export-db 2>/dev/null | grep -E '^E: ID_INPUT_(TOUCHSCREEN|TABLET)=1$' | sort -u
echo "@@ fingerprint"
busctl --system --timeout=3 call net.reactivated.Fprint /net/reactivated/Fprint/Manager \
    net.reactivated.Fprint.Manager GetDevices 2>/dev/null
echo "@@ slept"
cat /sys/power/suspend_stats/success 2>/dev/null
echo "@@ system"
( . /etc/os-release 2>/dev/null; printf 'id=%s\nname=%s\nversion=%s\n' "$ID" "$NAME" "$VERSION_ID" )
printf 'kernel=%s\n' "$(uname -r)"
command -v plasmashell >/dev/null 2>&1 && printf 'plasma=%s\n' "$(plasmashell --version 2>/dev/null | awk '{print $2}')"
command -v pacman >/dev/null 2>&1 && printf 'shuffle=%s\n' "$(pacman -Q shuffle-plasma 2>/dev/null | awk '{print $2}')"
echo "@@ end"
)SH");

const QString Settings = QStringLiteral("pc-check");
const QString Organization = QStringLiteral("split-rock");

// In place of a status, where the site was never reached.
constexpr int Unreached = -1;

QMap<QString, QString> pairs(const QStringList &lines)
{
    QMap<QString, QString> found;
    for (const QString &line : lines) {
        const qsizetype at = line.indexOf(QLatin1Char('='));
        if (at > 0)
            found.insert(line.left(at), line.mid(at + 1).trimmed());
    }
    return found;
}

// What a maker leaves when it fills in nothing.
QString filled(const QString &text)
{
    static const QStringList blanks{
        QStringLiteral("System Product Name"), QStringLiteral("System manufacturer"), QStringLiteral("System Version"),
        QStringLiteral("To be filled by O.E.M."), QStringLiteral("Default string"), QStringLiteral("Not Specified"),
        QStringLiteral("Not Applicable"), QStringLiteral("None"), QStringLiteral("O.E.M."), QStringLiteral("INVALID"),
        QStringLiteral("Unknown")};
    return blanks.contains(text, Qt::CaseInsensitive) ? QString() : text.simplified();
}

QString makerName(const QString &maker)
{
    static const QList<std::pair<QString, QString>> names{
        {QStringLiteral("asus"), QStringLiteral("ASUS")},          {QStringLiteral("lenovo"), QStringLiteral("Lenovo")},
        {QStringLiteral("dell"), QStringLiteral("Dell")},          {QStringLiteral("hewlett"), QStringLiteral("HP")},
        {QStringLiteral("hp"), QStringLiteral("HP")},              {QStringLiteral("acer"), QStringLiteral("Acer")},
        {QStringLiteral("micro-star"), QStringLiteral("MSI")},     {QStringLiteral("msi"), QStringLiteral("MSI")},
        {QStringLiteral("gigabyte"), QStringLiteral("Gigabyte")},  {QStringLiteral("asrock"), QStringLiteral("ASRock")},
        {QStringLiteral("microsoft"), QStringLiteral("Microsoft")},{QStringLiteral("framework"), QStringLiteral("Framework")},
        {QStringLiteral("samsung"), QStringLiteral("Samsung")},    {QStringLiteral("razer"), QStringLiteral("Razer")},
        {QStringLiteral("huawei"), QStringLiteral("Huawei")},      {QStringLiteral("lg "), QStringLiteral("LG")},
        {QStringLiteral("apple"), QStringLiteral("Apple")}};
    const QString low = maker.toLower();
    for (const auto &[start, name] : names) {
        if (low.startsWith(start))
            return name;
    }
    return maker;
}

// laptop, tablet, desktop or computer, from the DMI chassis type.
QString kindOf(int chassis)
{
    switch (chassis) {
    case 8: case 9: case 10: case 14: case 31:
        return QStringLiteral("laptop");
    case 11: case 30: case 32:
        return QStringLiteral("tablet");
    case 3: case 4: case 5: case 6: case 7: case 13: case 15: case 16: case 24: case 35: case 36:
        return QStringLiteral("desktop");
    }
    return QStringLiteral("computer");
}

// A chip's name as the preview shows it, its maker's shortened; the report
// keeps it whole, in the exact text.
QString chipName(QString name)
{
    name.replace(QLatin1String("Advanced Micro Devices, Inc. [AMD/ATI]"), QLatin1String("AMD"));
    name.replace(QLatin1String("Advanced Micro Devices, Inc. [AMD]"), QLatin1String("AMD"));
    static const QRegularExpression company(QStringLiteral(R"(,? (Corporation|Corp\.|Co\., Ltd\.|Inc\.|Limited|Technologies))"));
    name.remove(company);
    // A chip sold under several names lists them all; its own name says enough.
    static const QRegularExpression several(QStringLiteral(R"( ?\[[^\]]* / [^\]]*\]$)"));
    return name.contains(QLatin1Char('[')) && name.indexOf(several) > 0 ? name.remove(several) : name;
}

// Two notes, a second long, as a sound file any player takes.
QByteArray tone()
{
    constexpr int rate = 44100;
    QByteArray samples;
    QDataStream out(&samples, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    for (int i = 0; i < rate; ++i) {
        const double pitch = i < rate / 2 ? 523.25 : 659.25;
        const int part = i % (rate / 2);
        const double fade = std::min({1.0, part / 900.0, (rate / 2 - part) / 6000.0});
        out << qint16(9000 * fade * std::sin(2 * 3.14159265358979 * pitch * i / rate));
    }
    QByteArray file;
    QDataStream head(&file, QIODevice::WriteOnly);
    head.setByteOrder(QDataStream::LittleEndian);
    head.writeRawData("RIFF", 4);
    head << quint32(36 + samples.size());
    head.writeRawData("WAVEfmt ", 8);
    head << quint32(16) << quint16(1) << quint16(1) << quint32(rate) << quint32(rate * 2) << quint16(2) << quint16(16);
    head.writeRawData("data", 4);
    head << quint32(samples.size());
    return file + samples;
}

QString cameraApp()
{
    for (const char *app : {"kamoso", "snapshot", "cheese", "guvcview"}) {
        const QString found = QStandardPaths::findExecutable(QString::fromLatin1(app));
        if (!found.isEmpty())
            return found;
    }
    return {};
}

void attemptForReal(const QString &id)
{
    if (id == QLatin1String("sound")) {
        PcCheck::playNotes();
    } else if (id == QLatin1String("camera")) {
        QProcess::startDetached(cameraApp(), {});
    } else if (id == QLatin1String("sleep")) {
        QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("suspend")});
    }
}

// The report has gone or been deleted by now, so a line that can't be written
// is only said in the log. Nowhere to write it is ordinary: Shuffle on other
// systems doesn't run the register.
void noteForReal(const QString &what)
{
    if (!registerRunning())
        return;
    QString why;
    const QStringList program = registerJob({registerProgram()}, QStringLiteral("pc-report"), {what}, &why);
    if (program.isEmpty() || !QProcess::startDetached(program.first(), program.mid(1)))
        qWarning().noquote() << QStringLiteral("%1: the record has no line for this report: %2").arg(productName(), why);
}

// What each question says; the title is the row's own.
struct Ask {
    QString question;
    QString detail;
    QString attempt;
};

Ask words(const QString &id, const PcCheck::Look &look)
{
    if (id == QLatin1String("sound"))
        return {QStringLiteral("Do you hear two notes?"),
                QStringLiteral("Turn the volume up a little, then play them."), QStringLiteral("Play the notes")};
    if (id == QLatin1String("camera"))
        return {QStringLiteral("Does the camera show you?"),
                cameraApp().isEmpty() ? QStringLiteral("Open any app that uses the camera and look.")
                                      : QStringLiteral("Open the camera and look. Nothing is kept."),
                cameraApp().isEmpty() ? QString() : QStringLiteral("Open the camera")};
    if (id == QLatin1String("brightness"))
        return {QStringLiteral("Does the screen get brighter and dimmer?"),
                QStringLiteral("Use the brightness keys, or the slider in the desktop's quick settings."), {}};
    if (id == QLatin1String("touch"))
        return {QStringLiteral("Does the screen answer your finger?"),
                QStringLiteral("Tap Yes with a finger. If nothing happens, choose No with the mouse."), {}};
    if (id == QLatin1String("pen"))
        return {QStringLiteral("Does the pen work?"),
                QStringLiteral("Tap Yes with the pen. If nothing happens, choose No another way."), {}};
    if (id == QLatin1String("keylight"))
        return {QStringLiteral("Does the keyboard light up?"),
                QStringLiteral("Use the keyboard light keys. It may need a dark room to show."), {}};
    if (id == QLatin1String("sleep"))
        return {QStringLiteral("Does it sleep, and wake up as you left it?"),
                look.kind == QLatin1String("laptop")
                    ? QStringLiteral("Save your work first. Close the lid, wait ten seconds, then open it.")
                    : QStringLiteral("Save your work first. Put it to sleep, wait ten seconds, then wake it."),
                QStringLiteral("Sleep now")};
    return {};
}

QString productTitleOf(const QString &product)
{
    return product == QLatin1String("inputos") ? QStringLiteral("inputOS")
         : product == QLatin1String("shuffle") ? QStringLiteral("Shuffle") : QString();
}

QString stateWords(const QString &state)
{
    return state == QLatin1String("works") ? QStringLiteral("works")
         : state == QLatin1String("fails") ? QStringLiteral("doesn't work") : QStringLiteral("not checked");
}

} // namespace

void PcCheck::playNotes()
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(folder);
    const QString path = folder + QStringLiteral("/check-tone.wav");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(tone());
    file.close();
    for (const char *player : {"pw-play", "paplay", "aplay"}) {
        if (QProcess::startDetached(QString::fromLatin1(player), {path}))
            return;
    }
}

PcCheck::PcCheck(QObject *parent)
    : Chore(parent)
    , m_lookScript(LookScript)
    , m_service(QStringLiteral("https://goodinput.co/api/pcs"))
    , m_attempt(attemptForReal)
    , m_note(noteForReal)
{
}

QString PcCheck::defaultLookScript()
{
    return LookScript;
}

bool PcCheck::lookFinished(const QString &output)
{
    return output.trimmed().endsWith(QLatin1String("@@ end"));
}

bool PcCheck::busy() const
{
    return stage() == QLatin1String("looking") || stage() == QLatin1String("sending");
}

PcCheck::Look PcCheck::readLook(const QString &output)
{
    const QMap<QString, QStringList> found = sections(output);
    Look look;

    const QMap<QString, QString> dmi = pairs(found.value(QStringLiteral("dmi")));
    look.kind = kindOf(dmi.value(QStringLiteral("chassis_type")).toInt());
    look.maker = makerName(filled(dmi.value(QStringLiteral("sys_vendor"))));
    look.model = filled(dmi.value(QStringLiteral("product_name")));
    // Lenovo's product name is a number; the name people know is its family's
    // or its version's.
    if (look.maker == QLatin1String("Lenovo")) {
        for (const char *key : {"product_version", "product_family"}) {
            const QString name = filled(dmi.value(QString::fromLatin1(key)));
            if (name.contains(QLatin1Char(' '))) {
                look.model = name;
                break;
            }
        }
    }
    // A computer someone built goes by its board.
    if (look.model.isEmpty()) {
        look.maker = makerName(filled(dmi.value(QStringLiteral("board_vendor"))));
        look.model = filled(dmi.value(QStringLiteral("board_name")));
        if (!look.model.isEmpty())
            look.model += QStringLiteral(" board");
    }
    // ASUS writes the board after the model, "GZ302EA_GZ302EA", and some
    // makers start the model with their own name.
    static const QRegularExpression twice(QStringLiteral(R"(\b(\w+)_\1\b)"));
    look.model.replace(twice, QStringLiteral("\\1"));
    if (!look.maker.isEmpty() && look.model.startsWith(look.maker + QLatin1Char(' '), Qt::CaseInsensitive))
        look.model = look.model.mid(look.maker.size() + 1);

    const auto add = [&look](const char *id, const char *title, const char *state, const QString &detail) {
        look.items.append({QString::fromLatin1(id), QString::fromUtf8(title), QString::fromLatin1(state), detail});
    };

    // The chips, by kind, each with the driver it runs on.
    QMap<QString, QJsonArray> chips;
    QMap<QString, QStringList> undriven;
    for (const QString &line : found.value(QStringLiteral("pci"))) {
        const QStringList part = line.split(QLatin1Char('|'));
        if (part.size() < 5)
            continue;
        const QString kind = part.at(0).startsWith(QLatin1String("0x03")) ? QStringLiteral("graphics")
                           : part.at(0).startsWith(QLatin1String("0x0280")) ? QStringLiteral("wifi") : QStringLiteral("sound");
        const QString name = part.mid(4).join(QLatin1Char('|')).simplified();
        chips[kind].append(QJsonObject{{QStringLiteral("id"), part.at(1).mid(2) + QLatin1Char(':') + part.at(2).mid(2)},
                                       {QStringLiteral("name"), name.left(120)},
                                       {QStringLiteral("driver"), part.at(3)}});
        if (part.at(3).isEmpty())
            undriven[kind].append(name.isEmpty() ? QStringLiteral("a chip it can't name") : name);
    }
    for (auto it = chips.cbegin(); it != chips.cend(); ++it)
        look.chips.insert(it.key(), it.value());

    const auto noDriver = [&undriven](const char *kind) {
        return QStringLiteral("No driver runs %1.").arg(undriven.value(QString::fromLatin1(kind)).join(QStringLiteral(", ")));
    };
    if (undriven.contains(QStringLiteral("graphics")))
        add("graphics", "Graphics", "fails", noDriver("graphics"));
    else if (found.value(QStringLiteral("render")).isEmpty())
        add("graphics", "Graphics", "fails", QStringLiteral("The screen works without the graphics chip's help, so it will be slow."));
    else
        add("graphics", "Graphics", "works", QStringLiteral("Drawn by the graphics chip."));

    const QStringList wifi = found.value(QStringLiteral("wifi"));
    if (!wifi.isEmpty())
        add("wifi", "Wi-Fi", "works", wifi.contains(QStringLiteral("up")) ? QStringLiteral("Connected.") : QStringLiteral("Found and ready."));
    else if (undriven.contains(QStringLiteral("wifi")))
        add("wifi", "Wi-Fi", "fails", noDriver("wifi"));
    if (!found.value(QStringLiteral("bluetooth")).isEmpty())
        add("bluetooth", "Bluetooth", "works", QStringLiteral("Found and ready."));
    const QStringList battery = found.value(QStringLiteral("battery"));
    if (!battery.isEmpty()) {
        const QString charge = battery.first().section(QLatin1Char(' '), 1);
        if (charge.isEmpty())
            add("battery", "Battery", "fails", QStringLiteral("It doesn't say how full it is."));
        else
            add("battery", "Battery", "works", QStringLiteral("It says it is %1% full.").arg(charge));
    }
    if (found.value(QStringLiteral("fingerprint")).join(QString()).contains(QRegularExpression(QStringLiteral("^ao [1-9]"))))
        add("fingerprint", "Fingerprint reader", "works", QStringLiteral("Found and ready."));

    // What only a person can judge, where this computer has it.
    if (!found.value(QStringLiteral("playback")).isEmpty())
        add("sound", "Sound", "ask", {});
    else if (undriven.contains(QStringLiteral("sound")))
        add("sound", "Sound", "fails", noDriver("sound"));
    if (!found.value(QStringLiteral("backlight")).isEmpty())
        add("brightness", "Screen brightness", "ask", {});
    if (!found.value(QStringLiteral("camera")).isEmpty())
        add("camera", "Camera", "ask", {});
    const QString input = found.value(QStringLiteral("input")).join(QLatin1Char(' '));
    if (input.contains(QLatin1String("TOUCHSCREEN")))
        add("touch", "Touch screen", "ask", {});
    if (input.contains(QLatin1String("TABLET")))
        add("pen", "Pen", "ask", {});
    if (!found.value(QStringLiteral("keylight")).isEmpty())
        add("keylight", "Keyboard light", "ask", {});
    look.slept = found.value(QStringLiteral("slept")).value(0).toInt();
    // Last: the only one that interrupts what the person is doing.
    add("sleep", "Sleep and wake", "ask", {});

    const QMap<QString, QString> system = pairs(found.value(QStringLiteral("system")));
    look.system = system.value(QStringLiteral("name"));
    look.systemVersion = system.value(QStringLiteral("version"));
    look.kernel = system.value(QStringLiteral("kernel"));
    look.plasma = system.value(QStringLiteral("plasma"));
    // The package's own version, without pacman's release number.
    const QString shuffle = system.value(QStringLiteral("shuffle")).section(QLatin1Char('-'), 0, 0);
    if (system.value(QStringLiteral("id")) == QLatin1String("inputos")) {
        look.product = QStringLiteral("inputos");
        look.version = look.systemVersion;
    } else if (!shuffle.isEmpty()) {
        look.product = QStringLiteral("shuffle");
        look.version = shuffle;
    }
    return look;
}

QJsonObject PcCheck::report(const Look &look, const QString &token)
{
    QJsonObject checks;
    for (const Item &item : look.items)
        checks.insert(item.id, item.state == QLatin1String("ask") ? QStringLiteral("skipped") : item.state);
    return {{QStringLiteral("format"), 1},
            {QStringLiteral("token"), token},
            {QStringLiteral("product"), look.product},
            {QStringLiteral("version"), look.version},
            {QStringLiteral("maker"), look.maker},
            {QStringLiteral("model"), look.model},
            {QStringLiteral("kind"), look.kind},
            {QStringLiteral("system"), QString(look.system + QLatin1Char(' ') + look.systemVersion).trimmed()},
            {QStringLiteral("kernel"), look.kernel},
            {QStringLiteral("plasma"), look.plasma},
            {QStringLiteral("chips"), look.chips},
            {QStringLiteral("checks"), checks}};
}

QString PcCheck::computer() const
{
    const QString name = (m_look.maker + QLatin1Char(' ') + m_look.model).trimmed();
    return name.isEmpty() ? QStringLiteral("This PC") : name;
}

QString PcCheck::product() const
{
    // With no make or model there is nothing to list it under.
    return m_look.maker.isEmpty() || m_look.model.isEmpty() ? QString() : productTitleOf(m_look.product);
}

QVariantList PcCheck::itemList() const
{
    QVariantList listed;
    for (const Item &item : m_look.items)
        listed.append(QVariantMap{{QStringLiteral("id"), item.id}, {QStringLiteral("title"), item.title},
                                  {QStringLiteral("state"), item.state}, {QStringLiteral("detail"), item.detail}});
    return listed;
}

int PcCheck::failing() const
{
    return int(std::count_if(m_look.items.cbegin(), m_look.items.cend(),
                             [](const Item &item) { return item.state == QLatin1String("fails"); }));
}

QVariantMap PcCheck::question() const
{
    if (stage() != QLatin1String("asking") || m_asked >= m_questions.size())
        return {};
    const QString id = m_questions.at(m_asked);
    const Ask ask = words(id, m_look);
    return {{QStringLiteral("id"), id}, {QStringLiteral("title"), ask.question}, {QStringLiteral("detail"), ask.detail},
            {QStringLiteral("attempt"), ask.attempt}};
}

QVariantList PcCheck::sends() const
{
    QStringList chips;
    for (const QJsonValue &kind : m_look.chips) {
        for (const QJsonValue &chip : kind.toArray()) {
            const QString name = chip.toObject().value(QStringLiteral("name")).toString();
            chips.append(name.isEmpty() ? chip.toObject().value(QStringLiteral("id")).toString() : chipName(name));
        }
    }
    QStringList results;
    for (const Item &item : m_look.items)
        results.append(QStringLiteral("%1 %2").arg(item.title, stateWords(item.state)));
    QStringList system;
    if (m_look.product == QLatin1String("shuffle"))
        system.append(QStringLiteral("Shuffle %1").arg(m_look.version));
    system.append((m_look.system + QLatin1Char(' ') + m_look.systemVersion).trimmed());
    if (!m_look.plasma.isEmpty())
        system.append(QStringLiteral("Plasma %1").arg(m_look.plasma));
    const auto row = [](const QString &title, const QString &detail) {
        return QVariantMap{{QStringLiteral("title"), title}, {QStringLiteral("detail"), detail}};
    };
    return {row(QStringLiteral("Make and model"), computer()),
            row(QStringLiteral("Chips"), chips.isEmpty() ? QStringLiteral("None named") : chips.join(QLatin1Char('\n'))),
            row(QStringLiteral("Software"), system.join(QStringLiteral(" · "))
                                                 // On a line of its own: a kernel someone built may carry a name they gave it.
                                                 + QStringLiteral("\nLinux %1").arg(m_look.kernel)),
            row(QStringLiteral("Results"), results.join(QStringLiteral(", ")) + QLatin1Char('.')),
            row(QStringLiteral("A random number"),
                QStringLiteral("Made up for this, so you can send again or take the report\u00a0back."))};
}

QString PcCheck::exactText() const
{
    if (stage() != QLatin1String("preview") && stage() != QLatin1String("sending"))
        return {};
    return QString::fromUtf8(QJsonDocument(report(m_look, const_cast<PcCheck *>(this)->token(true))).toJson());
}

QString PcCheck::token(bool make)
{
    QSettings settings(Organization, Settings);
    QString token = settings.value(QStringLiteral("token")).toString();
    if (token.isEmpty() && make) {
        quint32 random[4];
        QRandomGenerator::system()->fillRange(random);
        token = QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(random), sizeof random).toHex());
        settings.setValue(QStringLiteral("token"), token);
    }
    return token;
}

void PcCheck::check()
{
    if (busy())
        return;
    m_look = {};
    m_questions.clear();
    m_asked = 0;
    m_problem.clear();
    m_tried = false;
    m_shared = QSettings(Organization, Settings).value(QStringLiteral("shared")).toBool();
    m_unsure = QSettings(Organization, Settings).value(QStringLiteral("unsure")).toBool();
    setStage(QStringLiteral("looking"));
    run(asPerson(m_lookScript), 60000, [this](int, const QString &output) {
        if (!lookFinished(output)) {
            m_problem = QStringLiteral("The check stopped before it finished. Try again.");
            setStage(QStringLiteral("done"));
            return;
        }
        m_look = readLook(output);
        for (const Item &item : std::as_const(m_look.items)) {
            if (item.state == QLatin1String("ask"))
                m_questions.append(item.id);
        }
        setStage(m_questions.isEmpty() ? QStringLiteral("done") : QStringLiteral("asking"));
    });
}

void PcCheck::answer(const QString &state)
{
    static const QHash<QString, QString> said{{QStringLiteral("works"), QStringLiteral("You said it works.")},
                                              {QStringLiteral("fails"), QStringLiteral("You said it doesn't work.")},
                                              {QStringLiteral("skipped"), QStringLiteral("Skipped.")}};
    if (stage() != QLatin1String("asking") || !said.contains(state))
        return;
    for (Item &item : m_look.items) {
        if (item.id == m_questions.at(m_asked)) {
            item.state = state;
            item.detail = said.value(state);
        }
    }
    ++m_asked;
    if (m_asked >= m_questions.size())
        setStage(QStringLiteral("done"));
    else
        Q_EMIT changed();
}

void PcCheck::back()
{
    if (stage() == QLatin1String("preview")) {
        m_problem.clear();
        setStage(QStringLiteral("done"));
    } else if (stage() == QLatin1String("asking") && m_asked > 0) {
        --m_asked;
        Q_EMIT changed();
    }
}

void PcCheck::attempt()
{
    if (stage() == QLatin1String("asking"))
        m_attempt(m_questions.at(m_asked));
}

void PcCheck::preview()
{
    if (stage() == QLatin1String("done") && !product().isEmpty())
        setStage(QStringLiteral("preview"));
}

void PcCheck::request(const QByteArray &verb, const QJsonObject &body, std::function<void(bool, int)> done)
{
    if (!m_network)
        m_network = new QNetworkAccessManager(this);
    QNetworkRequest request(m_service);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    // Only what the report holds: not Qt's version or the person's language.
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("check-this-pc/1"));
    request.setRawHeader("Accept-Language", "en");
    // Never on to another address, which the person wasn't told of.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(20000);
    QNetworkReply *reply = m_network->sendCustomRequest(request, verb, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        // No status is no answer: either the site was never reached, or what
        // went may have arrived all the same.
        const bool unreached = reply->error() == QNetworkReply::HostNotFoundError
            || reply->error() == QNetworkReply::ConnectionRefusedError;
        done(status == 200, status == 0 && unreached ? Unreached : status);
    });
}

void PcCheck::send()
{
    if (stage() != QLatin1String("preview"))
        return;
    m_problem.clear();
    const QJsonObject body = report(m_look, token(true));
    m_tried = true;
    setStage(QStringLiteral("sending"));
    request("POST", body, [this](bool ok, int status) {
        if (!ok) {
            m_problem = status == 429 ? QStringLiteral("Too many reports came from this connection today. Try again tomorrow.")
                      // The site is there, but not this part of it.
                      : status == 404 ? QStringLiteral("Good Input isn't taking reports yet, so yours wasn't kept. Try again another day.")
                      : status == Unreached ? QStringLiteral("Good Input didn't answer. Check the internet connection and try again.")
                      : status == 0   ? QStringLiteral("Good Input didn't answer, so your report may or may not have arrived. You can send it again.")
                                      : QStringLiteral("Good Input couldn't take the report just now, so it wasn't kept. Try again later.");
            if (status == 0 && !m_shared) {
                m_unsure = true;
                QSettings(Organization, Settings).setValue(QStringLiteral("unsure"), true);
            }
            setStage(QStringLiteral("preview"));
            return;
        }
        m_shared = true;
        m_unsure = false;
        QSettings settings(Organization, Settings);
        settings.setValue(QStringLiteral("shared"), true);
        settings.remove(QStringLiteral("unsure"));
        m_note(QStringLiteral("sent"));
        setStage(QStringLiteral("sent"));
    });
}

void PcCheck::takeBack()
{
    const QString mine = token(false);
    if (busy() || !(m_shared || m_unsure) || mine.isEmpty())
        return;
    m_problem.clear();
    const QString before = stage();
    setStage(QStringLiteral("sending"));
    request("DELETE", {{QStringLiteral("token"), mine}}, [this, before](bool ok, int) {
        if (ok) {
            // A report sent later starts afresh, with nothing tying the two.
            QSettings(Organization, Settings).clear();
            // The record says it only of a report it says was sent.
            if (m_shared)
                m_note(QStringLiteral("taken-back"));
            m_shared = false;
            m_unsure = false;
            setStage(QStringLiteral("done"));
            return;
        }
        m_problem = QStringLiteral("That didn't go through, so your report may still be there. Try again later.");
        setStage(before);
    });
}

void PcCheck::openList()
{
    openLink(QStringLiteral("https://goodinput.co/pcs"));
}

} // namespace splitrock
