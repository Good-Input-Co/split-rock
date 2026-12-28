// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace splitrock {

// One setting that changed in one of the desktop's settings files: where,
// when, and its value before and after.
struct SettingsChange {
    QDateTime when;
    // The file, as the settings folder names it, such as "kwinrc".
    QString file;
    // KDE's group, nested groups joined by "][" as the file writes them, such
    // as "Containments][12][Applets][40". For kwinoutputconfig.json, the
    // output's connector, as "eDP-1".
    QString group;
    QString key;
    QString before;
    QString after;
    // The key was there before, and is there after.
    bool wasSet = true;
    bool isSet = true;

    QJsonObject toJson() const;
    static SettingsChange fromJson(const QJsonObject &object);
    bool operator==(const SettingsChange &other) const = default;
};

// The copies Core keeps of the desktop's settings files, and what changed
// in them (docs/CORE.md, Settings copies).
//
// Each look compares every file What changed reads with Core's own copy of
// it. A key whose value differs is one change, kept with the time; then the
// copy is brought up to date. A file the desktop wrote again with the same
// values changes nothing, and keys the desktop keeps for itself, such as
// window sizes, are left out. The first look only takes the copies.
//
// It reads and writes only its own folder; the settings are read, never
// changed.
class SettingsHistory
{
public:
    // folder: where the copies and the list of changes are kept. configHome:
    // the person's settings folder.
    SettingsHistory(const QString &folder, const QString &configHome);

    static QString defaultFolder();

    // The files compared, by their names in the settings folder.
    static QStringList watched();
    QString configHome() const { return m_configHome; }

    // Compares every file with its copy now; what changed is kept and
    // returned. Changes are kept for 30 days, and at most 2 MB of them, the
    // newest.
    QList<SettingsChange> look(const QDateTime &now);

    // A desktop set up on this account, such as Shuffle, writes a hundred
    // settings that are its own look and no choice of the person's. Between
    // these two what changes is only copied: it is no change, so nothing
    // offers to put a part of that desktop back. What the person changed
    // before is looked at first and kept. Saying it again while one is under
    // way makes it no longer, and only the first four in a day are quiet, so
    // no program can keep changes out of the history for good. False, and
    // nothing is quiet, for one more.
    bool beginSetUp(const QDateTime &now);
    void endSetUp(const QDateTime &now);
    // When the program that looks started. A set-up is finished by the next
    // sign-in, so the first minute after it belongs to it as well.
    void setStarted(const QDateTime &started) { m_started = started; }
    // What changed since then, oldest first. ok: false when the list is there
    // and can't be read.
    QList<SettingsChange> changes(const QDateTime &since = {}, bool *ok = nullptr) const;
    // How many are kept, counted again only when the list was written.
    int count();
    // When the copies were first taken; invalid before.
    QDateTime keptSince() const;

    // The path of one of the files compared.
    QString pathOf(const QString &file) const;

    // A settings file read as KDE writes it: each group's keys and values.
    static QMap<QString, QMap<QString, QString>> readIni(const QByteArray &text);
    // kwinoutputconfig.json read as each output's settings, by its connector.
    static QMap<QString, QMap<QString, QString>> readOutputs(const QByteArray &json);
    // What differs between two versions of one file, the desktop's own
    // keeping left out.
    static QList<SettingsChange> compare(const QString &file, const QByteArray &before, const QByteArray &after,
                                         const QDateTime &when);
    // A key the desktop writes for itself, which no person sets.
    static bool kept(const QString &file, const QString &group, const QString &key);

private:
    QString copyOf(const QString &file) const;
    // What changed until now is a set-up's; one that is over is forgotten.
    bool settingUp(const QDateTime &now);
    QString listPath() const;
    QByteArray readList(bool *ok = nullptr) const;
    QString setUpNote() const;
    QString setUpsNote() const;
    void append(const QList<SettingsChange> &changes, const QDateTime &now) const;

    QString m_folder;
    QString m_configHome;
    QDateTime m_started;
    bool m_looked = false;
    // The set-up noted last began while this one was looking.
    bool m_heard = false;
    QElapsedTimer m_since;
    QDateTime m_countedAt;
    qint64 m_countedSize = -1;
    int m_count = 0;
};

} // namespace splitrock
