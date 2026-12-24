#pragma once

#include <QObject>
#include <QQuickWindow>

// A window's menu, asked of the desktop from the app's own bar: move,
// minimize, put on another desktop, and whatever else the desktop offers.
class WindowMenu : public QObject
{
    Q_OBJECT
    // Shuffle names the window in front itself, so its bar need not.
    Q_PROPERTY(bool namedElsewhere READ namedElsewhere CONSTANT)

public:
    explicit WindowMenu(QObject *parent = nullptr);

    bool namedElsewhere() const { return m_namedElsewhere; }
    // At a place in the window. False where the desktop has no menu to open.
    Q_INVOKABLE bool open(QQuickWindow *window, qreal x, qreal y) const;

private:
    bool m_namedElsewhere = false;
};
