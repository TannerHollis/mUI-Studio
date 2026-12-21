// SPDX-License-Identifier: GPL-3.0-only
// The icon of the program: "m" over "UI". Up to 32 pixels, the sizes of a title bar and a taskbar, it is the mark
// alone, drawn pixel by pixel for 16, 20 and 24, and twice the 16 pixel drawing for 32. Larger sizes are the same mark
// on a cream tile. All are SVG files in resources/icon, and the build renders the same files into the program's .ico, so the
// window and the file agree.
#pragma once

#include <QIcon>
#include <QImage>
#include <QList>
#include <QPainter>
#include <QPixmap>
#include <QString>
#include <QSvgRenderer>

namespace AppIcon {

// The sizes of the .ico, and of the window icon.
inline const QList<int> &sizes()
{
    static const QList<int> list = { 16, 20, 24, 32, 48, 64, 128, 256 };
    return list;
}

inline bool usesSimpleDrawing(int size) { return size <= 32; }

// Draws one size. For 20 and 24 pixels, the simple drawing is the file beside `simpleSvg` whose name ends in "-20" or "-24".
inline QImage render(const QString &fullSvg, const QString &simpleSvg, int size)
{
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QString simple = simpleSvg;
    if ((size == 20 || size == 24) && simple != fullSvg) simple.replace(QLatin1String("-small.svg"), QStringLiteral("-small-%1.svg").arg(size));
    QSvgRenderer renderer(usesSimpleDrawing(size) ? simple : fullSvg);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    renderer.render(&p, QRectF(0, 0, size, size));
    return image;
}

// The window icon, from the files in the program.
inline QIcon icon()
{
    QIcon out;
    for (int s : sizes()) out.addPixmap(QPixmap::fromImage(render(QStringLiteral(":/icon/mui-studio.svg"), QStringLiteral(":/icon/mui-studio-small.svg"), s)));
    return out;
}

}  // namespace AppIcon
