#include "ui/DevicePanel.h"

#include <QHBoxLayout>
#include <QPainter>
#include <QVBoxLayout>

#include "ui/Theme.h"

FrameView::FrameView(QWidget *parent) : QWidget(parent) {}

void FrameView::setFrame(const QImage &frame, int zoom)
{
    m_frame = frame;
    m_zoom = qMax(1, zoom);
    updateGeometry();
    resize(sizeHint());
    update();
}

void FrameView::setHint(const QString &text)
{
    m_hint = text;
    update();
}

QSize FrameView::sizeHint() const
{
    return m_frame.isNull() ? QSize(200, 120) : m_frame.size() * m_zoom + QSize(24, 24);
}

void FrameView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), Theme::colors().workspace);
    if (m_frame.isNull()) {
        p.setPen(Theme::colors().textDim);
        p.drawText(rect().adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap, m_hint);
        return;
    }
    const QRect target(QPoint(12, 12), m_frame.size() * m_zoom);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(target, m_frame);
}

DevicePanel::DevicePanel(QWidget *parent) : QWidget(parent)
{
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    auto *top = new QHBoxLayout;
    top->setContentsMargins(8, 6, 8, 6);
    m_mode = new QComboBox;
    m_mode->addItems({ tr("Canvas"), tr("Device"), tr("Difference") });
    m_mode->setCurrentIndex(int(Mode::Device));
    m_mode->setToolTip(tr("What to show: the canvas, the frame from the device, or a map of the pixels that differ."));
    m_button = new QPushButton(tr("Check"));
    m_button->setToolTip(tr("Check against device (F9)"));
    top->addWidget(m_mode, 1);
    top->addWidget(m_button);
    l->addLayout(top);
    m_bar = new QProgressBar;
    m_bar->setTextVisible(true);
    m_bar->setRange(0, 100);
    m_bar->setMaximumHeight(14);
    m_bar->hide();
    l->addWidget(m_bar);
    m_scroll = new QScrollArea;
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_view = new FrameView;
    m_view->setHint(tr("Choose “Check against device” to draw this screen with the exported code, the way the device does."));
    m_scroll->setWidget(m_view);
    m_scroll->setWidgetResizable(true);
    l->addWidget(m_scroll, 1);
    m_summary = new QLabel;
    m_summary->setObjectName("dockHint");
    m_summary->setWordWrap(true);
    m_summary->setContentsMargins(8, 4, 8, 6);
    m_summary->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->addWidget(m_summary);

    connect(m_mode, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
    connect(m_button, &QPushButton::clicked, this, &DevicePanel::checkRequested);
    connect(&m_check, &DeviceCheck::progress, this, [this](const QString &step, int percent) {
        m_bar->setFormat(step);
        m_bar->setValue(percent);
    });
    connect(&m_check, &DeviceCheck::finished, this, &DevicePanel::onFinished);
}

void DevicePanel::run(const DeviceCheckRequest &request)
{
    m_bar->setValue(0);
    m_bar->setFormat(tr("Starting"));
    m_bar->show();
    m_summary->setText(tr("Checking…"));
    m_check.start(request);
}

void DevicePanel::setCanvasFrame(const QImage &frame)
{
    m_canvas = frame;
    if (m_result.ok()) {
        m_stats = FrameDiff::compare(m_canvas, m_result.frame);
        m_map = FrameDiff::map(m_canvas, m_result.frame);
    }
    refresh();
}

void DevicePanel::setZoom(int zoom)
{
    m_zoom = qMax(1, zoom);
    refresh();
}

void DevicePanel::onFinished(const DeviceCheckResult &result)
{
    if (result.status == DeviceCheckResult::Status::Cancelled && m_check.running()) return;     // another check took over
    m_bar->hide();
    m_result = result;
    if (result.ok()) {
        m_stats = FrameDiff::compare(m_canvas, result.frame);
        m_map = FrameDiff::map(m_canvas, result.frame);
    } else {
        m_stats = {};
        m_map = QImage();
    }
    refresh();
}

void DevicePanel::refresh()
{
    if (!m_result.ok()) {
        m_view->setFrame(mode() == Mode::Canvas ? m_canvas : QImage(), m_zoom);
        if (m_result.status != DeviceCheckResult::Status::Cancelled || !m_result.message.isEmpty()) {
            m_view->setHint(m_result.message.isEmpty() ? tr("No device frame yet.") : m_result.message);
            m_summary->setText(m_result.message);
        }
        return;
    }
    const QImage &shown = mode() == Mode::Canvas ? m_canvas : mode() == Mode::Device ? m_result.frame : m_map;
    m_view->setFrame(shown, m_zoom);
    const QString how = m_result.fromCache ? tr("from the cache") : tr("built in %1 s").arg(m_result.milliseconds / 1000.0, 0, 'f', 1);
    if (!m_stats.sameSize) m_summary->setText(tr("The canvas and the device frame have different sizes (%1).").arg(how));
    else if (m_stats.different == 0) m_summary->setText(tr("The device draws the same as the canvas: 0 of %1 pixels differ (%2).").arg(m_stats.pixels).arg(how));
    else m_summary->setText(tr("%1 of %2 pixels differ (%3%), by up to %4 of 255 in a channel (%5). %6")
                                .arg(m_stats.different).arg(m_stats.pixels).arg(m_stats.percent(), 0, 'f', 2).arg(m_stats.maxDelta).arg(how, m_result.compiler));
}
