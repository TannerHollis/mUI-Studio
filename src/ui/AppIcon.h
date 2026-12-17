// The icon of the program. The full drawing is for 32 pixels and up. At 16 and 24 pixels, the sizes of a title bar
// and of a small taskbar, it blurs, so a mark of "m" over "UI" takes its place, drawn pixel by pixel for each of
// the two. All are SVG files in resources/icon, and the build renders the same files into the program's .ico, so the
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
    static const QList<int> list = { 16, 24, 32, 48, 64, 128, 256 };
    return list;
}

inline bool usesSimpleDrawing(int size) { return size <= 24; }

// Draws one size. For 24 pixels, the simple drawing is the file beside `simpleSvg` whose name ends in "-24". The result has a transparent margin outside the tile.
inline QImage render(const QString &fullSvg, const QString &simpleSvg, int size)
{
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QString simple = simpleSvg;
    if (size == 24 && simple != fullSvg) simple.replace(QLatin1String("-small.svg"), QLatin1String("-small-24.svg"));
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
    for (int s : sizes()) out.addPixmap(QPixmap::fromImage(render(QStringLiteral(":/icon/mgui-studio.svg"), QStringLiteral(":/icon/mgui-studio-small.svg"), s)));
    return out;
}

}  // namespace AppIcon
