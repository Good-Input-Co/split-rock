// SPDX-License-Identifier: GPL-2.0-or-later
#include "repair/Repairs.h"

#include "app/Product.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTimer>

#include <algorithm>

namespace splitrock {
namespace {

const QString NoWayBack = QStringLiteral("It changes no setting, so there is nothing to put back.");

using Repair = Repairs::Repair;
using Look = Repairs::Look;

Repair repair(const char *id, const char *area, const char *title, const char *does)
{
    Repair r;
    r.id = QString::fromLatin1(id);
    r.area = QString::fromLatin1(area);
    r.title = QString::fromUtf8(title);
    r.does = QString::fromUtf8(does);
    r.back = NoWayBack;
    return r;
}

Repair undone(Repair r, const char *back)
{
    r.undoes = true;
    r.back = QString::fromUtf8(back);
    return r;
}

Repair lasting(Repair r, const char *back)
{
    r.back = QString::fromUtf8(back);
    return r;
}

Repair oneWay(Repair r, const char *back)
{
    r.oneWay = true;
    return lasting(r, back);
}

Repair system(Repair r, int settle = 6)
{
    r.admin = true;
    r.settle = settle;
    return r;
}

// The administrator's repairs that are put back by their own job, not by a
// restore point.
bool ownWayBack(const QString &repair)
{
    return repair == QLatin1String("clock-on") || repair == QLatin1String("servers-first");
}

QString isOpen()
{
    return QStringLiteral("It is open, so nothing was changed. Close it, then try again.");
}

// It takes the name of one thing the look found.
Repair named(Repair r)
{
    r.names = 1;
    return r;
}

Repair part(Repair r, int names)
{
    r.admin = true;
    r.point = true;
    r.undoes = true;
    r.names = names;
    r.settle = 0;
    r.back = QStringLiteral("The restore point taken first puts it back.");
    return r;
}

bool isPackage(const QString &a)
{
    static const QRegularExpression name(QStringLiteral(R"x(\A[a-z0-9@_+][a-z0-9@._+-]{0,127}\z)x"));
    return name.match(a).hasMatch();
}

// The file name of a service or an Autostart entry, as split-rock-mend takes
// one: no quote and no slash, so it is one word between quotes.
bool isEntry(const QString &a)
{
    static const QRegularExpression name(QStringLiteral(R"x(\A[A-Za-z0-9][A-Za-z0-9:_.\\@+ -]{0,190}\.(?:service|desktop)\z)x"));
    return name.match(a).hasMatch();
}

// A name in a title: an entry's without what kind of file it is.
QString spoken(const QString &name)
{
    return isEntry(name) ? name.left(name.lastIndexOf(QLatin1Char('.'))) : name;
}

void offer(Look &look, const char *repair, const QStringList &names = {})
{
    look.offers.append({QString::fromLatin1(repair), names});
}

void problem(Look &look, const QString &id, const QString &words, const QString &advice = {})
{
    look.problems.append({id, words, advice});
}

using Sections = QMap<QString, QStringList>;

void saw(Look &look, const char *id, const QString &title, const QString &detail, const char *state)
{
    look.seen.append({QString::fromLatin1(id), title, detail, QString::fromLatin1(state)});
}

bool says(const Sections &s, const char *section, const char *word)
{
    return s.value(QString::fromLatin1(section)).contains(QLatin1String(word));
}

bool nothing(const Sections &s, const char *section)
{
    return s.value(QString::fromLatin1(section)).isEmpty();
}

// Drivers an update replaced under the running system: until a restart no
// driver can be loaded, so no repair of one is offered, and a device that is
// missing is missing for that.
bool driversGone(const Sections &s)
{
    return says(s, "kernel", "gone");
}

void needsRestart(Look &look)
{
    problem(look, QStringLiteral("restart"),
            QStringLiteral("An update replaced this computer's drivers, and it hasn't been restarted since."),
            QStringLiteral("Restart the computer first. New devices can't start until then."));
}

// busctl's answer to a yes or no question.
std::optional<bool> answer(const Sections &s, const char *section)
{
    const QString line = s.value(QString::fromLatin1(section)).value(0);
    const QJsonArray data = QJsonDocument::fromJson(line.toUtf8()).object().value(QStringLiteral("data")).toArray();
    if (data.isEmpty() || !data.first().isBool())
        return std::nullopt;
    return data.first().toBool();
}

void readSound(const Sections &s, Look &look)
{
    if (nothing(s, "services")) {
        look.facts.append(QStringLiteral("Sound here isn't run by PipeWire, which is what these repairs know."));
        return;
    }
    const QStringList units = s.value(QStringLiteral("services"));
    // Started by its socket when first used, so quiet isn't broken; one that
    // failed is.
    const bool stopped = std::any_of(units.cbegin(), units.cend(), [](const QString &unit) {
        return unit.endsWith(QLatin1String(" failed"))
            || (!unit.endsWith(QLatin1String(" active")) && !unit.startsWith(QLatin1String("pipewire")));
    });
    if (stopped)
        problem(look, QStringLiteral("sound-stopped"), QStringLiteral("Part of the sound system isn't running."));
    QStringList outputs = s.value(QStringLiteral("outputs"));
    outputs.removeAll(QStringLiteral("auto_null"));
    if (outputs.isEmpty() && driversGone(s))
        needsRestart(look);
    else if (nothing(s, "hardware") && outputs.isEmpty())
        look.facts.append(QStringLiteral("The computer sees no speakers or sound chip of its own."));
    else if (outputs.isEmpty() && !stopped)
        problem(look, QStringLiteral("no-output"), QStringLiteral("There is a sound chip, but nothing to play through."));
    const QString volume = s.value(QStringLiteral("volume")).value(0);
    bool number = false;
    const double level = volume.section(QLatin1Char(' '), 1, 1).toDouble(&number);
    const bool muted = volume.contains(QLatin1String("MUTED"));
    if (!outputs.isEmpty() && muted)
        problem(look, QStringLiteral("muted"), QStringLiteral("Sound is muted."));
    else if (!outputs.isEmpty() && number && level < 0.05)
        problem(look, QStringLiteral("quiet"), QStringLiteral("The volume is all the way down."));
    if (!outputs.isEmpty() && s.value(QStringLiteral("chosen")).value(0).contains(QLatin1String("hdmi"), Qt::CaseInsensitive))
        look.facts.append(QStringLiteral("Sound is going to a screen or TV, not to the computer's own speakers."));
    if (number && !outputs.isEmpty())
        saw(look, "volume", QStringLiteral("Volume"),
            QStringLiteral("%1 %2 per cent").arg(muted ? QStringLiteral("Muted, at") : QStringLiteral("At")).arg(qRound(level * 100)),
            muted || level < 0.05 ? "warn" : "good");
    const QString chosen = s.value(QStringLiteral("chosen")).value(0);
    const auto through = [&chosen](const char *word) { return chosen.contains(QLatin1String(word), Qt::CaseInsensitive); };
    saw(look, "output", QStringLiteral("Plays through"),
        outputs.isEmpty()       ? QStringLiteral("Nothing")
        : through("hdmi")       ? QStringLiteral("A screen or TV")
        : through("bluez")      ? QStringLiteral("Something on Bluetooth")
        : through("usb")        ? QStringLiteral("Something on USB")
        : through("alsa_output.pci") ? QStringLiteral("The computer's own speakers")
                                : QStringLiteral("%1 to choose from").arg(outputs.size()),
        outputs.isEmpty() ? "bad" : "good");
    saw(look, "system", QStringLiteral("Sound system"),
        stopped ? QStringLiteral("Part of PipeWire has stopped") : QStringLiteral("PipeWire is running"), stopped ? "bad" : "good");
    if (!outputs.isEmpty() && (muted || (number && level < 0.33)))
        offer(look, "sound-on");
    offer(look, "sound-restart");
    offer(look, "sound-fresh");
}

void readNetwork(const Sections &s, Look &look)
{
    if (says(s, "service", "none") || says(s, "service", "another")) {
        look.facts.append(QStringLiteral("NetworkManager doesn't run the network here, which is what these repairs know."));
        return;
    }
    const bool stopped = !says(s, "service", "active");
    if (stopped)
        problem(look, QStringLiteral("network-stopped"), QStringLiteral("The service that connects to networks isn't running."));
    if (says(s, "radio", "switch")) {
        problem(look, QStringLiteral("wifi-switch"), QStringLiteral("Wi-Fi is turned off by a switch or key on the computer itself."),
                QStringLiteral("Turn it on there: look for a switch on the side, or a key with an antenna or an airplane."));
        return;
    }
    const QStringList state = s.value(QStringLiteral("state")).value(0).split(QLatin1Char(':'));
    const bool off = says(s, "radio", "off") || state.value(3) == QLatin1String("disabled");
    const bool adapter = !nothing(s, "adapters");
    const bool card = !nothing(s, "cards");
    saw(look, "service", QStringLiteral("Connection service"),
        stopped ? QStringLiteral("NetworkManager isn't running") : QStringLiteral("NetworkManager is running"), stopped ? "bad" : "good");
    if (adapter || card)
        saw(look, "adapter", QStringLiteral("Wi-Fi adapter"),
            off       ? QStringLiteral("Turned off")
            : adapter ? QStringLiteral("Found, and its driver is loaded")
                      : QStringLiteral("In the computer, but not answering"),
            off ? "warn" : adapter ? "good" : "bad");
    if (!stopped)
        saw(look, "internet", QStringLiteral("Internet"),
            state.value(1) == QLatin1String("full")     ? QStringLiteral("Connected")
            : state.value(1) == QLatin1String("portal") ? QStringLiteral("Waits for the network's own page")
                                                        : QStringLiteral("Not reached"),
            state.value(1) == QLatin1String("full") ? "good" : "warn");
    if (off && (adapter || card))
        problem(look, QStringLiteral("wifi-off"), QStringLiteral("Wi-Fi is turned off."));
    if (!stopped && state.value(2) == QLatin1String("disabled"))
        problem(look, QStringLiteral("network-off"), QStringLiteral("All networking is turned off."));
    if (!adapter && driversGone(s))
        needsRestart(look);
    else if (!adapter && card)
        problem(look, QStringLiteral("wifi-lost"), QStringLiteral("The Wi-Fi adapter is there, but it has stopped answering."));
    else if (!adapter)
        look.facts.append(QStringLiteral("No Wi-Fi adapter shows on this computer."));
    const QStringList devices = s.value(QStringLiteral("devices"));
    const bool connected = std::any_of(devices.cbegin(), devices.cend(), [](const QString &device) {
        return device == QLatin1String("wifi:connected") || device == QLatin1String("ethernet:connected");
    });
    if (!stopped && state.size() == 4 && !connected && !off)
        problem(look, QStringLiteral("not-connected"), QStringLiteral("The computer isn't connected to a network."));
    else if (connected && state.value(1) == QLatin1String("portal"))
        problem(look, QStringLiteral("network-sign-in"), QStringLiteral("This network wants you to sign in on its own page."),
                QStringLiteral("Open any web page, and the network's page should show."));
    else if (connected && (state.value(1) == QLatin1String("none") || state.value(1) == QLatin1String("limited")))
        problem(look, QStringLiteral("no-internet"), QStringLiteral("The computer is connected, but the internet doesn't answer."),
                QStringLiteral("If other devices have the same trouble, restart the router."));
    offer(look, "wifi-reset");
    if (!driversGone(s) && (adapter || card))
        offer(look, "wifi-driver");
}

void readBluetooth(const Sections &s, Look &look)
{
    if (says(s, "service", "none")) {
        look.facts.append(QStringLiteral("Bluetooth isn't installed on this computer."));
        return;
    }
    if (says(s, "radio", "switch")) {
        problem(look, QStringLiteral("bluetooth-switch"),
                QStringLiteral("Bluetooth is turned off by a switch or key on the computer itself."),
                QStringLiteral("Turn it on there: look for a switch on the side, or a key with an airplane."));
        return;
    }
    const bool stopped = !says(s, "service", "active");
    const bool adapter = !nothing(s, "adapters");
    if (!adapter && driversGone(s)) {
        needsRestart(look);
        return;
    }
    if (!adapter && nothing(s, "driver")) {
        look.facts.append(QStringLiteral("No Bluetooth adapter shows on this computer."));
        return;
    }
    if (stopped)
        problem(look, QStringLiteral("bluetooth-stopped"), QStringLiteral("The Bluetooth service isn't running."));
    if (!adapter)
        problem(look, QStringLiteral("bluetooth-lost"), QStringLiteral("The Bluetooth adapter has stopped answering."),
                QStringLiteral("If starting it again doesn't help, turn the computer all the way off, wait ten seconds and turn it on: "
                               "a restart isn't enough for some adapters."));
    else if (!stopped && !says(s, "powered", "yes"))
        problem(look, QStringLiteral("bluetooth-off"), QStringLiteral("Bluetooth is turned off."));
    if (says(s, "starts", "disabled"))
        look.facts.append(QStringLiteral("Bluetooth isn't set to start with the computer, so it will be off after a restart."));
    saw(look, "bluetooth", QStringLiteral("Bluetooth"),
        stopped                      ? QStringLiteral("Its service isn't running")
        : says(s, "powered", "yes") ? QStringLiteral("On")
                                     : QStringLiteral("Off"),
        stopped ? "bad" : says(s, "powered", "yes") ? "good" : "warn");
    saw(look, "adapter", QStringLiteral("Adapter"), adapter ? QStringLiteral("Found, and it answers") : QStringLiteral("In the computer, but not answering"),
        adapter ? "good" : "bad");
    offer(look, "bluetooth-reset");
}

void readPrinting(const Sections &s, Look &look)
{
    if (says(s, "service", "none")) {
        look.facts.append(QStringLiteral("Printing isn't installed on this computer."));
        return;
    }
    if (!says(s, "service", "active"))
        problem(look, QStringLiteral("printing-stopped"), QStringLiteral("The print service isn't running."));
    else if (nothing(s, "printers"))
        look.facts.append(QStringLiteral("No printer is added to this computer."));
    // A printer's name is whatever was typed when it was added, and these words
    // may be read aloud or handed on: only one that is plainly a name is said.
    static const QRegularExpression name(QStringLiteral("\\A[A-Za-z0-9._-]{1,48}\\z"));
    for (const QString &printer : s.value(QStringLiteral("stopped"))) {
        const bool plain = name.match(printer).hasMatch();
        problem(look, QStringLiteral("printer-stopped:") + (plain ? printer : QString::number(qHash(printer, 0), 16)),
                QStringLiteral("%1 was stopped after something went wrong, and it stays stopped until it's told to go on.")
                    .arg(plain ? QStringLiteral("The printer “%1”").arg(printer) : QStringLiteral("A printer")),
                QStringLiteral("Check that the printer is on, has paper and is connected."));
    }
    const int waiting = s.value(QStringLiteral("waiting")).value(0).toInt();
    const QStringList stoppedOnes = s.value(QStringLiteral("stopped"));
    saw(look, "service", QStringLiteral("Print service"),
        says(s, "service", "active") ? QStringLiteral("CUPS is running") : QStringLiteral("CUPS isn't running"),
        says(s, "service", "active") ? "good" : "bad");
    if (!nothing(s, "printers"))
        saw(look, "printer", QStringLiteral("Printers"),
            stoppedOnes.isEmpty() ? QStringLiteral("%1 added, none stopped").arg(s.value(QStringLiteral("printers")).size())
                                  : QStringLiteral("%1 of %2 stopped after an error").arg(stoppedOnes.size()).arg(s.value(QStringLiteral("printers")).size()),
            stoppedOnes.isEmpty() ? "good" : "bad");
    if (says(s, "service", "active"))
        saw(look, "waiting", QStringLiteral("Waiting to print"),
            waiting == 0 ? QStringLiteral("Nothing") : waiting == 1 ? QStringLiteral("One thing") : QStringLiteral("%1 things").arg(waiting),
            waiting > 0 ? "warn" : "good");
    if (waiting > 0)
        problem(look, QStringLiteral("jobs-waiting"),
                waiting == 1 ? QStringLiteral("One thing is waiting to print.") : QStringLiteral("%1 things are waiting to print.").arg(waiting));
    offer(look, "printing-restart");
    if (waiting > 0)
        offer(look, "printing-clear");
}

QJsonObject outputMode(const QJsonObject &output, const QString &id)
{
    for (const QJsonValue &mode : output.value(QStringLiteral("modes")).toArray()) {
        if (mode.toObject().value(QStringLiteral("id")).toString() == id)
            return mode.toObject();
    }
    return {};
}

// The mode a screen says is its own; the largest where it says none.
QString bestMode(const QJsonObject &output)
{
    for (const QJsonValue &id : output.value(QStringLiteral("preferredModes")).toArray()) {
        if (!outputMode(output, id.toString()).isEmpty())
            return id.toString();
    }
    QString best;
    double most = 0;
    for (const QJsonValue &value : output.value(QStringLiteral("modes")).toArray()) {
        const QJsonObject size = value.toObject().value(QStringLiteral("size")).toObject();
        const double worth = size.value(QStringLiteral("width")).toDouble() * size.value(QStringLiteral("height")).toDouble() * 1000
            + value.toObject().value(QStringLiteral("refreshRate")).toDouble();
        if (worth > most) {
            most = worth;
            best = value.toObject().value(QStringLiteral("id")).toString();
        }
    }
    return best;
}

bool builtIn(const QJsonObject &output)
{
    const QString name = output.value(QStringLiteral("name")).toString();
    return name.startsWith(QLatin1String("eDP")) || name.startsWith(QLatin1String("LVDS")) || name.startsWith(QLatin1String("DSI"));
}

// The screens there to be used, from the left, those on before those off; a
// built-in one under a closed lid is off on purpose.
QList<QJsonObject> usable(const Look &look)
{
    QList<QJsonObject> screens;
    for (const QJsonValue &value : look.screens) {
        const QJsonObject output = value.toObject();
        if (output.value(QStringLiteral("connected")).toBool() && !(look.lidClosed && builtIn(output)))
            screens.append(output);
    }
    std::stable_sort(screens.begin(), screens.end(), [](const QJsonObject &a, const QJsonObject &b) {
        const bool onA = a.value(QStringLiteral("enabled")).toBool(true);
        const bool onB = b.value(QStringLiteral("enabled")).toBool(true);
        if (onA != onB)
            return onA;
        return a.value(QStringLiteral("pos")).toObject().value(QStringLiteral("x")).toInt()
            < b.value(QStringLiteral("pos")).toObject().value(QStringLiteral("x")).toInt();
    });
    return screens;
}

void readScreens(const Sections &s, Look &look)
{
    const QJsonDocument layout = QJsonDocument::fromJson(s.value(QStringLiteral("layout")).join(QString()).toUtf8());
    look.screens = layout.object().value(QStringLiteral("outputs")).toArray();
    look.lidClosed = says(s, "lid", "closed");
    // No screen in the answer means KDE's own tool didn't answer.
    if (look.screens.isEmpty()) {
        look.whole = false;
        return;
    }
    const QList<QJsonObject> screens = usable(look);
    int on = 0;
    for (const QJsonObject &output : screens) {
        const QString name = output.value(QStringLiteral("name")).toString();
        if (!output.value(QStringLiteral("enabled")).toBool(true)) {
            problem(look, QStringLiteral("off:") + name, QStringLiteral("The screen on %1 is connected but turned off.").arg(name));
            saw(look, "screen", builtIn(output) ? QStringLiteral("Built-in screen") : QStringLiteral("Screen on %1").arg(name),
                QStringLiteral("Connected, turned off"), "warn");
            continue;
        }
        ++on;
        const QString best = bestMode(output);
        const QJsonObject now = outputMode(output, output.value(QStringLiteral("currentModeId")).toString()).value(QStringLiteral("size")).toObject();
        const QJsonObject own = outputMode(output, best).value(QStringLiteral("size")).toObject();
        saw(look, "screen", builtIn(output) ? QStringLiteral("Built-in screen") : QStringLiteral("Screen on %1").arg(name),
            now.isEmpty() ? QStringLiteral("On")
                          : QStringLiteral("On, %1 by %2").arg(now.value(QStringLiteral("width")).toInt()).arg(now.value(QStringLiteral("height")).toInt()),
            !now.isEmpty() && !own.isEmpty() && now != own ? "warn" : "good");
        if (!now.isEmpty() && !own.isEmpty() && now != own)
            problem(look, QStringLiteral("size:") + name, QStringLiteral("The screen on %1 isn't at its own best size.").arg(name));
    }
    look.facts.append(screens.size() == 1 ? QStringLiteral("One screen is connected.")
                                          : QStringLiteral("%1 screens are connected, %2 of them on.").arg(screens.size()).arg(on));
    if (screens.size() < 2)
        look.facts.append(QStringLiteral("A screen that doesn't show here isn't being seen at all: that is its cable, dock or power."));
    if (on < screens.size())
        offer(look, "screens-on");
    if (!screens.isEmpty())
        offer(look, "screens-reset");
}

void readDesktop(const Sections &s, Look &look)
{
    const bool stuck = !says(s, "shell", "active") || !says(s, "answers", "yes");
    if (nothing(s, "shell"))
        look.facts.append(QStringLiteral("The desktop here isn't started in a way these repairs can start again."));
    else if (stuck)
        problem(look, QStringLiteral("desktop-stuck"), QStringLiteral("The panels and desktop have stopped answering."));
    if (!nothing(s, "shell") && !says(s, "windows", "yes"))
        problem(look, QStringLiteral("windows-stuck"), QStringLiteral("What draws the windows isn't answering."),
                QStringLiteral("Save your work, then sign out and in. Starting it again would close every app."));
    if (!says(s, "portalanswers", "yes") || std::any_of(s.value(QStringLiteral("portal")).cbegin(), s.value(QStringLiteral("portal")).cend(),
                                                        [](const QString &unit) { return unit.endsWith(QLatin1String(" failed")); }))
        problem(look, QStringLiteral("portal-stuck"),
                QStringLiteral("What opens files and shares the screen for apps has stopped answering."));
    const bool drawing = !nothing(s, "drawing");
    if (drawing)
        look.facts.append(QStringLiteral("The way windows are drawn was chosen by hand (%1), which can leave the desktop empty or odd.")
                              .arg(s.value(QStringLiteral("drawing")).first().left(20)));
    if (!nothing(s, "shell")) {
        saw(look, "shell", QStringLiteral("Panels and desktop"), stuck ? QStringLiteral("Plasma has stopped answering") : QStringLiteral("Plasma is running"),
            stuck ? "bad" : "good");
        const bool windows = says(s, "windows", "yes");
        saw(look, "windows", QStringLiteral("Windows"),
            !windows  ? QStringLiteral("KWin isn't answering")
            : drawing ? QStringLiteral("Drawn a way chosen by hand")
                      : QStringLiteral("KWin draws them as usual"),
            !windows ? "bad" : drawing ? "warn" : "good");
    }
    if (!nothing(s, "portal")) {
        const bool answers = look.problemIds().contains(QStringLiteral("portal-stuck"));
        saw(look, "portal", QStringLiteral("File windows"), answers ? QStringLiteral("Open and Save don't answer") : QStringLiteral("Open and Save answer"),
            answers ? "bad" : "good");
    }
    if (!nothing(s, "shell")) {
        offer(look, "desktop-restart");
        offer(look, "desktop-caches");
        if (drawing)
            offer(look, "desktop-drawing");
        if (!says(s, "shuffle", "on"))
            offer(look, "desktop-fresh");
    }
    if (!nothing(s, "portal"))
        offer(look, "portal-restart");
}

void readFiles(const Sections &s, Look &look)
{
    const QString index = s.value(QStringLiteral("index")).join(QLatin1Char(' '));
    if (index.isEmpty()) {
        look.facts.append(QStringLiteral("KDE's file search isn't on this computer."));
        return;
    }
    if (index.contains(QLatin1String("disabled"))) {
        problem(look, QStringLiteral("index-off"), QStringLiteral("File search is turned off."),
                QStringLiteral("Turn it on in System Settings, under Search."));
        return;
    }
    if (index.contains(QLatin1String("could not be opened")))
        problem(look, QStringLiteral("index-broken"), QStringLiteral("The list file search reads can't be opened."));
    else if (index.contains(QLatin1String("not running")))
        problem(look, QStringLiteral("index-stopped"), QStringLiteral("File search isn't keeping up with your files: it has stopped."));
    const QStringList wrong = look.problemIds();
    saw(look, "index", QStringLiteral("The list file search reads"),
        wrong.isEmpty() ? QStringLiteral("Can be read") : wrong.contains(QStringLiteral("index-broken")) ? QStringLiteral("Damaged") : QStringLiteral("Has stopped"),
        wrong.isEmpty() ? "good" : "bad");
    saw(look, "files", QStringLiteral("Your files"), QStringLiteral("Not touched by this"), "good");
    offer(look, "file-index");
}

void readCards(const Sections &s, Look &look)
{
    if (!says(s, "shuffle", "on")) {
        look.facts.append(QStringLiteral("Shuffle isn't turned on for this person."));
        return;
    }
    const std::optional<bool> loaded = answer(s, "loaded");
    const std::optional<bool> supported = answer(s, "supported");
    if (!loaded) {
        look.whole = false;
        return;
    }
    saw(look, "cards", QStringLiteral("Cards"), *loaded ? QStringLiteral("On") : QStringLiteral("Off"), *loaded ? "good" : "warn");
    if (supported.has_value())
        saw(look, "fit", QStringLiteral("Made for this desktop"), *supported ? QStringLiteral("Yes") : QStringLiteral("No, they wait for an update"),
            *supported ? "good" : "warn");
    if (*loaded)
        return;
    if (supported.has_value() && !*supported) {
        problem(look, QStringLiteral("cards-wait"),
                QStringLiteral("The cards are off: this version of the desktop is newer or older than the one they were made for."),
                QStringLiteral("Update the computer, then sign out and in. They come back by themselves once both match."));
        return;
    }
    problem(look, QStringLiteral("cards-off"), QStringLiteral("Shuffle's cards are off."),
            QStringLiteral("If turning them on doesn't help, update the computer, then sign out and in."));
    if (supported.has_value())
        offer(look, "cards-on");
}

// The first server of each list, as split-rock-admin servers-look asked it.
// One that is silent or behind is only a fault where another is well: with
// none, it is more likely the way there.
void readServers(const Sections &s, Look &look)
{
    QSet<QString> well, told;
    QList<QStringList> first;
    for (const QString &line : s.value(QStringLiteral("servers"))) {
        const QStringList words = line.split(QLatin1Char('\t'));
        if (words.size() != 5)
            continue;
        if (words.at(2) == QLatin1String("1"))
            first.append(words);
        if (words.at(3) == QLatin1String("good"))
            well.insert(words.at(0));
    }
    if (first.isEmpty())
        return;
    if (well.isEmpty()) {
        problem(look, QStringLiteral("servers-none"), QStringLiteral("None of the servers updates come from answers."),
                QStringLiteral("Check that the internet works, then look again."));
        saw(look, "servers", QStringLiteral("Download servers"), QStringLiteral("None answers"), "bad");
        return;
    }
    bool better = false;
    for (const QStringList &words : std::as_const(first)) {
        const QString host = words.at(1).left(80);
        const bool old = words.at(3) == QLatin1String("old");
        if (words.at(3) == QLatin1String("good"))
            continue;
        const bool another = well.contains(words.at(0));
        better = better || another;
        if (std::exchange(told, told + QSet<QString>{host}).contains(host))
            continue;
        if (!another) {
            look.facts.append(QStringLiteral("%1, which some parts come from, doesn't answer now.").arg(host));
            continue;
        }
        problem(look, QStringLiteral("server-%1:%2").arg(words.at(3), host),
                old ? QStringLiteral("%1, the server updates come from first, is %2 days behind.").arg(host, words.at(4))
                    : QStringLiteral("%1, the server updates come from first, doesn't answer.").arg(host));
        saw(look, "servers", QStringLiteral("Download server"),
            old ? QStringLiteral("%1 is %2 days behind").arg(host, words.at(4)) : QStringLiteral("%1 doesn't answer").arg(host), old ? "warn" : "bad");
    }
    if (better)
        offer(look, "servers-first");
    else
        saw(look, "servers", QStringLiteral("Download servers"), QStringLiteral("They answer"), "good");
}

void readUpdates(const Sections &s, Look &look)
{
    if (says(s, "before", "yes"))
        problem(look, QStringLiteral("clock-wrong"),
                QStringLiteral("The clock is set to a time in the past, which makes every update look unsafe."));
    if (says(s, "lock", "yes"))
        problem(look, QStringLiteral("lock"), QStringLiteral("An update is running, or one was cut off."),
                QStringLiteral("Open Update: it can tell which, and put right one that was cut off."));
    if (says(s, "clock", "NTP=no")) {
        problem(look, QStringLiteral("clock-by-hand"), QStringLiteral("The clock doesn't set itself."));
        offer(look, "clock-on");
    }
    const bool wrong = says(s, "before", "yes");
    const bool byHand = says(s, "clock", "NTP=no");
    saw(look, "clock", QStringLiteral("Clock"),
        wrong    ? QStringLiteral("Set to a time in the past")
        : byHand ? QStringLiteral("Doesn't set itself")
                 : QStringLiteral("Sets itself"),
        wrong ? "bad" : byHand ? "warn" : "good");
    saw(look, "lock", QStringLiteral("Updates"),
        says(s, "lock", "yes") ? QStringLiteral("One is running, or was cut off") : QStringLiteral("None is running or cut off"),
        says(s, "lock", "yes") ? "warn" : "good");
    readServers(s, look);
    offer(look, "package-keys");
}

void readApps(const Sections &s, Look &look)
{
    const qsizetype own = s.value(QStringLiteral("user")).size();
    const qsizetype all = s.value(QStringLiteral("system")).size();
    look.facts.append(own + all == 0 ? QStringLiteral("No Flathub apps are installed.")
                                     : QStringLiteral("Flathub apps installed: %1.").arg(own + all));
    if (own > 0)
        saw(look, "own", QStringLiteral("Installed for you"), own == 1 ? QStringLiteral("1 app") : QStringLiteral("%1 apps").arg(own), "good");
    if (all > 0)
        saw(look, "all", QStringLiteral("Installed for everyone"), all == 1 ? QStringLiteral("1 app") : QStringLiteral("%1 apps").arg(all), "good");
    if (own > 0)
        offer(look, "apps-mend");
    if (all > 0)
        offer(look, "apps-mend-all");
}

void readStarts(const Sections &s, Look &look)
{
    if (says(s, "busy", "yes")) {
        look.facts.append(QStringLiteral("An update is running, so this can't be told now. Look again once it is done."));
        return;
    }
    for (const QString &line : s.value(QStringLiteral("gone"))) {
        const QStringList words = line.split(QLatin1Char('\t'));
        if (words.size() < 3 || !isEntry(words.first()) || words.at(1).isEmpty())
            continue;
        // What the entry calls itself is anyone's words, so it is quoted.
        // "GPU Screen Recorder UI Service" is a program to whoever reads it.
        static const QRegularExpression kind(QStringLiteral("(?:\\.|\\s+)service$"), QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression quotes(QStringLiteral("[\"\u201c\u201d\u00ab\u00bb]"));
        QString name = words.at(2).simplified().remove(kind).remove(quotes).left(60);
        if (name.isEmpty())
            name = spoken(words.first());
        problem(look, QStringLiteral("gone:") + words.first(),
                QStringLiteral("\u201c%1\u201d is gone, but is still set to start when you sign in.").arg(name));
        saw(look, "gone", name, QStringLiteral("%1 isn't here any more").arg(words.at(1).left(120)), "bad");
        offer(look, "start-off", {words.first()});
    }
    const int own = s.value(QStringLiteral("own")).value(0).trimmed().toInt();
    if (look.problems.isEmpty())
        look.facts.append(own == 0 ? QStringLiteral("You have set nothing of your own to start at sign-in.")
                                   : QStringLiteral("Everything you set to start at sign-in is still here."));
}

QString sentences(const QList<Repairs::Problem> &problems, bool advice)
{
    QStringList words;
    for (const Repairs::Problem &p : problems) {
        words.append(p.words);
        if (advice && !p.advice.isEmpty())
            words.append(p.advice);
    }
    return words.join(QLatin1Char(' '));
}

int numberAfter(const QString &output, const char *mark)
{
    const QRegularExpression line(QStringLiteral("^%1=([0-9]{1,9})$").arg(QLatin1String(mark)), QRegularExpression::MultilineOption);
    const QRegularExpressionMatch m = line.match(output);
    return m.hasMatch() ? m.captured(1).toInt() : -1;
}

} // namespace

const QList<Repairs::Repair> &Repairs::all()
{
    static const QList<Repair> repairs{
        undone(repair("sound-on", "sound", "Turn the sound up", "Takes sound off mute, and turns it up to where it can be heard."),
               "Undo puts the volume back where it was."),
        repair("sound-restart", "sound", "Start sound again",
               "Starts the sound system again. Sound stops for a few seconds, and an app that was playing may need to be played again."),
        undone(repair("sound-fresh", "sound", "Start sound afresh",
                      "Sets aside what sound remembers, such as volumes and which speakers to use, and starts it again. You choose "
                      "your speakers and volumes once more."),
               "Undo brings back what it remembered."),

        lasting(system(repair("wifi-reset", "network", "Start Wi-Fi again",
                              "Turns networking and Wi-Fi on and starts the service that connects them again. The connection drops for "
                              "a few seconds and comes back by itself."),
                       25),
                "It leaves Wi-Fi on; your saved networks and passwords stay as they are."),
        system(repair("wifi-driver", "network", "Load the Wi-Fi driver again",
                      "Stops the Wi-Fi adapter and starts it from nothing, as after a sleep it didn't wake from. The connection drops "
                      "for up to half a minute."),
               30),

        lasting(system(repair("bluetooth-reset", "bluetooth", "Start Bluetooth again",
                              "Turns Bluetooth on and starts it again. Headphones, mice and keyboards that use it drop for a few seconds."),
                       12),
                "It leaves Bluetooth on; the devices you paired stay paired."),

        oneWay(system(repair("printing-restart", "printing", "Start printing again",
                              "Starts the print service again and lets every stopped printer go on. What was waiting prints.")),
                "What it prints can't be taken back."),
        oneWay(system(repair("printing-clear", "printing", "Throw away what is waiting to print",
                              "Throws away everything waiting to print, for everyone on this computer, and starts printing again.")),
                "This can't be undone: print them again from the app."),

        undone(repair("screens-on", "screens", "Turn every connected screen on",
                      "Turns on each screen that is connected but off, at its own best size, beside the others. Screens that are on stay "
                      "as they are."),
               "Undo puts the screens back as they were."),
        undone(repair("screens-reset", "screens", "Lay the screens out afresh",
                      "Turns every connected screen on, upright, at its own best size, one beside the other. They go dark for a moment."),
               "Undo puts the screens back as they were."),

        repair("desktop-restart", "desktop", "Start the desktop again",
               "Starts the panels, menu and desktop again. They disappear for a few seconds. Your apps and windows stay open."),
        repair("desktop-caches", "desktop", "Clear what the desktop keeps ready",
               "Throws away the icons, menus and pictures the desktop keeps ready, which it makes again, and starts the panels again. "
               "Your apps and windows stay open."),
        undone(repair("desktop-drawing", "desktop", "Draw the desktop the usual way",
                      "Puts the way windows and panels are drawn back to automatic, and starts the panels again. Apps change once they "
                      "are opened again."),
               "Undo puts your choice back."),
        undone(repair("desktop-fresh", "desktop", "Start with new panels",
                      "Sets aside your panels, widgets and wallpaper choice, and starts with the ones a new desktop has. Your files and "
                      "apps aren't touched."),
               "Undo brings your panels and widgets back."),
        repair("portal-restart", "desktop", "Start file windows and screen sharing again",
               "Starts again what shows Open and Save windows and shares the screen for apps. A call that is sharing the screen stops "
               "sharing."),

        oneWay(repair("file-index", "files", "Make the file search index again",
                       "Throws away the index file search reads and makes a new one, which can take a while in the background. Your files "
                       "aren't touched."),
                "The old index can't be brought back; the new one replaces it."),

        undone(repair("cards-on", "cards", "Turn Shuffle's cards on", "Turns the cards on in the running desktop."),
               "Undo puts the switch back as it was."),

        undone(system(repair("clock-on", "updates", "Let the clock set itself", "Sets the clock from the internet, and keeps it right."), 0),
               "Undo stops it setting itself."),
        undone(system(repair("servers-first", "updates", "Use the servers that answer",
                             "Puts the servers that don't answer, or are days behind, last in the lists updates come from. None is added "
                             "and none taken away."),
                      0),
               "Undo puts the lists back in their order."),
        part(repair("package-keys", "updates", "Renew the keys that show updates are genuine",
                    "Reads in again the keys that came with the system and fetches newer ones. Every update is still checked; nothing is "
                    "let through."),
             0),
        part(repair("package-back", "part", "Take %1 back to version %2",
                    "Puts back an earlier version of this one part, and those made together with it, from the copies this computer kept. "
                    "The next update brings the newer one again."),
             2),
        part(repair("package-again", "part", "Put %1 in again",
                    "Puts in this one part again at the version it has, for when its files were damaged. Its settings stay."),
             1),

        undone(named(repair("app-clean", "part", "Open %1 with clean settings",
                            "Sets aside what it keeps for itself, so it opens as if it were new. In a browser or a messaging app that can be "
                            "bookmarks, history, saved passwords and messages too. Close it first. Files you saved aren't touched.")),
               "Undo brings all of it back as it was."),

        lasting(repair("apps-mend", "apps", "Mend your Flathub apps",
                       "Checks every file of the Flathub apps installed for you, and fetches again any that is damaged. It can take a "
                       "few minutes."),
                "Only damaged files are replaced, so there is nothing to put back."),
        lasting(system(repair("apps-mend-all", "apps", "Mend the Flathub apps",
                              "Checks every file of the Flathub apps installed for everyone, and fetches again any that is damaged. It "
                              "can take a few minutes.")),
                "Only damaged files are replaced, so there is nothing to put back."),

        undone(named(repair("start-off", "starts", "Stop starting %1",
                               "Turns off this one entry, so it isn't tried at each sign-in, and clears the error it left. The entry itself "
                               "is kept.")),
               "Undo sets it to start again."),
    };
    return repairs;
}

const Repairs::Repair *Repairs::find(const QString &id)
{
    const QList<Repair> &repairs = all();
    const auto it = std::find_if(repairs.cbegin(), repairs.cend(), [&id](const Repair &r) { return r.id == id; });
    return it == repairs.cend() ? nullptr : &*it;
}

QStringList Repairs::areas()
{
    return {QStringLiteral("sound"),   QStringLiteral("network"), QStringLiteral("bluetooth"), QStringLiteral("printing"),
            QStringLiteral("screens"), QStringLiteral("desktop"), QStringLiteral("files"),     QStringLiteral("cards"),
            QStringLiteral("updates"), QStringLiteral("apps"),    QStringLiteral("starts"),
            QStringLiteral("part")};
}

bool Repairs::Look::offered(const QString &repair, const QStringList &names) const
{
    return std::any_of(offers.cbegin(), offers.cend(), [&](const Offer &o) { return o.repair == repair && o.names == names; });
}

QStringList Repairs::Look::problemIds() const
{
    QStringList ids;
    for (const Problem &p : problems)
        ids.append(p.id);
    return ids;
}

Repairs::Repairs(QObject *parent)
    : Chore(parent)
    , m_mend{QStringLiteral(SPLIT_ROCK_MEND)}
    , m_runner(new ChangeRunner(ChangeRunner::defaultStore(), this))
{
    // Mending apps reads all of them.
    m_runner->setTimeLimit(20 * 60 * 1000);
}

bool Repairs::busy() const
{
    return m_job.has_value() || m_looking || m_puttingBack || Chore::busy();
}

Repairs::Look Repairs::read(const QString &area, const QString &output)
{
    static const QMap<QString, void (*)(const Sections &, Look &)> readers{
        {QStringLiteral("sound"), readSound},       {QStringLiteral("network"), readNetwork}, {QStringLiteral("bluetooth"), readBluetooth},
        {QStringLiteral("printing"), readPrinting}, {QStringLiteral("screens"), readScreens}, {QStringLiteral("desktop"), readDesktop},
        {QStringLiteral("files"), readFiles},       {QStringLiteral("cards"), readCards},     {QStringLiteral("updates"), readUpdates},
        {QStringLiteral("apps"), readApps},         {QStringLiteral("starts"), readStarts},
    };
    Look look;
    look.area = area;
    const Sections found = sections(output);
    look.whole = found.contains(QStringLiteral("end")) && readers.contains(area);
    if (look.whole)
        readers.value(area)(found, look);
    return look;
}

Repairs::Look Repairs::readPart(const QString &package, const QString &output)
{
    Look look;
    look.area = QStringLiteral("part");
    const Sections found = sections(output);
    look.whole = found.contains(QStringLiteral("end")) && isPackage(package);
    if (!look.whole)
        return look;
    look.version = found.value(QStringLiteral("now")).value(0);
    if (look.version.isEmpty()) {
        look.facts.append(QStringLiteral("%1 isn't installed on this computer.").arg(package));
        return look;
    }
    look.facts.append(QStringLiteral("%1 is at version %2.").arg(package, look.version));
    saw(look, "version", QStringLiteral("The version here"), look.version, "none");
    offer(look, "package-again", {package});
    const QStringList kept = found.value(QStringLiteral("settings"));
    if (!kept.isEmpty()) {
        QStringList names;
        for (const QString &line : kept.mid(0, 3))
            names.append(line.section(QLatin1Char(' '), 1).left(60));
        saw(look, "settings", QStringLiteral("Its settings"), names.join(QStringLiteral(", ")) + (kept.size() > 3 ? QStringLiteral(" and more") : QString()), "none");
        offer(look, "app-clean", {package});
        look.open = says(found, "open", "yes");
        if (look.open)
            look.facts.append(QStringLiteral("It is open now. Close it before its settings are set aside."));
    }
    if (says(found, "whole", "yes")) {
        look.facts.append(QStringLiteral("%1 only works together with the rest of the system, so it goes back with a restore point, not "
                                         "alone.").arg(package));
        return look;
    }
    const QStringList earlier = found.value(QStringLiteral("earlier"));
    if (earlier.isEmpty())
        look.facts.append(QStringLiteral("No earlier version of it is kept on this computer."));
    saw(look, "before", QStringLiteral("The version before"),
        earlier.isEmpty() ? QStringLiteral("None is kept here") : QStringLiteral("%1, kept here and signed").arg(earlier.first()),
        earlier.isEmpty() ? "none" : "good");
    for (const QString &version : earlier)
        offer(look, "package-back", {package, version});
    return look;
}

QList<Repairs::Changed> Repairs::readChanged(const QString &output)
{
    QList<Changed> changed;
    const Sections found = sections(output);
    if (!found.contains(QStringLiteral("end")))
        return changed;
    for (const QString &line : found.value(QStringLiteral("changed"))) {
        const QStringList words = line.split(QLatin1Char('\t'));
        if (words.size() == 4 && isPackage(words.first()))
            changed.append({words[0], words[1], words[2], words[3]});
    }
    return changed;
}

bool Repairs::lookChanged(const std::function<void(const QList<Changed> &)> &done)
{
    if (busy())
        return false;
    m_looking = true;
    run(asPersonJob(QStringLiteral("package-changed")), 60000,
        [this, done](int, const QString &output) {
            m_looking = false;
            done(readChanged(output));
        },
        {}, AtTimeLimit::WholeGroup);
    return true;
}

void Repairs::stopLooking()
{
    if (!onlyLooking())
        return;
    stopRunning(true);
    m_looking = false;
}

QStringList Repairs::screensOn(const Look &look, bool plain)
{
    QStringList settings;
    int right = 0;
    int priority = 0;
    const QList<QJsonObject> screens = usable(look);
    for (const QJsonObject &output : screens) {
        const bool on = output.value(QStringLiteral("enabled")).toBool(true);
        const QString own = QStringLiteral("output.%1.").arg(output.value(QStringLiteral("id")).toInt());
        const bool touch = plain || !on;
        const QString mode = touch ? bestMode(output) : output.value(QStringLiteral("currentModeId")).toString();
        const QJsonObject size = outputMode(output, mode).value(QStringLiteral("size")).toObject();
        const double scale = output.value(QStringLiteral("scale")).toDouble(1) > 0 ? output.value(QStringLiteral("scale")).toDouble(1) : 1;
        const int rotation = output.value(QStringLiteral("rotation")).toInt(1);
        // On its side, its height is how wide it is.
        const bool sideways = !touch && (rotation == 2 || rotation == 8);
        const int width = qRound(size.value(sideways ? QStringLiteral("height") : QStringLiteral("width")).toDouble() / scale);
        if (!touch) {
            const int x = output.value(QStringLiteral("pos")).toObject().value(QStringLiteral("x")).toInt();
            right = std::max(right, x + width);
            priority = std::max(priority, output.value(QStringLiteral("priority")).toInt());
            continue;
        }
        if (mode.isEmpty() || width <= 0)
            continue;
        settings << own + QStringLiteral("enable") << own + QStringLiteral("mode.") + mode
                 << own + QStringLiteral("rotation.none") << own + QStringLiteral("position.%1,0").arg(right)
                 << own + QStringLiteral("priority.%1").arg(++priority);
        if (output.value(QStringLiteral("replicationSource")).toInt() != 0)
            settings << own + QStringLiteral("mirror.none");
        right += width;
    }
    return settings;
}

QStringList Repairs::screensAsTheyAre(const Look &look)
{
    static const QMap<int, QString> rotations{{1, QStringLiteral("none")}, {2, QStringLiteral("left")},
                                              {4, QStringLiteral("inverted")}, {8, QStringLiteral("right")}};
    QStringList settings;
    for (const QJsonValue &value : look.screens) {
        const QJsonObject output = value.toObject();
        if (!output.value(QStringLiteral("connected")).toBool())
            continue;
        const QString own = QStringLiteral("output.%1.").arg(output.value(QStringLiteral("id")).toInt());
        if (!output.value(QStringLiteral("enabled")).toBool(true)) {
            settings << own + QStringLiteral("disable");
            continue;
        }
        const QJsonObject at = output.value(QStringLiteral("pos")).toObject();
        settings << own + QStringLiteral("enable")
                 << own + QStringLiteral("mode.") + output.value(QStringLiteral("currentModeId")).toString()
                 << own + QStringLiteral("scale.") + QString::number(output.value(QStringLiteral("scale")).toDouble(1), 'f', 4)
                 << own + QStringLiteral("position.%1,%2").arg(at.value(QStringLiteral("x")).toInt()).arg(at.value(QStringLiteral("y")).toInt())
                 << own + QStringLiteral("priority.%1").arg(output.value(QStringLiteral("priority")).toInt());
        const int rotation = output.value(QStringLiteral("rotation")).toInt(1);
        if (rotations.contains(rotation))
            settings << own + QStringLiteral("rotation.") + rotations.value(rotation);
        const int mirrors = output.value(QStringLiteral("replicationSource")).toInt();
        if (mirrors != 0)
            settings << own + QStringLiteral("mirror.%1").arg(mirrors);
    }
    return settings;
}

bool Repairs::onlyScreenSettings(const QStringList &settings)
{
    static const QRegularExpression one(QStringLiteral(
        "\\Aoutput\\.[0-9]+\\.(?:enable|disable|mode\\.[0-9A-Za-z@x_-]+|position\\.-?[0-9]+,-?[0-9]+|scale\\.[0-9]+(?:\\.[0-9]+)?"
        "|priority\\.[0-9]+|rotation\\.(?:none|left|right|inverted)|mirror\\.(?:none|[0-9]+))\\z"));
    return std::all_of(settings.cbegin(), settings.cend(), [](const QString &setting) { return one.match(setting).hasMatch(); });
}

Repairs::Look Repairs::only(const Look &look, const QString &repair, const QStringList &names)
{
    if (repair != QLatin1String("start-off"))
        return look;
    Look one = look;
    const QString id = QStringLiteral("gone:") + names.value(0);
    one.problems.removeIf([&id](const Problem &p) { return p.id != id; });
    return one;
}

Repairs::Verdict Repairs::verdict(const Look &before, const Look &after)
{
    if (!before.whole || !after.whole)
        return Verdict::CantTell;
    const QStringList was = before.problemIds();
    const QStringList is = after.problemIds();
    if (is.isEmpty())
        return was.isEmpty() ? Verdict::CantTell : Verdict::Helped;
    const bool any = std::any_of(was.cbegin(), was.cend(), [&is](const QString &id) { return !is.contains(id); });
    return any ? Verdict::Partly : Verdict::DidntHelp;
}

QString Repairs::would(const QString &id, const QStringList &names)
{
    const Repair *r = find(id);
    if (!r || names.size() != r->names)
        return {};
    QString title = r->title;
    for (const QString &name : names)
        title = title.arg(spoken(name));
    return QStringLiteral("%1. %2 %3").arg(title, r->does, r->back);
}

void Repairs::lookNow(const QString &area, const QString &package, const Looked &done)
{
    const bool one = area == QLatin1String("part");
    const QStringList program = one ? asPersonJob(QStringLiteral("package-versions"), {package})
                                    : m_mend + QStringList{QStringLiteral("look"), area};
    if (one) {
        run(program, 60000,
            [this, package, done](int, const QString &output) {
                run(m_mend + QStringList{QStringLiteral("look"), QStringLiteral("app"), package}, 30000,
                    [package, output, done](int, const QString &app) { done(readPart(package, output + QLatin1Char('\n') + app)); }, {},
                    AtTimeLimit::WholeGroup);
            },
            {}, AtTimeLimit::WholeGroup);
        return;
    }
    if (area == QLatin1String("updates")) {
        // The servers are asked by the administrator's program, run as the
        // person: it is the one that puts them in order, by the same answers.
        run(program, 60000,
            [this, area, done](int, const QString &output) {
                run(asPersonJob(QStringLiteral("servers-look")), 60000,
                    [area, output, done](int, const QString &servers) { done(read(area, output + QLatin1Char('\n') + servers)); }, {},
                    AtTimeLimit::WholeGroup);
            },
            {}, AtTimeLimit::WholeGroup);
        return;
    }
    run(program, 60000,
        [area, done](int, const QString &output) { done(read(area, output)); }, {},
        AtTimeLimit::WholeGroup);
}

bool Repairs::look(const QString &area, const Looked &done, const QString &package)
{
    if (busy() || !areas().contains(area) || (area == QLatin1String("part")) != isPackage(package))
        return false;
    m_looking = true;
    lookNow(area, package, [this, done](const Look &look) {
        m_looking = false;
        done(look);
    });
    return true;
}

bool Repairs::make(const QString &id, const QStringList &names, const Made &done, QString *why, bool withoutPoint)
{
    const auto refuse = [why](const QString &words) {
        if (why)
            *why = words;
        return false;
    };
    const Repair *r = find(id);
    if (!r)
        return refuse(QStringLiteral("There is no such repair."));
    if (busy())
        return refuse(QStringLiteral("Another repair is still going."));
    if (names.size() != r->names || (r->names > 0 && !(r->area == QLatin1String("starts") ? isEntry(names.first()) : isPackage(names.first()))))
        return refuse(QStringLiteral("That repair needs a part the look named."));
    Job job;
    job.repair = *r;
    for (const QString &name : names)
        job.repair.title = job.repair.title.arg(spoken(name));
    job.names = names;
    job.mark = QStringLiteral("%1-%2").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")))
                   .arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0'));
    job.outcome.repair = id;
    job.done = done;
    job.withoutPoint = withoutPoint;
    m_job = job;
    lookNow(r->area, names.value(0), [this](const Look &look) {
        m_job->outcome.before = look;
        // Only what fits this computer now: a repair or a version the look
        // doesn't give isn't made, whoever asked for it.
        if (!look.whole)
            return end(Verdict::NotMade, QStringLiteral("The computer couldn't be looked at first, so nothing was changed."));
        if (!look.offered(m_job->repair.id, m_job->names))
            return end(Verdict::NotMade,
                       QStringLiteral("That doesn't fit this computer as it is now, so nothing was changed. %1")
                           .arg(sentences(look.problems, true)).trimmed());
        // It would write the old settings again as it closed.
        if (look.open && m_job->repair.id == QLatin1String("app-clean"))
            return end(Verdict::NotMade, isOpen());
        start();
    });
    return true;
}

void Repairs::start()
{
    const Repair &r = m_job->repair;
    QString error;
    if (!writeDown(m_job->mark, r.title, r.back, &error))
        return end(Verdict::NotMade, QStringLiteral("It couldn't be written down first, so nothing was changed. %1").arg(error).trimmed());

    if (r.admin) {
        static const QMap<QString, QStringList> jobs{{QStringLiteral("clock-on"), {QStringLiteral("clock"), QStringLiteral("on")}},
                                                     {QStringLiteral("servers-first"), {QStringLiteral("servers"), QStringLiteral("on")}},
                                                     {QStringLiteral("apps-mend-all"), {QStringLiteral("flatpak-mend")}}};
        QStringList arguments = jobs.value(r.id, {r.id});
        const QString job = arguments.takeFirst();
        if (r.point)
            arguments << productName() << (m_job->withoutPoint ? QStringLiteral("0") : QStringLiteral("1"));
        run(asAdmin(job, arguments + m_job->names), -1, [this](int exitCode, const QString &output) { ran(exitCode == 0, output, exitCode); });
        return;
    }

    ChangeProposal change;
    change.title = r.title;
    change.what = r.does;
    change.why = sentences(only(m_job->outcome.before, r.id, m_job->names).problems, false);
    // Every word of the command is Split Rock's own: the program, the
    // repair's name, this run's mark, or a screen's settings worked out above.
    const QString mend = m_mend.join(QLatin1Char(' '));
    if (r.area == QLatin1String("screens")) {
        const QStringList settings = screensOn(m_job->outcome.before, r.id == QLatin1String("screens-reset"));
        const QStringList before = screensAsTheyAre(m_job->outcome.before);
        if (settings.isEmpty())
            return end(Verdict::NotMade, QStringLiteral("There was no screen to turn on, so nothing was changed."));
        if (!onlyScreenSettings(settings + before))
            return end(Verdict::NotMade, QStringLiteral("The desktop described a screen in a way this repair doesn't know, so nothing was changed."));
        change.command = mend + QStringLiteral(" screens ") + settings.join(QLatin1Char(' '));
        change.undo = mend + QStringLiteral(" screens ") + before.join(QLatin1Char(' '));
    } else {
        change.command = QStringLiteral("%1 %2").arg(mend, r.id);
        if (r.undoes) {
            change.command += QLatin1Char(' ') + m_job->mark;
            change.undo = QStringLiteral("%1 back %2 %3").arg(mend, r.id, m_job->mark);
        }
        // Checked to hold no quote before the look was even made.
        if (r.names == 1)
            change.command += QStringLiteral(" '%1'").arg(m_job->names.first());
    }
    connect(m_runner, &ChangeRunner::made, this, [this](const ChangeRunner::Record &record) {
        if (!m_job || record.id != m_job->outcome.change)
            return;
        disconnect(m_runner, &ChangeRunner::made, this, nullptr);
        ran(record.exitCode == 0, record.output, record.exitCode);
    });
    m_job->outcome.change = m_runner->make(change);
    if (m_job->outcome.change.isEmpty()) {
        disconnect(m_runner, &ChangeRunner::made, this, nullptr);
        end(Verdict::NotMade, QStringLiteral("The repair couldn't start safely, so nothing was changed."));
    }
}

QString Repairs::whyNot(const QString &output, int exitCode, const Repair &repair)
{
    static const QRegularExpression refused(QStringLiteral("^split-rock-(?:admin|mend): refused: (.*)$"), QRegularExpression::MultilineOption);
    const QString why = refused.match(output).captured(1);
    if (why.startsWith(QLatin1String("restart first")))
        return QStringLiteral("An update replaced this computer's drivers, so nothing was changed. Restart the computer first.");
    if (why.startsWith(QLatin1String("a switch on this computer")))
        return QStringLiteral("It is turned off by a switch or key on the computer itself, so nothing was changed. Turn it on there.");
    if (why == QLatin1String("it is open"))
        return isOpen();
    if (why == QLatin1String("something is installing"))
        return QStringLiteral("An update or install is running, so nothing was changed. Try again once it is done.");
    if (why == QLatin1String("the clock is wrong"))
        return QStringLiteral("The clock is set to a time in the past, so nothing was changed. Set the clock first.");
    if (why.startsWith(QLatin1String("other parts")))
        return QStringLiteral("That version doesn't fit the rest of the system as it is now, so nothing was changed. A restore point takes "
                              "them back together.");
    if (why.contains(QLatin1String("only goes back with the rest")))
        return QStringLiteral("It only works together with the rest of the system, so nothing was changed. A restore point takes them back "
                              "together.");
    if (why.contains(QLatin1String("wouldn't open here")))
        return QStringLiteral("The older version wouldn't open with the rest of the system as it is now, so nothing was changed. A restore "
                              "point takes them back together.");
    if (why.contains(QLatin1String("isn't signed by anyone")))
        return QStringLiteral("The copy kept here can't be shown to be genuine, so it wasn't used and nothing was changed.");
    if (why.startsWith(QLatin1String("no copy of")))
        return QStringLiteral("A part made together with it has no copy of that version here, so nothing was changed.");
    if (why.startsWith(QLatin1String("update first")))
        return QStringLiteral("There is no copy of that version any more, so nothing was changed. Update this computer: that puts in a "
                              "new one.");
    // Split Rock's own refusals come before anything is touched, but only
    // Chore has the words for a password window or a full drive.
    if (!why.isEmpty() && !why.startsWith(QLatin1String("no restore point")) && !why.startsWith(QLatin1String("started from")))
        return QStringLiteral("It doesn't fit this computer (%1), so nothing was changed.").arg(why.left(200));
    return whyFailed(output, exitCode, repair.title);
}

void Repairs::ran(bool ok, const QString &output, int exitCode)
{
    Outcome &outcome = m_job->outcome;
    outcome.pre = numberAfter(output, "split-rock-pre");
    outcome.post = numberAfter(output, "split-rock-post");
    if (!ok) {
        // Refused or never let in: nothing was touched, and there is nothing
        // to look at.
        const bool untouched = exitCode == 2 || exitCode == 126 || exitCode == 127 || exitCode == -2;
        // The pair of restore points is only kept where something did
        // change, so one that stopped halfway can still be put back.
        if (untouched || (m_job->repair.point && outcome.post < 0)) {
            outcome.noPoint = output.contains(QLatin1String("refused: no restore point"));
            return end(Verdict::NotMade, whyNot(output, exitCode, m_job->repair));
        }
    }
    m_job->since.start();
    lookAfter();
}

void Repairs::lookAfter()
{
    lookNow(m_job->repair.area, m_job->names.value(0), [this](const Look &all) {
        Outcome &outcome = m_job->outcome;
        outcome.after = all;
        const Look look = only(all, m_job->repair.id, m_job->names);
        const Look before = only(outcome.before, m_job->repair.id, m_job->names);
        const Verdict now = verdict(before, look);
        const qint64 patience = m_settle >= 0 ? m_settle : m_job->repair.settle * 1000;
        // A network, an adapter or a panel takes its time to come back.
        if ((!look.whole || !look.problems.isEmpty()) && now != Verdict::Helped && m_job->since.elapsed() < patience) {
            QTimer::singleShot(m_settle >= 0 ? 10 : 2000, this, [this] {
                if (m_job)
                    lookAfter();
            });
            return;
        }
        const Repair &r = m_job->repair;
        outcome.canPutBack = r.undoes && (!outcome.change.isEmpty() || (outcome.pre >= 0 && outcome.post >= 0) || ownWayBack(r.id));
        if (r.id == QLatin1String("package-back") && look.whole && look.version != m_job->names.value(1))
            return end(Verdict::DidntHelp, QStringLiteral("It ran, but %1 is still at version %2.").arg(m_job->names.first(), look.version));
        switch (now) {
        case Verdict::Helped:
            return end(now, QStringLiteral("That worked. This was wrong and isn't now: %1").arg(sentences(before.problems, false)));
        case Verdict::Partly:
            return end(now, QStringLiteral("That helped in part. Still wrong: %1").arg(sentences(look.problems, true)));
        case Verdict::DidntHelp:
            return end(now, QStringLiteral("It's done, but it didn't help. Still wrong: %1").arg(sentences(look.problems, true)));
        default:
            return end(Verdict::CantTell,
                       look.whole && outcome.before.whole
                           ? QStringLiteral("It's done. Nothing looked wrong before or after, so only you can tell whether it helped.")
                           : QStringLiteral("It's done, but the computer couldn't be looked at after, so only you can tell whether it helped."));
        }
    });
}

void Repairs::end(Verdict verdict, const QString &said)
{
    const Job job = *m_job;
    m_job.reset();
    Outcome outcome = job.outcome;
    outcome.verdict = verdict;
    outcome.said = said;
    if (verdict == Verdict::NotMade)
        outcome.canPutBack = false;
    report(job.mark, verdict != Verdict::NotMade, said, said);
    job.done(outcome);
}

bool Repairs::putBack(const Outcome &outcome, const std::function<void(bool, const QString &)> &done)
{
    if (busy() || !outcome.canPutBack || !done)
        return false;
    const QString title = QStringLiteral("Putting it back");
    if (!outcome.change.isEmpty()) {
        connect(m_runner, &ChangeRunner::undone, this, [this, done, id = outcome.change](const ChangeRunner::Record &record) {
            if (record.id != id)
                return;
            disconnect(m_runner, &ChangeRunner::undone, this, nullptr);
            m_puttingBack = false;
            const bool ok = record.status == QLatin1String("undone");
            done(ok, ok ? QStringLiteral("It's back as it was.") : QStringLiteral("It couldn't be put back."));
        });
        m_puttingBack = m_runner->undo(outcome.change);
        if (!m_puttingBack)
            disconnect(m_runner, &ChangeRunner::undone, this, nullptr);
        return m_puttingBack;
    }
    const QStringList program = ownWayBack(outcome.repair)
        ? asAdmin(outcome.repair == QLatin1String("clock-on") ? QStringLiteral("clock") : QStringLiteral("servers"), {QStringLiteral("off")})
        : asAdmin(QStringLiteral("restore-undo"), {QString::number(outcome.pre), QString::number(outcome.post)});
    m_puttingBack = true;
    run(program, -1, [this, done, title](int exitCode, const QString &output) {
        m_puttingBack = false;
        done(exitCode == 0, exitCode == 0 ? QStringLiteral("It's back as it was.") : whyFailed(output, exitCode, title));
    });
    return true;
}

} // namespace splitrock
