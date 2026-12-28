// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Change.h"
#include "app/Chore.h"

#include <QVariantList>
#include <QVariantMap>

#include <algorithm>
#include <functional>

namespace splitrock {

// The Install an app card: the person says what they need, such as "a PDF
// editor"; the card finds apps for it on the system's own shelf and on
// Flathub, the person picks one, and one tap installs it and offers to open
// it.
//
// The system's own shelf comes first when it has the app: it is checked by
// the system's own keys and updated with the system. Community apps are never
// offered here; each needs a look at its recipe first, on its own card.
//
// It removes apps too: asked to remove one ("uninstall VLC"), it finds the
// installed apps the words fit, including ones from outside the shelf, and
// one tap, then a yes, removes the one picked, with a restore point first for
// the system's own. What the system can't run without is never offered.
//
// As Your apps it lists the apps the person added themselves, from the shelf
// or Flathub, and the web apps and Android apps in their own app menu,
// biggest first with the room each takes, and removes one the
// same way; what the system runs on is never among them.
//
// As Add the app store it adds Discover, Flatpak and Flathub where any of
// them is missing, after the person's yes, with a restore point first; and
// while the computer lacks them, its results offer to.
//
// Its stages: asking, searching, results, installing, done, confirm (removing
// one waits for a yes), removing, removed, store (adding the app store waits
// for a yes), adding, added or failed.
class AppInstall : public Chore
{
    Q_OBJECT
    Q_PROPERTY(QString query READ query NOTIFY changed)
    // The system's own name for its shelf, as "CachyOS"; "this system" where
    // it gives none.
    Q_PROPERTY(QString shelf READ shelfName CONSTANT)
    // Each: key, name, summary, source (shelf or flathub), sourceName,
    // package, installed and alsoFlathub.
    Q_PROPERTY(QVariantList results READ resultList NOTIFY changed)
    Q_PROPERTY(QVariantMap picked READ pickedMap NOTIFY changed)
    Q_PROPERTY(QString why READ why NOTIFY changed)
    // The person asked to remove an app, rather than to find one.
    Q_PROPERTY(bool removing READ removing NOTIFY changed)
    // The card is Your apps: the apps the person added, biggest first.
    Q_PROPERTY(bool yours READ yours NOTIFY changed)
    // How much room the apps listed take, in words, such as "23 GB".
    Q_PROPERTY(QString yoursSize READ yoursSize NOTIFY changed)
    // The card is Add the app store.
    Q_PROPERTY(bool store READ store NOTIFY changed)
    // This computer lacks Discover, Flatpak or Flathub, as last looked.
    Q_PROPERTY(bool storeMissing READ storeMissing NOTIFY changed)

    // How looking through Flathub goes, after the system's own shelf has
    // answered: "looking", "done", "failed", or empty when it isn't looked
    // through. Its apps go after the first ones, which don't move.
    Q_PROPERTY(QString flathub READ flathub NOTIFY changed)
    Q_PROPERTY(int first READ first NOTIFY changed)

public:
    struct App {
        QString key;
        QString name;
        QString summary;
        // "shelf", the system's own packages; "flathub"; "web", a site a
        // Chromium-family browser installed as an app; or "android", an app
        // inside Waydroid.
        QString source;
        // The package's name, the Flatpak app's id, a web app's desktop file
        // id, or an Android app's package name.
        QString package;
        QString remote;
        // Names its icon may go by, best first: its launcher's Icon=, its
        // appstream or Flatpak id, its package (src/desktop/AppIcons.h).
        QStringList icons;
        bool installed = false;
        // The room it takes, in kilobytes; -1 when unknown.
        qint64 kb = -1;
        // What is left of a web app or an Android app whose browser, or
        // Waydroid, is gone: its entry first, then its icons. Set once the
        // person asks to remove it, and empty for every other app.
        QStringList left;
        // Found already gone when it came to removing it.
        bool gone = false;
        QVariantMap toMap() const;
    };

    explicit AppInstall(QObject *parent = nullptr);
    ~AppInstall() override { stopFlathub(); }

    // An app made for GNOME, by its id, its name or its description.
    static bool madeForGnome(const App &app);

