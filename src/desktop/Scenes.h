// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QQuickImageProvider>
#include <QRectF>

namespace splitrock {

// The Helpers' pictures: flat drawings in assets/scenes, in the colours of
// the hour and the season (docs/LOOK.md). One layer of a picture is
//
//   image://scene/<file>/<hour>/<season>/<x>,<y>,<width>,<height>
//
// with the part of the drawing to show in the drawing's own units, so a wide
// or a tall window shows more of the room instead of stretching it, and
// sourceSize for how many pixels to draw it in.
//
// A drawing names a colour that changes as var(--name). A shape of class
// "sn" is snow, and one of class "su" stands where there is none. A nested
// <svg> at the top level is a window onto the lake: it is cut at its own
// edges, which Qt's reader does not do by itself.
class SceneProvider : public QQuickImageProvider
{
public:
    SceneProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

    // The drawing with its colours filled in.
    static QByteArray coloured(QByteArray drawing, const QString &hour, const QString &season);
    static QImage draw(const QByteArray &drawing, const QRectF &part, const QSize &pixels);
};

} // namespace splitrock
