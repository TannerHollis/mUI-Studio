// SPDX-License-Identifier: GPL-3.0-only
// Project > Test Board Events: raise the events that the board declarations list, and see what the scripts of a
// screen do with them.
#pragma once

#include <QDialog>
#include <QList>
#include <memory>

#include "core/EventTester.h"

class Project;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

class EventTestDialog : public QDialog {
    Q_OBJECT
public:
    // Starts with `screen`. The project must stay open while the dialog exists.
    EventTestDialog(const Project &project, const QString &screen, QWidget *parent = nullptr);

    // The test that runs, or null if the scripts did not start.
    EventTester *tester() const { return m_tester.get(); }

private:
    void restart();             // compiles again and starts the chosen screen from its file
    void listEvents();          // the board events, and the elements to click
    void chooseEvent();         // one field for each parameter
    void raise();
    void refresh();             // the log and the picture

    const Project &m_project;
    std::unique_ptr<EventTester> m_tester;
    QComboBox *m_screen, *m_event;
    QWidget *m_fields;
    QList<QLineEdit *> m_values;
    QPushButton *m_raise;
    QLabel *m_picture, *m_problem;
    QPlainTextEdit *m_log;
};
