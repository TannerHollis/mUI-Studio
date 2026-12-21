// SPDX-License-Identifier: GPL-3.0-only
// The scripts of a project in the typed script language, put together for its compiler: the global script, the board
// declarations, the scripts and element ids of each screen, and the templates. The screen bundle and the C export both use it, so
// that they number the screens alike.
#pragma once

#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>

#include "core/Document.h"

extern "C" {
#include "mui/mui_sc.h"
#include "mui_sc_xml.h"
}

// The scripts of type "muis" under `root`, in document order: the name of each, and its text.
QList<QPair<QString, QByteArray>> typedScriptsOf(const Node *root);

// The message for a screen or a template that still has a TinyScript script, or an empty string if it has none.
QString tinyScriptProblem(const Node *root, const QString &where);

class ScriptProgram {
public:
    ScriptProgram() = default;
    ~ScriptProgram();
    ScriptProgram(const ScriptProgram &) = delete;
    ScriptProgram &operator=(const ScriptProgram &) = delete;

    void setGlobal(const QByteArray &text);
    void setBoard(const QByteArray &text) { m_board = text; }
    // The firmware has no `float`, so the compiler refuses it.
    void setNoFloat(bool on) { m_noFloat = on; }
    // The `MUI_RT_SCRIPT_*` bits of the script features that the firmware leaves out. See Targets::scriptWithout().
    void setWithout(quint16 mask) { m_without = mask; }
    const QByteArray &board() const { return m_board; }
    // Adds the scripts of a screen, and the ids of its elements. Returns the screen's number, or 0 if it has no
    // script. Returns -1, and says why in `error`, if there are too many screens or the XML is wrong.
    int addScreen(const QString &name, const QList<QPair<QString, QByteArray>> &scripts, const QByteArray &xml, QString *error);
    // Adds a template, which `add(Name)` copies, with the names of its parts and its scripts. Returns false, and says
    // why in `error`, if the markup is wrong or it doesn't hold exactly one element.
    bool addTemplate(const QString &name, const QList<QPair<QString, QByteArray>> &scripts, const QByteArray &xml, QString *error);
    // The names of the data assets, so that `asset()` with another name is a mistake.
    void setAssets(const QList<QByteArray> &names) { m_assets = names; }
    bool isEmpty() const { return m_units.isEmpty(); }

    // What the compiler takes. It is valid until the program changes.
    mui_sc_input_t input();
    // "unit, line n: message" for one problem that the compiler found.
    QString describe(const mui_sc_diag_t &diag) const;

private:
    struct Unit {
        QByteArray name, text, screenName;
        int screen = 0;
        bool isTemplate = false;        // `screenName` is the template's name
    };
    struct Template {
        QByteArray name;
        char tag[32] = {};
        mui_sc_elements_t parts{};
    };
    QList<Template *> m_templates;
    QList<mui_sc_template_t> m_templateList;
    QList<Unit> m_units;
    bool m_noFloat = false;
    quint16 m_without = 0;
    QByteArray m_board;
    QList<QByteArray> m_assets;
    QList<const char *> m_assetNames;
    int m_screens = 0;
    mui_sc_elements_t m_elements{};
    QList<mui_sc_source_t> m_sources;
    mui_sc_source_t m_boardSource{};
};
