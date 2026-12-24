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

static void registerWindowMenu()
{
    qmlRegisterSingletonType<WindowMenu>("co.goodinput.topbar", 1, 0, "WindowMenu",
                                         [](QQmlEngine *, QJSEngine *) { return new WindowMenu; });
}
Q_COREAPP_STARTUP_FUNCTION(registerWindowMenu)
