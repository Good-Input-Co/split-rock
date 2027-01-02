// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QList>
#include <QObject>
#include <QVariantMap>

#include <functional>

class QDBusServiceWatcher;

namespace splitrock::core {

class Core;

// Core's facts, offered on the session bus to the desktop's surfaces
// (docs/CORE.md § On the bus). A surface that finds nothing here carries on as
// it always does.
class CoreService : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.carlsonjm.SplitRock.Core")

public:
    static constexpr uint Version = 1;
    static constexpr char Service[] = "io.github.carlsonjm.splitrock.Core";
    static constexpr char Path[] = "/Core";

    explicit CoreService(Core *core, QObject *parent = nullptr);

    // How a text is shown to the person. Core itself writes English, in its
    // logbook too; what the desktop shows is said in the person's language as
    // it leaves, since a surface can't know a Helper's sentences.
    void setSay(std::function<QString(const QString &)> say);

    // Registers the object on the bus; the name is the program's to claim.
    bool publish(QDBusConnection bus);

public Q_SLOTS:
    Q_SCRIPTABLE uint ProtocolVersion() const;
    Q_SCRIPTABLE QList<QVariantMap> Facts() const;
    Q_SCRIPTABLE bool Act(const QString &topic, const QString &action);
    // As Act, answered on the display named `screen`.
    Q_SCRIPTABLE bool ActOn(const QString &topic, const QString &action, const QString &screen);
    Q_SCRIPTABLE QList<QVariantMap> Actions() const;
    Q_SCRIPTABLE bool OpenAction(const QString &id, const QString &query);
    Q_SCRIPTABLE bool RemoveApp(const QString &desktopId);
    // The desktop's notifications say Do Not Disturb ended, and how many
    // notifications came in meanwhile.
    Q_SCRIPTABLE void FocusEnded(uint notifications);
    // The same, ended inside the notifications, where the person already
    // sees what came in: nothing goes on the island.
    Q_SCRIPTABLE void FocusEndedInView(uint notifications);
    // The same two, for the quiet the desktop keeps while the screen is
    // shared: the island says "While you were sharing".
    Q_SCRIPTABLE void SharingEnded(uint notifications);
    Q_SCRIPTABLE void SharingEndedInView(uint notifications);
    // The person opened the notifications; the island about what came in
    // goes.
    Q_SCRIPTABLE void NotificationsSeen();
    // The Health check looked, and the person is reading what it found: its
    // lines, as --health-facts prints them.
    Q_SCRIPTABLE void HealthLooked(const QString &facts);
    // Check for updates looked, or an update ended: Core looks as well.
    Q_SCRIPTABLE void UpdatesLooked();

    // Saved layouts (docs/CORE.md § Layouts). CurrentLayout and OpenLayout
    // answer once Cards has.
    Q_SCRIPTABLE QList<QVariantMap> Layouts() const;
    Q_SCRIPTABLE QVariantMap CurrentLayout();
    Q_SCRIPTABLE QString SaveLayout(const QString &name, const QString &groupsJson, bool atSignIn);
    Q_SCRIPTABLE bool OpenLayout(const QString &id);
    Q_SCRIPTABLE bool RemoveLayout(const QString &id);
    Q_SCRIPTABLE bool SetLayoutAtSignIn(const QString &id, bool on);

    // Core seen from outside (docs/CORE.md § What Core sees).
    Q_SCRIPTABLE bool Awake() const;
    Q_SCRIPTABLE void SetAwake(bool on);
    Q_SCRIPTABLE QList<QVariantMap> Sees() const;
    Q_SCRIPTABLE QList<QVariantMap> Looks() const;
    Q_SCRIPTABLE QList<QVariantMap> ToLookAt() const;
    // The button beside an item that ToLookAt gives an entry, and only it.
    Q_SCRIPTABLE bool TurnOff(const QString &entry);
    // The person opened what Core sees: an old look at the health is taken
    // again, and FactChanged follows where it found something else.
    Q_SCRIPTABLE void ReadHealth();
    Q_SCRIPTABLE QList<QVariantMap> History();
    Q_SCRIPTABLE bool OpenChange(const QString &id);
    // The person puts settings back, or takes such a change back again;
    // ChangeEnded follows.
    Q_SCRIPTABLE bool PutBack(const QStringList &ids);
    Q_SCRIPTABLE bool UndoChange(const QString &id);
    // A desktop that sets itself up on this account says so before and after.
    Q_SCRIPTABLE void DesktopSetUp(bool begins);
    // Ask Codex alone calls it, as the person's words leave and as the
    // answer is in; a caller that ends without saying so is let go.
    Q_SCRIPTABLE void SetSending(bool on, const QString &what);
    Q_SCRIPTABLE QVariantMap Sending() const;

Q_SIGNALS:
    // Core was switched on or off as a whole.
    Q_SCRIPTABLE void AwakeChanged(bool on);
    // A look began or ended, by its topic.
    Q_SCRIPTABLE void Looking(const QString &topic, bool begun);
    // What History answers changed; a surface asks again.
    Q_SCRIPTABLE void HistoryChanged();
    Q_SCRIPTABLE void ChangeEnded(const QStringList &ids, bool ok, const QString &said, const QString &undo);
    Q_SCRIPTABLE void SendingChanged(bool on, const QString &what);
    Q_SCRIPTABLE void FactChanged(const QVariantMap &fact);
    // The person asked to see the notifications that came in during Do Not
    // Disturb; whatever keeps them opens them, on the display named `screen`
    // only, or wherever it keeps them when `screen` is empty.
    Q_SCRIPTABLE void OpenNotifications(const QString &screen);
    // A layout was saved, removed or switched.
    Q_SCRIPTABLE void LayoutsChanged();
    // The upkeep cards Actions lists changed, as when the app store came or
    // went: a surface asks Actions again.
    Q_SCRIPTABLE void ActionsChanged();
    // A layout's run is over, with the names of the apps that didn't come.
    Q_SCRIPTABLE void LayoutOpened(const QString &id, int placed, int missed, const QStringList &missedNames);

private:
    Core *m_core;
    QString said(const QString &text) const;
    QVariantMap saidFact(QVariantMap fact) const;
    std::function<QString(const QString &)> m_say;
    void stopSending(const QString &caller);
    // Who is sending and what, the latest last. Only the program that put
    // the sign up takes it down, or ends.
    QList<std::pair<QString, QString>> m_senders;
    QDBusServiceWatcher *m_sendersWatch = nullptr;
};

} // namespace splitrock::core
