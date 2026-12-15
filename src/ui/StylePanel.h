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

class StylePanel : public QWidget {
    Q_OBJECT
public:
    explicit StylePanel(Session *session, QWidget *parent = nullptr);

    QPlainTextEdit *editor() const { return m_edit; }
    // The style element on show, or null.
    Node *style() const;
    // Checks the rules now. The panel also checks a moment after the last change.
    void checkNow();
    // The text of the problems the last check found, one per line.
    QString problemText() const;

signals:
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
