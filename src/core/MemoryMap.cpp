#include "core/MemoryMap.h"

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QCoreApplication>
#include <QSet>
#include <QTemporaryDir>

#include "core/Exporter.h"

extern "C" {
#include "mui_rt_pack.h"
}

namespace {

quint32 alignUp(quint32 v, quint32 a) { return a ? (v + a - 1) / a * a : v; }

QString absolute(const MapInput &in, const QString &path)
{
    return QDir::cleanPath(QFileInfo(path).isAbsolute() ? path : QDir(in.baseDir).filePath(path));
}

}  // namespace

MapInput MapInput::of(const Project &p)
{
    MapInput in;
    in.memories = p.memories;
    in.resources = p.resources;
    in.screens = p.screens;
    for (const QString &s : p.screens) in.screenDocs.insert(s, p.screenXml(s));
    in.documentMemory = p.documentMemory;
    in.packDocuments = p.packDocuments;
    in.bakerFormat = p.display.bakerFormat();
    in.baseDir = p.dir();
    return in;
}

MemoryMap &MemoryMap::instance()
{
    static MemoryMap map;
    return map;
}

QString MemoryMap::key(const MapInput &in, const Resource &r) const
{
    const QFileInfo f(absolute(in, r.source));
    const QFileInfo baker(Exporter::bakerPath());
    const QStringList args = Exporter::bakerArguments(r, f.absoluteFilePath(), in.bakerFormat, QString(), QString());
    return args.join(QLatin1Char('\x1f')) + QLatin1Char('\x1e') + QString::number(f.lastModified().toMSecsSinceEpoch()) + QLatin1Char('/') +
           QString::number(f.size()) + QLatin1Char('\x1e') + baker.absoluteFilePath() + QString::number(baker.lastModified().toMSecsSinceEpoch());
}

void MemoryMap::start(const MapInput &in, const Resource &r, const QString &k)
{
    const QString baker = Exporter::bakerPath();
    if (!QFileInfo::exists(baker)) {
        m_sizes.insert(k, { false, 0, tr("The baker isn't there: %1").arg(baker) });
        return;
    }
    if (!QFileInfo::exists(absolute(in, r.source))) {
        m_sizes.insert(k, { false, 0, tr("The file is missing: %1").arg(r.source) });
        return;
    }
    m_pending.insert(k);
    auto *dir = new QTemporaryDir;
    auto *p = new QProcess(this);
    const QString bin = dir->filePath(QStringLiteral("a.bin"));
    connect(p, &QProcess::finished, this, [=](int code, QProcess::ExitStatus st) {
        Size s;
        if (st == QProcess::NormalExit && code == 0) {
            s.known = true;
            s.bytes = quint32(QFileInfo(bin).size());
        } else {
            s.error = QString::fromLocal8Bit(p->readAllStandardOutput() + p->readAllStandardError()).trimmed();
            if (s.error.isEmpty()) s.error = tr("The baker failed.");
        }
        m_sizes.insert(k, s);
        m_pending.remove(k);
        p->deleteLater();
        delete dir;
        emit sizesChanged();
    });
    connect(p, &QProcess::errorOccurred, this, [=](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        m_sizes.insert(k, { false, 0, tr("The baker didn't start.") });
        m_pending.remove(k);
        p->deleteLater();
        delete dir;
        emit sizesChanged();
    });
    p->start(baker, Exporter::bakerArguments(r, absolute(in, r.source), in.bakerFormat, dir->filePath(QStringLiteral("a.c")), bin));
}

QList<MapMemory> MemoryMap::plan(const MapInput &in)
{
    QList<MapMemory> out;
    for (const MemoryRegion &m : in.memories) {
        MapMemory mm;
        mm.name = m.name;
        mm.base = m.base;
        mm.capacity = m.size;
        quint32 pos = 0;
        quint32 end = 0;
        auto put = [&](MapEntry e) {
            pos = alignUp(pos, m.align);
            e.address = m.base + pos;
            if (e.pending) mm.pending = true;
            else {
                pos += e.size;
                end = qMax(end, pos);
            }
            mm.entries << e;
        };
        for (const Resource &r : in.resources) {
            if (r.memory != m.name) continue;
            MapEntry e;
            e.kind = r.kind == Resource::Kind::Font ? MapEntry::Font : MapEntry::Image;
            e.name = r.name;
            if (r.kind == Resource::Kind::Data) {             // nothing to bake: the file is the asset
                e.kind = MapEntry::Data;
                const QFileInfo file(QDir(in.baseDir).absoluteFilePath(r.source));
                e.size = quint32(file.size()) + 4;          // its CRC follows it
                if (!file.exists()) e.error = QObject::tr("The file is missing.");
                put(e);
                continue;
            }
            const QString k = key(in, r);
            if (!m_sizes.contains(k) && !m_pending.contains(k)) start(in, r, k);
            const Size s = m_sizes.value(k);
            e.size = s.bytes;
            e.error = s.error;
            e.pending = !s.known;
            put(e);
        }
        if (m.name == in.documentMemory) {
            for (const QString &screen : in.screens) {
                MapEntry e;
                e.kind = MapEntry::Document;
                e.name = screen;
                const QByteArray doc = in.screenDocs.value(screen).toUtf8();
                e.size = quint32(doc.size());
                if (in.packDocuments) {
                    QByteArray packed(int(mui_rt_pack_bound(size_t(doc.size()))), 0);
                    const size_t n = mui_rt_pack(reinterpret_cast<const uint8_t *>(doc.constData()), size_t(doc.size()),
                                                 reinterpret_cast<uint8_t *>(packed.data()), 10);
                    if (n) e.size = quint32(n);
                }
                put(e);
            }
        }
        mm.used = end;
        out << mm;
    }
    return out;
}

bool MemoryMap::waitUntilSettled(int timeoutMs)
{
    QElapsedTimer t;
    t.start();
    while (!m_pending.isEmpty()) {
        if (t.elapsed() > timeoutMs) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return true;
}
