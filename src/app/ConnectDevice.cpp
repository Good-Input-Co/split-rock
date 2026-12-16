// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/ConnectDevice.h"

#include <QCoreApplication>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>

namespace splitrock {

namespace {

bool pageInstalled(const QString &page)
{
    for (const QString &plugins : QCoreApplication::libraryPaths()) {
        if (QFile::exists(plugins + QStringLiteral("/plasma/kcms/systemsettings/") + page + QStringLiteral(".so")))
            return true;
    }
    return false;
}

void openInSettings(const QString &page)
{
    const QString settings = QStandardPaths::findExecutable(QStringLiteral("systemsettings"));
    if (!settings.isEmpty())
        QProcess::startDetached(settings, {page});
    else
        QProcess::startDetached(QStringLiteral("kcmshell6"), {page});
}

} // namespace

ConnectDevice::ConnectDevice(QObject *parent)
    : Chore(parent)
    , m_hasPage(pageInstalled)
    , m_openPage(openInSettings)
{
}

QList<ConnectDevice::Choice> ConnectDevice::kinds()
{
    // The same pages Core's device notices open (core/Devices.cpp).
    return {
        {QStringLiteral("bluetooth"), QStringLiteral("Bluetooth"),
         QStringLiteral("Headphones, speakers, a keyboard or a mouse"), QStringLiteral("kcm_bluetooth")},
        {QStringLiteral("phone"), QStringLiteral("A phone"),
         QStringLiteral("Files, texts and notifications, with KDE Connect"), QStringLiteral("kcm_kdeconnect")},
        {QStringLiteral("printer"), QStringLiteral("A printer"), QStringLiteral("On the network, or by its cable"),
         QStringLiteral("kcm_printer_manager")},
        {QStringLiteral("screen"), QStringLiteral("A screen"), QStringLiteral("A monitor, a TV or a projector"),
         QStringLiteral("kcm_kscreen")},
        {QStringLiteral("controller"), QStringLiteral("A game controller"),
         QStringLiteral("Test its buttons and sticks"), QStringLiteral("kcm_gamecontroller")},
    };
}

QVariantList ConnectDevice::choices() const
{
    QVariantList list;
    for (const Choice &choice : m_choices) {
        list.append(QVariantMap{{QStringLiteral("id"), choice.id},
                                {QStringLiteral("title"), choice.title},
                                {QStringLiteral("detail"), choice.detail},
                                {QStringLiteral("page"), choice.page}});
    }
    return list;
}

void ConnectDevice::check()
{
    m_choices.clear();
    for (const Choice &choice : kinds()) {
        if (m_hasPage(choice.page))
            m_choices.append(choice);
    }
    setStage(m_choices.isEmpty() ? QStringLiteral("nothing") : QStringLiteral("ready"));
}

void ConnectDevice::open(const QString &id)
{
    for (const Choice &choice : std::as_const(m_choices)) {
        if (choice.id != id)
            continue;
        m_openPage(choice.page);
        close();
        return;
    }
}

} // namespace splitrock
