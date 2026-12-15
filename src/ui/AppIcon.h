// The icon of the program. Two drawings make it: the full one for 32 pixels and up, and a simpler one with fewer
// parts for 16 and 24 pixels, where the full one turns to mush. Both are SVG files in resources/icon, and the build
// renders the same files into the program's .ico, so the window and the file agree.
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
    static const QList<int> list = { 16, 24, 32, 48, 64, 128, 256 };
    return list;
}

inline bool usesSimpleDrawing(int size) { return size <= 24; }

// Draws one size from the two files. The result has a transparent margin outside the tile.
inline QImage render(const QString &fullSvg, const QString &simpleSvg, int size)
{
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QSvgRenderer renderer(usesSimpleDrawing(size) ? simpleSvg : fullSvg);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    renderer.render(&p, QRectF(0, 0, size, size));
    return image;
}

// The window icon, from the files in the program.
inline QIcon icon()
{
    QIcon out;
    for (int s : sizes()) out.addPixmap(QPixmap::fromImage(render(QStringLiteral(":/icon/mgui-studio.svg"), QStringLiteral(":/icon/mgui-studio-small.svg"), s)));
    return out;
}

}  // namespace AppIcon