    bool busy() const override;
    bool onlyLooking() const override;
    QString query() const { return m_query; }
    QString flathub() const { return m_flathub; }
    int first() const { return m_first < 0 ? int(m_results.size()) : int(std::min(m_first, m_results.size())); }
    Q_INVOKABLE void close() override;
    QList<App> results() const { return m_results; }
    QVariantList resultList() const;
    QVariantMap pickedMap() const { return m_picked.toMap(); }
    QString why() const { return m_why; }
    bool removing() const { return m_removing; }
    bool yours() const { return m_yours; }
    QString yoursSize() const;
    bool store() const { return m_store; }
    bool storeMissing() const { return m_storeMissing; }

    // Opens the card, empty, for the person to say what they need.
    Q_INVOKABLE void ask();
    Q_INVOKABLE void search(const QString &query);
    // Installs the app with that key from the results.
    Q_INVOKABLE void install(const QString &key);
    // Opens the app just installed, or one already installed.
    Q_INVOKABLE void openApp(const QString &key = QString());
    // Asks to remove the installed app with that key: the card waits for a
    // yes. confirmRemove() removes it; back() returns to the results.
    Q_INVOKABLE void remove(const QString &key);
    // While a web app's own menu is waited for: stops waiting. It is
    // removed if its entry has gone, and stays otherwise.
    Q_INVOKABLE void stopWaiting();
    Q_INVOKABLE void confirmRemove();
    Q_INVOKABLE void back();
    // Opens the card to say which app to remove.
    Q_INVOKABLE void askRemove();
    // Opens the card straight to removing the app with that desktop file id,
    // such as org.videolan.vlc.desktop, as Search asks: the package or
    // Flatpak that owns it is found, and the card waits for a yes. One the
    // system can't run without, or one nothing owns, is said and left.
    void removeApp(const QString &desktopId);
    // Opens the card as Your apps.
    Q_INVOKABLE void listYours();
    // Opens the card as Add the app store, waiting for a yes; addStore()
    // adds what is missing, and openStore() opens Discover.
    Q_INVOKABLE void askStore();
    Q_INVOKABLE void addStore();
    Q_INVOKABLE void openStore();

    // The search in what was asked, without the Helper's own name at its
    // start: "install an app spotify" is a search for "spotify", and "install
    // an app" alone for nothing, so the card asks.
    static QString withoutInstallWords(const QString &words);
    // Words that ask to remove an app rather than find one, and the words
    // that are left once those are taken out: "uninstall MaiN Keyboard" is
    // MaiN Keyboard.
    static bool asksToRemove(const QString &words);
    static QString withoutRemoveWords(const QString &words);
    static QString shelfName();
    // Packages the system can't do without, by name, which are never
    // offered for removal; the administrator's helper also keeps Plasma's
    // own groups and whatever another package needs (split-rock-admin kept).
    static bool keptBySystem(const QString &package);
    // The package an app menu entry stands for: its owner, unless the system
    // brings the entry for an app of another package, as inputOS does for
    // Ghostty.
    static QString entryPackage(const QString &file, const QString &owner);
    // Android's own apps inside Waydroid, such as its Settings, which
    // Android itself won't remove.
    static bool keptByAndroid(const QString &package);
    // The files a web app's browser, or Waydroid, made for that one app and
    // nothing else: its entry, its icons, and its shortcut on the desktop or
    // at sign-in. Empty when the entry is a link or isn't that app's.
    static QStringList leftovers(const App &app);
    static QString entryPath(const App &app);
    // The command that asks a web app's browser to remove it, from the
    // Exec= line of the app's entry, read by the desktop entry's own quoting
    // rules: the browser's own command, its profile and --app-id=, which
    // opens the app, whose own menu removes it. Empty when the line names no app id or no browser.
    static QStringList webUninstall(const QString &exec);
    // The words of a desktop entry's Exec= value, its field codes left out.
    static QStringList execWords(const QString &exec);

    // What the search printed, read into apps, best first, at most eight.
    static QList<App> readSearch(const QString &output, const QString &query);
    // What the person added themselves, as the Your apps script prints it,
    // biggest first: apps in the app menu whose package was installed on
    // purpose, Flathub's apps, web apps and Android apps; never what the
    // system runs on.
    static QList<App> readYours(const QString &output);
    // The script that lists them, run as the person; Free up space runs it
    // too, to say how much room they take.
    static QString yoursScript();
    static qint64 totalKb(const QList<App> &apps);

