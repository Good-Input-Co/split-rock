// SPDX-License-Identifier: GPL-2.0-or-later
#include "desktop/Scenes.h"

#include <QFile>
#include <QHash>
#include <QPainter>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace splitrock {

namespace {

using Colours = QHash<QByteArray, QByteArray>;

// Sky, lake, rock, snow, ground, pines, lit windows and lamplight, by day, in
// the evening and at night; go and bm are how strongly lamps glow and the
// lighthouse shines.
const Colours &hourColours(const QString &hour)
{
    static const Colours day{{"s1", "#8FC4E4"}, {"s2", "#C4E1F0"}, {"sun", "#FFE1A1"}, {"cl", "#F8F8FF"}, {"hl", "#7FA9C4"},
                             {"lk", "#4F8FBE"}, {"rp", "#86B8DB"}, {"rk", "#A3989C"}, {"rd", "#82777F"}, {"rf", "#938890"},
                             {"sw", "#F8F8FF"}, {"gn", "#DCE6F2"}, {"g2", "#EEF3FA"}, {"pn", "#2C6A47"}, {"pd", "#1D4D32"},
                             {"wn", "#BFDDEE"}, {"lt", "#F6EBD6"}, {"go", "0"}, {"bm", "0"}};
    static const Colours evening{{"s1", "#C77F95"}, {"s2", "#F6B48A"}, {"sun", "#FFD37A"}, {"cl", "#F7C9AE"}, {"hl", "#8D6A97"},
                                 {"lk", "#8A6FA3"}, {"rp", "#E8A98F"}, {"rk", "#8A6A7C"}, {"rd", "#6B5168"}, {"rf", "#7A5E72"},
                                 {"sw", "#F3D6D0"}, {"gn", "#D9AEB4"}, {"g2", "#EBC8C2"}, {"pn", "#2F5650"}, {"pd", "#203D3D"},
                                 {"wn", "#FFD98A"}, {"lt", "#FFEDB8"}, {"go", "1"}, {"bm", "0.32"}};
    static const Colours night{{"s1", "#142340"}, {"s2", "#1F3560"}, {"sun", "#F4EFDC"}, {"cl", "#2A4370"}, {"hl", "#1A2D50"},
                               {"lk", "#1B3358"}, {"rp", "#3A5C8E"}, {"rk", "#39426A"}, {"rd", "#2A3152"}, {"rf", "#323A5E"},
                               {"sw", "#8FA6CF"}, {"gn", "#4C6596"}, {"g2", "#5C76A8"}, {"pn", "#173A3A"}, {"pd", "#0F2A2E"},
                               {"wn", "#FFD98A"}, {"lt", "#FFEDB8"}, {"go", "1"}, {"bm", "0.42"}};
    return hour == QLatin1String("night") ? night : hour == QLatin1String("evening") ? evening : day;
}

// The ground and the pines with no snow on them.
const Colours &greenColours(const QString &hour)
{
    static const Colours day{{"gn", "#5BA67B"}, {"g2", "#75B98F"}, {"pn", "#357A52"}, {"pd", "#23593A"}};
    static const Colours evening{{"gn", "#7C8E62"}, {"g2", "#94A06C"}};
    static const Colours night{{"gn", "#1F4A44"}, {"g2", "#28584E"}};
    return hour == QLatin1String("night") ? night : hour == QLatin1String("evening") ? evening : day;
}

double number(const QByteArray &tag, const char *name)
{
    const QRegularExpression attribute(QStringLiteral("\\s%1=\"(-?[\\d.]+)\"").arg(QLatin1String(name)));
    return attribute.match(QString::fromUtf8(tag)).captured(1).toDouble();
}

} // namespace

SceneProvider::SceneProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QByteArray SceneProvider::coloured(QByteArray drawing, const QString &hour, const QString &season)
{
    const bool snow = season == QLatin1String("winter");
    Colours colours = hourColours(hour);
    if (!snow)
        colours.insert(greenColours(hour));
    for (auto it = colours.cbegin(); it != colours.cend(); ++it)
        drawing.replace("var(--" + it.key() + ')', it.value());
    drawing.replace(snow ? "class=\"su" : "class=\"sn", snow ? "display=\"none\" class=\"su" : "display=\"none\" class=\"sn");
    return drawing;
}

