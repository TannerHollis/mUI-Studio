// The Build Output pane: what the exporter did, and how full each memory is.
#pragma once

#include <QPlainTextEdit>
#include <QWidget>

#include "core/Exporter.h"
#include "core/StaticExporter.h"

class MemoryMapView : public QWidget {
    Q_OBJECT
public:
    explicit MemoryMapView(QWidget *parent = nullptr);
    void setReport(const ExportReport &report);
    QSize sizeHint() const override { return QSize(320, 120); }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    ExportReport m_report;
};

class BuildPanel : public QWidget {
    Q_OBJECT
public:
    explicit BuildPanel(QWidget *parent = nullptr);
    void showReport(const ExportReport &report);
    void showStaticReport(const StaticExportReport &report);
    void clear();

private:
    QPlainTextEdit *m_log;
    MemoryMapView *m_map;
};
