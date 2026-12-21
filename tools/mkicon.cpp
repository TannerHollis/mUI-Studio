// SPDX-License-Identifier: GPL-3.0-only
// Draws the icon of the program for the build:
//
//   studio_mkicon <full.svg> <simple.svg> <out.ico>
//   studio_mkicon <full.svg> <simple.svg> --sheet <out.png>
//
// The first form writes an .ico with a PNG for each size, which Windows reads from Vista on. The second writes a
// picture of every size, on a light and a dark background, so that you can look at the result.
#include <QBuffer>
#include <QFile>
#include <QGuiApplication>
#include <QPainter>

#include "ui/AppIcon.h"

namespace {

void put16(QByteArray &b, quint16 v) { b.append(char(v & 0xFF)); b.append(char(v >> 8)); }
void put32(QByteArray &b, quint32 v) { put16(b, quint16(v & 0xFFFF)); put16(b, quint16(v >> 16)); }

QByteArray ico(const QString &full, const QString &simple)
{
    QList<QByteArray> frames;
    for (int s : AppIcon::sizes()) {
        QByteArray png;
        QBuffer buf(&png);
        buf.open(QIODevice::WriteOnly);
        AppIcon::render(full, simple, s).save(&buf, "PNG");
        frames << png;
    }
    QByteArray out;
    put16(out, 0);
    put16(out, 1);                                  // an icon
    put16(out, quint16(frames.size()));
    quint32 offset = 6 + 16 * quint32(frames.size());
    for (int i = 0; i < frames.size(); ++i) {
        const int s = AppIcon::sizes()[i];
        out.append(char(s >= 256 ? 0 : s));         // 0 means 256
        out.append(char(s >= 256 ? 0 : s));
        out.append(char(0));
        out.append(char(0));
        put16(out, 1);                              // planes
        put16(out, 32);                             // bits per pixel
        put32(out, quint32(frames[i].size()));
        put32(out, offset);
        offset += quint32(frames[i].size());
    }
    for (const QByteArray &f : frames) out.append(f);
    return out;
}

// Each size as the screen shows it, and again enlarged four times without smoothing, on a light ground and a dark one.
// The two largest sizes are shown at 128 pixels. The last column is 32 pixels with the tile, to compare with the mark alone.
void sheet(const QString &full, const QString &simple, const QString &path)
{
    const int pad = 14, zoom = 4;
    int width = pad + 32 * zoom + pad;
    for (int s : AppIcon::sizes()) width += qMax(qMin(s, 128), s <= 64 ? s * zoom : 0) + pad;
    const int row = 64 * zoom + 128 + 3 * pad;
    QImage out(width, row * 2, QImage::Format_ARGB32);
    const QColor grounds[2] = { QColor("#f3f3f3"), QColor("#1e1f22") };
    QPainter p(&out);
    for (int r = 0; r < 2; ++r) {
        p.fillRect(0, r * row, out.width(), row, grounds[r]);
        p.setPen(r ? QColor("#aaaaaa") : QColor("#444444"));
        int x = pad;
        for (int s : AppIcon::sizes()) {
            const QImage img = AppIcon::render(full, simple, s);
            const int shown = qMin(s, 128);
            const int cell = s <= 64 ? s * zoom : shown;
            p.drawImage(QRect(x, r * row + pad, shown, shown), img);
            if (s <= 64) {
                p.drawImage(QRect(x, r * row + 128 + 2 * pad, s * zoom, s * zoom), img.scaled(s * zoom, s * zoom, Qt::IgnoreAspectRatio, Qt::FastTransformation));
            }
            p.drawText(x, r * row + row - 4, QString::number(s));
            x += cell + pad;
        }
        const QImage tiled = AppIcon::render(full, full, 32);
        p.drawImage(QRect(x, r * row + pad, 32, 32), tiled);
        p.drawImage(QRect(x, r * row + 128 + 2 * pad, 32 * zoom, 32 * zoom), tiled.scaled(32 * zoom, 32 * zoom, Qt::IgnoreAspectRatio, Qt::FastTransformation));
        p.drawText(x, r * row + row - 4, QStringLiteral("32 tile"));
    }
    p.end();
    out.save(path);
}

}  // namespace

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    const QStringList a = app.arguments();
    if (a.size() == 4 && a[3].endsWith(".ico")) {
        QFile f(a[3]);
        if (!f.open(QIODevice::WriteOnly)) return 1;
        f.write(ico(a[1], a[2]));
        return 0;
    }
    if (a.size() == 5 && a[3] == "--sheet") {
        sheet(a[1], a[2], a[4]);
        return 0;
    }
    return 2;
}
