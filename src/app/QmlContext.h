// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Product.h"
#include "app/Words.h"

#include <QAccessible>
#include <QFile>
#include <QQmlContext>
#include <QQmlPropertyMap>

namespace splitrock {

// Whether a screen reader is on, as reader.on: it says aloud what is typed in
// plain view.
class ReaderWatch : public QAccessible::ActivationObserver
{
public:
    explicit ReaderWatch(QQmlContext *context)
        : m_reader(new QQmlPropertyMap(context))
    {
        accessibilityActiveChanged(QAccessible::isActive());
        QAccessible::installActivationObserver(this);
        context->setContextProperty(QStringLiteral("reader"), m_reader);
        // It goes with the screens it tells.
        QObject::connect(m_reader, &QObject::destroyed, [this] { delete this; });
    }
    ~ReaderWatch() override { QAccessible::removeActivationObserver(this); }
    void accessibilityActiveChanged(bool on) override { m_reader->insert(QStringLiteral("on"), on); }

private:
    QQmlPropertyMap *m_reader;
};

// What every screen reads besides the Helpers: the name the person sees,
// the mark drawn from its one file, what the full view says of this computer,
// and the person's language for what the Helpers wrote.
inline void exposeProduct(QQmlContext *context)
{
    context->setContextProperty(QStringLiteral("productName"), productName());
    context->setContextProperty(QStringLiteral("productTitle"), productTitle());
    QFile mark(QStringLiteral(":/assets/mark.svg"));
    const QString svg = mark.open(QIODevice::ReadOnly) ? QString::fromUtf8(mark.readAll()) : QString();
    context->setContextProperty(QStringLiteral("markPath"), markPath(svg));
    context->setContextProperty(QStringLiteral("computerName"), computerName());
    context->setContextProperty(QStringLiteral("systemName"), systemName());
    new ReaderWatch(context);
    context->setContextProperty(QStringLiteral("language"), wordsInUse());
}

} // namespace splitrock