    void setSearchScript(const QString &script) { m_searchScript = script; }
    void setFlathubSearchScript(const QString &script, int limit = 90000)
    {
        m_flathubSearchScript = script;
        m_flathubLimit = limit;
    }
    // Whether opening the card brings Flathub's list up to date, so the first
    // search doesn't wait for it. Off unless the program asks: a test doesn't
    // reach for the network.
    void setLoadsAhead(bool loads) { m_loadsAhead = loads; }
    void setFlathubListScript(const QString &script) { m_flathubListScript = script; }
    // The script that installs a Flatpak app as the person: $1 the remote, $2
    // the app's id. Bring your things adds apps with it too.
    static QString flathubScript();
    void setFlathubScript(const QString &script) { m_flathubScript = script; }
    // The script Flathub's apps install through, run as the person with the
    // remote and the app: tests run it with stand-ins.
    static QString flathubInstallScript();
    void setOpenScript(const QString &script) { m_openScript = script; }
    void setFlathubRemoveScript(const QString &script) { m_flathubRemoveScript = script; }
    void setWebRemoveScript(const QString &script) { m_webRemoveScript = script; }
    void setAndroidRemoveScript(const QString &script) { m_androidRemoveScript = script; }
    void setMakerScript(const QString &script) { m_makerScript = script; }
    // Makes a change to the person's own files, copied aside first, with its
    // Undo on What changed (app/ChangeRunner.h): its id, or empty when it
    // wasn't started. changeMade() is told once it ends.
    void setMakeChange(std::function<QString(const ChangeProposal &change)> make) { m_makeChange = std::move(make); }
    void changeMade(const QString &id, const QString &output);
    void setOwnerScript(const QString &script) { m_ownerScript = script; }
    void setYoursScript(const QString &script) { m_yoursScript = script; }
    // Whether the computer lacks the app store; core/AppStore.h otherwise.
    void setStoreProbe(std::function<bool()> probe) { m_storeProbe = std::move(probe); }

private:
    // Each change itself, once the person said yes; again() makes the one
    // that stopped once more.
    void again() override;
    void installPicked();
    void removePicked();
    void addMissingStore();
    // Waits for the yes to remove app, once the administrator's helper has
    // said, read only, that the system doesn't run on it.
    void askToRemove(const App &app);
    // The same for a web app or an Android app, once it is known whether what
    // made it is still here to remove it. When it isn't, the yes is to clear
    // what is left.
    void askMaker();
    void clearLeftovers();
    QString goneWords() const;
    // Why removing an app didn't, in plain words.
    QString whyStays(const QString &output, int exitCode) const;
    void finish(bool ok, const QString &output);
    void finishRemoving(bool ok, const QString &output);
    void finishStore(bool ok, const QString &output);
    // Leaves Add the app store, as another way in is taken.
    void leaveStore();
    // What the search printed, as rows for what the card does.
    QList<App> searched(const QString &output) const;
    // Looks through Flathub for words beside whatever else runs, or, for no
    // words, only brings its list up to date.
    void lookInFlathub(const QString &words);
    void flathubAnswered(bool ok, const QString &output);
    void stopFlathub();
    void forgetFlathub();

    QString m_query;
    QList<App> m_results;
    App m_picked;
    QString m_id;
    QString m_why;
    bool m_removing = false;
    bool m_yours = false;
    bool m_store = false;
    bool m_storeMissing = false;
    std::function<bool()> m_storeProbe;

    // The first search's output, which Flathub's is read with.
    QString m_found;
    QString m_flathub;
    qsizetype m_first = -1;
    // Nothing was found yet, so the card waits for Flathub.
    bool m_waiting = false;
    bool m_loadsAhead = false;
    int m_flathubLimit = 90000;
    QProcess *m_flathubLook = nullptr;
    QString m_flathubNext;
    QString m_flathubSearchScript;
    QString m_flathubListScript;

    QString m_searchScript;
    QString m_flathubScript;
    QString m_openScript;
    QString m_flathubRemoveScript;
    QString m_webRemoveScript;
    QString m_androidRemoveScript;
    QString m_ownerScript;
    QString m_makerScript;
    std::function<QString(const ChangeProposal &)> m_makeChange;
    // The change that clears what is left, while it is made.
    QString m_clearing;
    QString m_yoursScript;
};

} // namespace splitrock
