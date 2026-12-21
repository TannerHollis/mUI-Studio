// SPDX-License-Identifier: GPL-3.0-only
#include "ui/BuildPanel.h"

#include <QDir>
#include <QHBoxLayout>
#include <QPainter>
#include <QSplitter>

#include "ui/ProjectDialogs.h"
#include "ui/Theme.h"

MemoryMapView::MemoryMapView(QWidget *parent) : QWidget(parent) {}

void MemoryMapView::setReport(const ExportReport &r)
{
    m_report = r;
    update();
}

void MemoryMapView::paintEvent(QPaintEvent *)
{
    const ThemeColors &c = Theme::colors();
    QPainter p(this);
    p.fillRect(rect(), c.window);
    p.setRenderHint(QPainter::Antialiasing, false);
    int y = 10;
    for (const MemoryUse &m : m_report.memories) {
        const double frac = m.capacity ? double(m.used) / m.capacity : 0;
        p.setPen(c.text);
        p.drawText(QRect(12, y, width() - 24, 16), Qt::AlignLeft | Qt::AlignVCenter,
                   QStringLiteral("%1   0x%2").arg(m.name, QStringLiteral("%1").arg(m.base, 8, 16, QLatin1Char('0')).toUpper()));
        p.setPen(m.overflow() ? c.error : c.textDim);
        p.drawText(QRect(12, y, width() - 24, 16), Qt::AlignRight | Qt::AlignVCenter,
                   QStringLiteral("%1 of %2").arg(ProjectUi::formatSize(m.used), ProjectUi::formatSize(m.capacity)));
        const QRect bar(12, y + 20, width() - 24, 8);
        p.fillRect(bar, c.border);
        QRect fill = bar;
        fill.setWidth(int(bar.width() * qMin(1.0, frac)));
        p.fillRect(fill, m.overflow() ? c.error : frac > 0.9 ? c.warning : c.accent);
        y += 44;
    }
    if (m_report.memories.isEmpty()) {
        p.setPen(c.textDim);
        p.drawText(rect().adjusted(12, 10, -12, -10), Qt::AlignTop | Qt::TextWordWrap,
                   tr("Build the resources to see how full each memory is."));
    }
}

BuildPanel::BuildPanel(QWidget *parent) : QWidget(parent)
{
    m_log = new QPlainTextEdit;
    m_log->setReadOnly(true);
    m_log->setFrameShape(QFrame::NoFrame);
    QFont mono("Cascadia Mono");
    mono.setStyleHint(QFont::Monospace);
    mono.setPointSizeF(9);
    m_log->setFont(mono);
    m_map = new MemoryMapView;
    auto *split = new QSplitter(Qt::Horizontal);
    split->addWidget(m_log);
    split->addWidget(m_map);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    auto *l = new QHBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(split);
}

void BuildPanel::clear()
{
    m_log->clear();
    m_map->setReport({});
}

void BuildPanel::showReport(const ExportReport &r)
{
    m_log->clear();
    for (const QString &s : r.log) m_log->appendPlainText(s);
    for (const QString &s : r.warnings) m_log->appendPlainText(tr("warning: ") + s);
    for (const QString &s : r.errors) m_log->appendPlainText(tr("error: ") + s);
    m_log->appendPlainText(r.ok ? tr("\nBuild succeeded. Program each .bin at its base address.")
                                : tr("\nBuild failed."));
    m_map->setReport(r);
}

void BuildPanel::showBundleReport(const BundleReport &r)
{
    m_log->clear();
    if (!r.outputDir.isEmpty()) m_log->appendPlainText(tr("Building the bundle in %1").arg(QDir::toNativeSeparators(r.outputDir)));
    for (const BundleBlock &b : r.blocks)
        m_log->appendPlainText(b.memory.isEmpty() ? tr("  %1: %2 bytes").arg(b.file).arg(b.size)
                                                  : tr("  %1: %2 bytes, at 0x%3 in %4").arg(b.file).arg(b.size).arg(b.address, 8, 16, QLatin1Char('0')).arg(b.memory));
    for (const QString &f : r.files) m_log->appendPlainText(tr("wrote %1").arg(f));
    for (const QString &s : r.warnings) m_log->appendPlainText(tr("warning: ") + s);
    for (const QString &s : r.errors) m_log->appendPlainText(tr("error: ") + s);
    if (!r.needs.isEmpty()) m_log->appendPlainText(QStringLiteral("\n") + r.needs.join(QLatin1Char(0x0a)));
    m_log->appendPlainText(r.ok ? tr("\nBuild succeeded.") : tr("\nBuild failed."));
    m_map->setReport(ExportReport());
}

void BuildPanel::showStaticReport(const StaticExportReport &r)
{
    m_log->clear();
    if (!r.outputDir.isEmpty()) m_log->appendPlainText(tr("Exporting C code to %1").arg(QDir::toNativeSeparators(r.outputDir)));
    for (const QString &f : r.files) m_log->appendPlainText(QStringLiteral("  ") + f);
    for (const QString &s : r.warnings) m_log->appendPlainText(tr("warning: ") + s);
    for (const QString &s : r.errors) m_log->appendPlainText(tr("error: ") + s);
    if (!r.needs.isEmpty()) m_log->appendPlainText(QStringLiteral("\n") + r.needs.join(QLatin1Char(0x0a)));
    if (r.ok) {
        m_log->appendPlainText(tr("\nExport succeeded."));
        if (!r.hooks.isEmpty())
            m_log->appendPlainText(tr("Write the functions in ui_hooks.h before you link."));
    } else {
        m_log->appendPlainText(tr("\nExport failed."));
    }
    m_map->setReport(ExportReport());
}
