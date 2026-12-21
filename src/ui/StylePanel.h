// SPDX-License-Identifier: GPL-3.0-only
// Shows the rules of the `<style>` element of the open screen, and sends each edit to the document through its
// undo stack. The canvas draws the classes with the runtime, so a change shows as you type.
#pragma once

#include <QWidget>

class Node;
class QLabel;
class QPlainTextEdit;
class QStackedWidget;
class QTimer;
class Session;

// Create it and use it from the GUI thread only.
class StylePanel : public QWidget {
    Q_OBJECT
public:
    // Shows the rules of the screen of `session`, and follows its selection and its edits.
    explicit StylePanel(Session *session, QWidget *parent = nullptr);

    // The text box that holds the rules.
    QPlainTextEdit *editor() const { return m_edit; }
    // The style element on show, or null.
    Node *style() const;
    // Checks the rules now. The panel also checks a moment after the last change.
    void checkNow();
    // The text of the problems the last check found, one per line.
    QString problemText() const;

signals:
    // The panel wants to be seen, for example because the user selected a style element.
    void showRequested();

private:
    void retarget();
    void typed();
    void addStyle();
    void showText(const QString &text);

    Session *m_session;
    quint64 m_uid = 0;
    bool m_syncing = false;
    QStackedWidget *m_stack;
    QPlainTextEdit *m_edit;
    QLabel *m_title, *m_problems;
    QTimer *m_checkTimer;
};
