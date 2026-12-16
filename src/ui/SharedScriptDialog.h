// Edits the two files of a project that every screen shares, both in the typed
// script language: the global script and the board declarations.
#pragma once

#include <QDialog>

class Project;
class QLabel;
class QTabWidget;
class QTimer;
class ScriptEdit;

// Create it and use it from the GUI thread only.
class SharedScriptDialog : public QDialog {
    Q_OBJECT
public:
    explicit SharedScriptDialog(Project *project, QWidget *parent = nullptr);

    ScriptEdit *globalEdit() const { return m_global; }
    ScriptEdit *boardEdit() const { return m_board; }
    // Checks both texts now and marks the problems, without waiting for the typing to stop.
    void checkNow();
    // Writes the files that changed, and records their names in the project. Returns false, and says why,
    // if it can't write one.
    bool save();

    void accept() override;
    void reject() override;

private:
    bool changed() const;

    Project *m_project;
    ScriptEdit *m_global, *m_board;
    QTabWidget *m_tabs;
    QLabel *m_summary;
    QTimer *m_timer;
    QString m_loadedGlobal, m_loadedBoard;
};
