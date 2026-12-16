// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Chore.h"

#include <QVariantList>

#include <functional>

namespace splitrock {

// The Connect a device card: the kinds of thing a person plugs in or pairs,
// Bluetooth, a phone, a printer, a screen and a game controller, each opening
// the desktop's own settings page for it. It changes nothing itself and asks
// for nothing; the page does the pairing or adding, as it always has. A kind
// whose page isn't on this computer, as KDE Connect for a phone, isn't
// offered.
//
// Its stages: ready, or nothing when no page is there at all.
class ConnectDevice : public Chore
{
    Q_OBJECT
    // Each choice: id, title, detail and page.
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

private:
    QList<Choice> m_choices;
    std::function<bool(const QString &page)> m_hasPage;
    std::function<void(const QString &page)> m_openPage;
};

} // namespace splitrock
