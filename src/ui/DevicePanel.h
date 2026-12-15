// The Device pane: the frame that the exported code draws on the device, next to the canvas.
//
// It shows one of three pictures at the zoom of the canvas: the canvas, the device, or a map of where they differ,
// with the pixel counts. The pane scrolls with the canvas, so the same spot shows in both. GUI thread only.
#pragma once

#include <QComboBox>
#include <QImage>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QWidget>

#include "core/DeviceCheck.h"
#include "core/FrameDiff.h"

// Paints a frame at a zoom, with the pixels as squares.
class FrameView : public QWidget {
    Q_OBJECT
public:
    explicit FrameView(QWidget *parent = nullptr);
    // Sets the picture and the zoom. A null picture shows a hint.
    void setFrame(const QImage &frame, int zoom);
    void setHint(const QString &text);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QImage m_frame;
    int m_zoom = 1;
    QString m_hint;
};

class DevicePanel : public QWidget {
    Q_OBJECT
public:
    // What the pane shows.
    enum class Mode { Canvas, Device, Difference };

    explicit DevicePanel(QWidget *parent = nullptr);

    // The check that the pane runs. MainWindow gives it requests.
    DeviceCheck *check() { return &m_check; }
    // Starts a check of this request and shows the progress.
    void run(const DeviceCheckRequest &request);
    // Tells the pane what the canvas draws now, for the canvas picture and the difference.
    void setCanvasFrame(const QImage &frame);
    // Sets the zoom of the pictures, from the canvas.
    void setZoom(int zoom);
    // The scroll area, so that the window can keep it in step with the canvas.
    QScrollArea *scrollArea() const { return m_scroll; }
    // The last result, and the counts of how it differs from the canvas.
    const DeviceCheckResult &result() const { return m_result; }
    const FrameDiff::Stats &stats() const { return m_stats; }
    Mode mode() const { return Mode(m_mode->currentIndex()); }
    void setMode(Mode mode) { m_mode->setCurrentIndex(int(mode)); }
    // The text under the pictures.
    QString summary() const { return m_summary->text(); }

signals:
    // The user asked for another check, from the button in the pane.
    void checkRequested();

private:
    void onFinished(const DeviceCheckResult &result);
    void refresh();

    DeviceCheck m_check;
    DeviceCheckResult m_result;
    FrameDiff::Stats m_stats;
    QImage m_canvas, m_map;
    int m_zoom = 1;
    QComboBox *m_mode;
    QPushButton *m_button;
    QProgressBar *m_bar;
    QLabel *m_summary;
    QScrollArea *m_scroll;
    FrameView *m_view;
};
