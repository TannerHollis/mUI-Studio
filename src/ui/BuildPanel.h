// SPDX-License-Identifier: GPL-3.0-only
// The Build Output pane: what the exporter did, and how full each memory is.
#pragma once

#include <QPlainTextEdit>
#include <QWidget>

#include "core/BundleBuilder.h"
#include "core/Exporter.h"
#include "core/StaticExporter.h"

// A bar for each memory, filled to the size of what it holds. GUI thread only.
class MemoryMapView : public QWidget {
    Q_OBJECT
public:
    explicit MemoryMapView(QWidget *parent = nullptr);
    // Shows the memories of a report.
    void setReport(const ExportReport &report);
    QSize sizeHint() const override { return QSize(320, 120); }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    ExportReport m_report;
};

// The log and the memory bars. GUI thread only.
class BuildPanel : public QWidget {
    Q_OBJECT
public:
    explicit BuildPanel(QWidget *parent = nullptr);
    // Shows what a resource build did: the log, the errors and warnings, and the bars.
    void showReport(const ExportReport &report);
    // Shows what a C export did: the files, and the functions that you write.
    void showStaticReport(const StaticExportReport &report);
    // Shows what Build Bundle did: the blocks and their addresses, and the files.
    void showBundleReport(const BundleReport &report);
    // Empties the log and the bars.
    void clear();

private:
    QPlainTextEdit *m_log;
    MemoryMapView *m_map;
};
