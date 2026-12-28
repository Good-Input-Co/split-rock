#include "WindowMenu.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QGuiApplication>
#include <QtQml/qqml.h>

#ifdef GOODINPUT_WAYLAND_MENU
#include <qpa/qplatformwindow_p.h>
#include <wayland-client-core.h>
struct xdg_toplevel;
#endif

WindowMenu::WindowMenu(QObject *parent)
    : QObject(parent)
{
    if (QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface())
        m_namedElsewhere = bus->isServiceRegistered(QStringLiteral("co.goodinput.Kadunce"));
}

bool WindowMenu::open(QQuickWindow *window, qreal x, qreal y) const
{
#ifdef GOODINPUT_WAYLAND_MENU
    auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    auto *surface = window ? window->nativeInterface<QNativeInterface::Private::QWaylandWindow>() : nullptr;
    auto *toplevel = surface ? reinterpret_cast<wl_proxy *>(surface->surfaceRole<xdg_toplevel>()) : nullptr;
    if (!app || !toplevel || !app->lastInputSeat())
        return false;
    // xdg_toplevel.show_window_menu(seat, serial, x, y), the fifth request of
    // a protocol that never renumbers one.
    constexpr uint32_t ShowWindowMenu = 4;
    wl_proxy_marshal_flags(toplevel, ShowWindowMenu, nullptr, wl_proxy_get_version(toplevel), 0,
                           app->lastInputSeat(), app->lastInputSerial(), int(x), int(y));
    return true;
#else
    Q_UNUSED(window)
    Q_UNUSED(x)
    Q_UNUSED(y)
    return false;
#endif
}

// Qt Quick holds a finger's moves back until the window next draws. After a
// busy moment that can be longer than a quick drag lasts, so the bar hears of
// the drag only as the finger lifts, too late to carry the window. With this
// the app hears of every move as it comes. Qt reads the switch once, at the
// first touch of a Qt Quick window, so it is set for that touch alone and no
// program the app starts inherits it.
class EveryTouchMove final : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::TouchBegin && qobject_cast<QQuickWindow *>(watched)) {
            qApp->removeEventFilter(this);
            qputenv("QML_NO_TOUCH_COMPRESSION", "1");
            QMetaObject::invokeMethod(this, [] { qunsetenv("QML_NO_TOUCH_COMPRESSION"); }, Qt::QueuedConnection);
        }
        return false;
    }
};

static void startTopBar()
{
    qmlRegisterSingletonType<WindowMenu>("co.goodinput.topbar", 1, 0, "WindowMenu",
                                         [](QQmlEngine *, QJSEngine *) { return new WindowMenu; });
    qApp->installEventFilter(new EveryTouchMove(qApp));
}
Q_COREAPP_STARTUP_FUNCTION(startTopBar)