QImage SceneProvider::draw(const QByteArray &drawing, const QRectF &part, const QSize &pixels)
{
    QImage image(pixels, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const double scale = pixels.width() / part.width();
    // Some shapes, read with the picture format Qt already loads for icons.
    const auto shapes = [&painter](const QByteArray &body, const QRectF &from, const QRect &to) {
        if (body.trimmed().isEmpty() || to.isEmpty())
            return;
        const QByteArray whole = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + QByteArray::number(to.width()) + "\" height=\""
            + QByteArray::number(to.height()) + "\" viewBox=\"" + QByteArray::number(from.x(), 'f', 4) + ' ' + QByteArray::number(from.y(), 'f', 4) + ' '
            + QByteArray::number(from.width(), 'f', 4) + ' ' + QByteArray::number(from.height(), 'f', 4) + "\" preserveAspectRatio=\"none\">" + body + "</svg>";
        painter.drawImage(to.topLeft(), QImage::fromData(whole, "svg"));
    };
    const qsizetype start = drawing.indexOf('>', drawing.indexOf("<svg")) + 1;
    const QByteArray body = drawing.mid(start, drawing.lastIndexOf("</svg>") - start);
    const QRect all(QPoint(), pixels);
    qsizetype at = 0;
    for (;;) {
        const qsizetype window = body.indexOf("<svg", at);
        shapes(body.mid(at, window < 0 ? -1 : window - at), part, all);
        if (window < 0)
            break;
        const qsizetype open = body.indexOf('>', window) + 1;
        const qsizetype end = body.indexOf("</svg>", open);
        // A window that is never closed ends the drawing.
        if (open <= window || end < 0)
            break;
        const QByteArray tag = body.mid(window, open - window);
        const QRectF hole(number(tag, "x"), number(tag, "y"), number(tag, "width"), number(tag, "height"));
        const QRect onScreen = QRectF((hole.x() - part.x()) * scale, (hole.y() - part.y()) * scale, hole.width() * scale, hole.height() * scale)
                                   .toAlignedRect();
        const QRect seen = onScreen & all;
        static const QRegularExpression viewBox(QStringLiteral("viewBox=\"(-?[\\d.]+) (-?[\\d.]+) ([\\d.]+) ([\\d.]+)\""));
        const QRegularExpressionMatch box = viewBox.match(QString::fromUtf8(tag));
        if (!seen.isEmpty() && box.hasMatch()) {
            const QRectF view(box.captured(1).toDouble(), box.captured(2).toDouble(), box.captured(3).toDouble(), box.captured(4).toDouble());
            // Fills the window, holding the view's bottom right corner.
            const double inner = std::max(hole.width() / view.width(), hole.height() / view.height()) * scale;
            const QPointF corner(view.right() - (onScreen.right() + 1 - seen.x()) / inner, view.bottom() - (onScreen.bottom() + 1 - seen.y()) / inner);
            shapes(body.mid(open, end - open), QRectF(corner, QSizeF(seen.width() / inner, seen.height() / inner)), seen);
        }
        at = end + 6;
    }
    return image;
}

QImage SceneProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QStringList asked = id.split(QLatin1Char('/'));
    QRectF part;
    if (const QStringList numbers = asked.value(3).split(QLatin1Char(',')); numbers.size() == 4)
        part = QRectF(numbers.at(0).toDouble(), numbers.at(1).toDouble(), numbers.at(2).toDouble(), numbers.at(3).toDouble());
    static const QRegularExpression plain(QStringLiteral("^[a-z-]+$"));
    QFile file(QStringLiteral(":/assets/scenes/%1.svg").arg(asked.value(0)));
    const QSize pixels = requestedSize.isEmpty() ? QSize(int(std::ceil(part.width())), int(std::ceil(part.height()))) : requestedSize;
    // Larger than any screen is a mistake, not a picture.
    if (part.isEmpty() || pixels.width() > 8192 || pixels.height() > 8192 || !plain.match(asked.value(0)).hasMatch() || !file.open(QIODevice::ReadOnly))
        return {};
    if (size)
        *size = pixels;
    return draw(coloured(file.readAll(), asked.value(1), asked.value(2)), part, pixels);
}

} // namespace splitrock
