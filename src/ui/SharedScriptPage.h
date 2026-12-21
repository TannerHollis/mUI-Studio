// SPDX-License-Identifier: GPL-3.0-only
// One of the two files that every screen shares, as a page of the tab strip: the global script or the board
// declarations. The page keeps the text until you save, as a screen keeps its changes, and the editor has its own
// Undo and Redo, because the history of a screen does not cover a file.
#pragma once

#include <QWidget>

class Project;
class QLabel;
class QTimer;
class ScriptEdit;
class ScriptFindBar;

class SharedScriptPage : public QWidget {
    Q_OBJECT
public:
    enum class Kind { Global, Board };

    SharedScriptPage(Project *project, Kind kind, QWidget *parent = nullptr);

    Kind kind() const { return m_kind; }
    ScriptEdit *editor() const { return m_edit; }
    ScriptFindBar *findBar() const { return m_find; }
    // The other file of the pair, whose text the check needs too.
    void setPeer(SharedScriptPage *peer) { m_peer = peer; }
    // What a new file starts with: comments only, so that it declares and defines nothing.
    static QString starterText(Kind kind);
    // The name that the tab shows.
    QString title() const;
    // The text in the editor.
    QString text() const;
    // True if the text differs from the file.
    bool isModified() const;
    // Reads the file again and drops the changes. The project has another file now, or a new project opened.
    void reload();
    // Checks the text now, and marks the problems, without waiting for the typing to stop.
    void checkNow();
    // Writes the file, if it changed, and records its name in the project. Returns false, and says why, if it can't.
    bool save();

signals:
    void modifiedChanged();

private:
    QString fileName() const;           // the name in the project, or the one that a new file gets
    Project *m_project;
    Kind m_kind;
    SharedScriptPage *m_peer = nullptr;
    ScriptEdit *m_edit;
    ScriptFindBar *m_find;
    QLabel *m_summary;
    QTimer *m_timer;
    QString m_loaded;
    bool m_wasModified = false;
};
