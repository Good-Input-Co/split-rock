// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Change.h"
#include "settings/SettingsHistory.h"

#include <QDateTime>
#include <QList>
#include <QString>

#include <functional>
#include <optional>

namespace splitrock {

// The settings that changed, said for What changed: a row each for what a
// person changed in one place at one time, in words, with its way back.
//
// The way back is one of three. "putback" writes the old values again and
// tells the running desktop, as a change from a card with its own Undo, where
// that is known to take effect live: screens' scale, mode and turn, keyboard
// shortcuts, windows and effects, window rules, keyboard layouts, power,
// screen lock, notifications, default apps, the color scheme, the accent color,
// the icons, the pointer and its size, and the wallpaper. "settings" opens
// the page for it, where the old value is shown on the row. "help"
// copies the change, exactly, to ask someone, as for a panel's widgets.
struct SettingRow {
    QString id;
    QDateTime when;
    // What it is, as "Built-in screen: scale 175% to 150%", and under it
    // where and when.
    QString title;
    QString detail;
    // The settings area, as What changed names a file: "Displays".
    QString area;
    QString way;
    // KDE's settings page for it, for "settings" and for Show me how.
    QString page;
    // For "putback": the change that writes the old values, with its undo.
    ChangeProposal putBack;
    // Every change in the row, exactly, as "kwinrc [Plugins] blurEnabled: true
    // to false", for Show details and the help text.
    QStringList exact;
    // What it is in words, for the help text.
    QString question;
    // The values are as they were before already.
    bool alreadyBack = false;
    QList<SettingsChange> changes;
    // Those of its changes whose own value is back already, by partId().
    QStringList back;
};

class SettingRows
{
public:
    // Reads the value a setting has now, for whether a row is put back
    // already; empty with set false when it isn't set.
    using Current = std::function<QString(const SettingsChange &change, bool *set)>;

    // The changes as rows, newest first: changes in one place within two
    // minutes of each other make one row. program: Split Rock itself, which
    // sets a keyboard shortcut back. Changes nobody made, such as a shortcut's
    // name written again, make no row.
    // between: when something was put back, which parts what came before from
    // what came after.
    static QList<SettingRow> rows(const QList<SettingsChange> &changes, const QString &program,
                                  const Current &current = {}, const QList<QDateTime> &between = {});

    // One change in words: the title, what it was and is, and whether it
    // reads as something a person did. Exposed for tests.
    struct Words {
        QString title;
        QString wasNow;
        bool meaningful = true;
    };
    static Words words(const SettingsChange &change);
    // What one change was and is, a side each, in words, and as the value
    // itself where it can be drawn. show says how: "wallpaper", its picture's
    // path; "scale", 1.25; "color", "61,174,233"; "keys"; or empty.
    struct Sides {
        QString was;
        QString now;
        QString show;
        QString wasValue;
        QString nowValue;
    };
    static Sides sides(const SettingsChange &change);
    // The setting by its name alone, "Wallpaper" or "Built-in screen scale",
    // for a list that shows its two sides beside it.
    static QString name(const SettingsChange &change);
    // One change's own name inside its row, which stays its own however many
    // changes join the row.
    static QString partId(const QString &rowId, const SettingsChange &change);
    // Its old value can be written again, live, and so can the one after it.
    static bool canPutBack(const SettingsChange &change, const QString &program);
    // One change that puts all these back as they were before the first of
    // them. A setting changed more than once goes back to its oldest value
    // here. What each is now, from current, is what Undo brings again, so a
    // change made since is never lost. Empty, with why, when one of them
    // can't be put back, or when all are back already.
    static std::optional<ChangeProposal> putBack(const QList<SettingsChange> &changes, const QString &program,
                                                 const Current &current, QString *why = nullptr);
    // The settings area of a file, as What changed says it.
    static QString area(const QString &file);
    // The command that sets one change to its value before, or after; empty
    // when none is known to work live.
    static QString command(const SettingsChange &change, bool before, const QString &program);

    // Whether a command of one of these ways back sets this change's setting,
    // whatever to; and whether it sets it to what it is after the change.
    static bool sets(const QString &command, const SettingsChange &change);
    static bool writes(const QString &command, const SettingsChange &change);
    // What tells the running desktop to read a file again after it is
    // written; empty when writing it is enough.
    static QString reload(const QString &file);
    // KConfig's own notice that these keys of one file changed, for a file
    // the desktop reads again on that alone; empty for any other.
    static QString told(const QList<SettingsChange> &changes);
    // KDE's settings page for a change.
    static QString page(const SettingsChange &change);
    // A shell word, quoted.
    static QString quoted(const QString &word);
    // An app's name from its desktop file id, as "Firefox".
    static QString appName(const QString &desktopId);
    // A Flatpak app by the name its launcher shows, "KPatience" for
    // org.kde.kpat; one no longer here by its id's last telling part, "Firefox"
    // for org.mozilla.firefox and "Spotify" for com.spotify.Client.
    static QString flatpakName(const QString &id);
    // "9:14 am".
    static QString timeWords(const QDateTime &when);
};

} // namespace splitrock
