// SPDX-License-Identifier: GPL-3.0-only
#include "ui/EventTestDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "core/Project.h"
#include "render/Renderer.h"

EventTestDialog::EventTestDialog(const Project &project, const QString &screen, QWidget *parent) : QDialog(parent), m_project(project)
{
    setWindowTitle(tr("Test Board Events"));
    auto *all = new QVBoxLayout(this);
    auto *top = new QFormLayout;
    m_screen = new QComboBox;
    m_screen->setObjectName("testScreen");
    for (const QString &rel : project.screens) m_screen->addItem(rel);
    m_screen->setCurrentIndex(qMax(0, m_screen->findText(screen)));
    m_event = new QComboBox;
    m_event->setObjectName("testEvent");
    top->addRow(tr("Screen"), m_screen);
    top->addRow(tr("Event"), m_event);
    all->addLayout(top);
    m_fields = new QWidget;
    all->addWidget(m_fields);
    m_raise = new QPushButton(tr("&Raise Event"));
    m_raise->setObjectName("testRaise");
    auto *again = new QPushButton(tr("Re&start Screen"));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    buttons->addButton(m_raise, QDialogButtonBox::ActionRole);
    buttons->addButton(again, QDialogButtonBox::ResetRole);
    m_problem = new QLabel;
    m_problem->setObjectName("testProblem");
    m_problem->setWordWrap(true);
    m_picture = new QLabel;
    m_picture->setAlignment(Qt::AlignCenter);
    m_log = new QPlainTextEdit;
    m_log->setObjectName("testLog");
    m_log->setReadOnly(true);
    m_log->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_log->setPlaceholderText(tr("What the scripts do: board calls, print, and screen changes."));
    all->addWidget(m_problem);
    all->addWidget(m_picture);
    all->addWidget(m_log, 1);
    all->addWidget(buttons);
    resize(480, 620);

    connect(m_screen, &QComboBox::currentIndexChanged, this, &EventTestDialog::restart);
    connect(m_event, &QComboBox::currentIndexChanged, this, &EventTestDialog::chooseEvent);
    connect(m_raise, &QPushButton::clicked, this, &EventTestDialog::raise);
    connect(again, &QPushButton::clicked, this, &EventTestDialog::restart);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    restart();
}

void EventTestDialog::restart()
{
    m_tester = std::make_unique<EventTester>();
    QString error;
    const bool ok = m_tester->load(m_project, m_screen->currentText(), &error);
    if (!ok) m_tester.reset();
    listEvents();
    if (ok && !m_event->count())
        error = tr("There is nothing to raise. Give an element an On click script, or add a board event, such as: event void alarm(int code);");
    m_problem->setText(error);
    m_problem->setVisible(!error.isEmpty());
    chooseEvent();
    if (m_tester) m_tester->setRects(Renderer::instance().render(m_tester->screen()).rects);
    refresh();
}

// A board event has no data in the list, and a click has the element's uid.
void EventTestDialog::listEvents()
{
    const QString was = m_event->currentText();
    m_event->blockSignals(true);
    m_event->clear();
    if (m_tester) {
        for (const EventTester::Event &e : m_tester->events()) m_event->addItem(e.name);
        for (const EventTester::Click &c : m_tester->clickable()) m_event->addItem(tr("click: %1").arg(c.label), c.uid);
    }
    m_event->setCurrentIndex(qMax(0, m_event->findText(was)));
    m_event->blockSignals(false);
}

void EventTestDialog::chooseEvent()
{
    delete m_fields->layout();
    qDeleteAll(m_fields->findChildren<QWidget *>(Qt::FindDirectChildrenOnly));
    m_values.clear();
    auto *form = new QFormLayout(m_fields);
    form->setContentsMargins(0, 0, 0, 0);
    bool can = m_tester && m_event->currentData().isValid();       // a click takes no values
    if (m_tester && !can && m_event->currentIndex() >= 0) {
        const EventTester::Event e = m_tester->events().at(m_event->currentIndex());
        can = e.testable;
        for (const EventTester::Param &p : e.params) {
            auto *edit = new QLineEdit;
            const QString type = p.letter == 'f' ? "float" : p.letter == 'c' ? "char" : p.letter == 'b' ? "bool" : "int";
            edit->setPlaceholderText(p.array && p.letter != 'c' ? tr("%1 values, with commas").arg(type) : p.array ? tr("text") : type);
            edit->setText(p.array ? QString() : p.letter == 'b' ? "false" : p.letter == 'c' ? "a" : "0");
            connect(edit, &QLineEdit::returnPressed, this, &EventTestDialog::raise);
            form->addRow(p.name, edit);
            m_values << edit;
        }
        if (!can) form->addRow(new QLabel(tr("This event takes a struct, which you can't type in here.")));
    }
    m_raise->setEnabled(can);
    m_raise->setDefault(can);
}

void EventTestDialog::raise()
{
    if (!m_tester || !m_raise->isEnabled()) return;
    QStringList values;
    for (const QLineEdit *e : std::as_const(m_values)) values << e->text();
    QString error;
    const QVariant clicked = m_event->currentData();
    if (clicked.isValid()) m_tester->click(clicked.toULongLong(), &error);
    else m_tester->fire(m_event->currentText(), values, &error);
    m_tester->setRects(Renderer::instance().render(m_tester->screen()).rects);
    listEvents();
    chooseEvent();
    m_problem->setText(error);
    m_problem->setVisible(!error.isEmpty());
    refresh();
}

void EventTestDialog::refresh()
{
    m_log->setPlainText(m_tester ? m_tester->log().join(QLatin1Char('\n')) : QString());
    m_log->moveCursor(QTextCursor::End);
    if (!m_tester) {
        m_picture->clear();
        return;
    }
    const QImage image = Renderer::instance().render(m_tester->screen()).image;
    const QSize most(440, 300);
    const bool shrink = image.width() > most.width() || image.height() > most.height();
    m_picture->setPixmap(QPixmap::fromImage(shrink ? image.scaled(most, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image));
}
