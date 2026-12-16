// Shows the text of a <script> element of the open screen, and sends each edit
// to the document through its undo stack, so Undo and Redo work as they do for
// every other change.
//
// It shows the selected script. If something else is selected, it shows the
// script that it showed before, or else the first script of the screen.
#pragma once

#include <QWidget>
#include "core/ScriptIntel.h"

class Node;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTimer;
class ScriptEdit;
class ScriptFindBar;
class Session;

class ScriptPanel : public QWidget {
    Q_OBJECT
public:
    explicit ScriptPanel(Session *session, QWidget *parent = nullptr);

    ScriptEdit *editor() const { return m_edit; }
    ScriptFindBar *findBar() const { return m_find; }
    // The script on show, or null.
    Node *script() const;

signals:
    // The panel wants to be seen, for example because the user selected a script.
    void showRequested();

private:
    void retarget();
    void refreshIds();
    void updateTitle();

public:
    // Checks the script now. The panel also checks a moment after the last change.
    void checkNow();

private:
    void showText(const QString &text);
    void checkTypedScript();
    ScriptIntel::Scope m_scope;             // the elements of the screen
    void typed();
    void addScript();

    Session *m_session;
    quint64 m_uid = 0;
    bool m_syncing = false;
    QStackedWidget *m_stack;
    ScriptEdit *m_edit;
    ScriptFindBar *m_find;
    QLabel *m_title;
    QTimer *m_checkTimer;
    QString m_kind;
    QStringList m_ids;
};
