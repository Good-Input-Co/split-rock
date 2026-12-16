// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Chore.h"

#include <QMap>
#include <QVariantList>

#include <functional>

namespace splitrock {

// The Connect a device card: the kinds of thing a person plugs in or pairs,
// Bluetooth, a phone, a printer, a screen and a game controller, each opening
// the desktop's own settings page for it. It changes nothing itself and asks
// for nothing; the page does the pairing or adding, as it always has.
//
// Which page is the desktop's to say: a desktop with settings of its own lists
// them in split-rock/device-pages.conf in its data folder, a line per kind,
// "bluetooth=shuffle-settings bluetooth", and Split Rock opens that. A kind it
// doesn't list, or whose program isn't installed, opens KDE's page; a kind
// with neither, as a phone without KDE Connect, isn't offered.
//
// Its stages: ready, or nothing when no page is there at all.
class ConnectDevice : public Chore
{
    Q_OBJECT
    // Each choice: id, title, detail and page, KDE's.
    Q_PROPERTY(QVariantList choices READ choices NOTIFY changed)

public:
    struct Choice {
        QString id;
        QString title;
        QString detail;
        QString page;
    };

    explicit ConnectDevice(QObject *parent = nullptr);

    QVariantList choices() const;
    // Every kind, in the card's order, whether its page is here or not.
    static QList<Choice> kinds();

    Q_INVOKABLE void check();
    // Opens the settings page for a choice by its id, and closes the card.
    Q_INVOKABLE void open(const QString &id);

    // Whether a settings page is on this computer; the system's settings
    // plugins otherwise.
    void setHasPage(std::function<bool(const QString &page)> hasPage) { m_hasPage = std::move(hasPage); }
    // What opens a page; System Settings otherwise.
    void setOpenPage(std::function<void(const QString &page)> openPage) { m_openPage = std::move(openPage); }
    // The desktop's own page for each kind, as program and arguments, read
    // from device-pages.conf; and what runs one.
    void setDesktopPages(std::function<QMap<QString, QStringList>()> pages) { m_desktopPages = std::move(pages); }
    void setRun(std::function<void(const QStringList &program)> run) { m_run = std::move(run); }
    // device-pages.conf read: each kind whose program is installed.
    static QMap<QString, QStringList> readDesktopPages(const QString &file);

private:
    QList<Choice> m_choices;
    QMap<QString, QStringList> m_own;
    std::function<QMap<QString, QStringList>()> m_desktopPages;
    std::function<void(const QStringList &program)> m_run;
    std::function<bool(const QString &page)> m_hasPage;
    std::function<void(const QString &page)> m_openPage;
};

} // namespace splitrock
