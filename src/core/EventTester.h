// SPDX-License-Identifier: GPL-3.0-only
// Raises a board event in the scripts of one screen, without a board. The scripts run in the VM that the device
// uses, against a copy of the screen's elements, so that you can draw the screen afterward.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QRect>
#include <QString>
#include <QStringList>
#include <array>
#include <map>
#include <memory>
#include <utility>

#include "core/Document.h"

extern "C" {
#include "mui/mui_sc.h"
}

class Project;

class EventTester {
public:
    struct Param {
        QString name;
        char letter = 'i';          // i, f, c, or b, as in the VM's signatures
        bool array = false;
    };
    struct Event {
        QString name;
        QList<Param> params;
        bool testable = true;       // false for a struct parameter, which you can't type in
    };

    // Compiles the scripts of the project and starts the screen. Returns false, and says why in `error`, if the
    // scripts don't compile. It reads the saved files. A tester loads once.
    bool load(const Project &project, const QString &screen, QString *error);

    // The events that the board declarations list.
    const QList<Event> &events() const { return m_events; }

    // Raises an event. `values` holds one text for each parameter: a number, a character, `true` or `false`, the
    // text of a `char` array, or numbers with commas between them for another array. Returns false, and says why in
    // `error`, if a value is wrong or the script stopped.
    bool fire(const QString &event, const QStringList &values, QString *error);

    // An element that has an On click script, as a test can click it.
    struct Click {
        quint64 uid = 0;
        QString label;                  // its name, or its tag and text
    };
    // The elements to click, in the order of the screen. A script that adds or removes elements changes them.
    QList<Click> clickable() const;
    // Clicks one: runs the function that its `onclick` names. Returns false, and says why in `error`, if there is
    // no such element or function, or the script stopped.
    bool click(quint64 uid, QString *error);

    // What the script has done so far: prints, board calls, and requests such as a change of screen.
    const QStringList &log() const { return m_log; }

    // The copy of the screen, as the script has left it.
    Document &screen() { return *m_doc; }

    // Where each element is when the script asks for "x", "y", "w", or "h" and the file doesn't say.
    void setRects(const QHash<quint64, QRect> &rects) { m_rects = rects; }

private:
    struct Board {
        QString name;
        QByteArray utfName, signature;
    };
    Node *element(const QString &id) const;
    // Adds a copy of the template `name` under `parent`, as the runtime does, and returns its number, or 0.
    int addCopy(Node *parent, const QString &name);
    std::map<QString, std::unique_ptr<Node>> m_templates;     // the `mui` element of each template
    int m_copies = 0;
    Node *m_target = nullptr;           // the element of the click that runs
    void runBindings();

    static bool get(const char *id, const char *property, int32_t *number, const char **text, void *user);
    static bool set(const char *id, const char *property, int32_t number, const char *text, void *user);
    static bool sys(unsigned what, const int32_t *numbers, const char *const *texts, int32_t *result, void *user);
    static void print(const char *text, void *user);
    static int32_t assetFind(const char *name, void *user);
    static int32_t assetSize(int32_t handle, void *user);
    static bool assetRead(int32_t handle, uint32_t offset, void *data, uint32_t len, void *user);
    static bool loadValue(uint32_t key, void *data, uint32_t size, void *user);
    static void saveValue(uint32_t key, const void *data, uint32_t size, void *user);
    template <int N> static mui_sc_value_t boardCall(mui_sc_vm_t *vm, const mui_sc_value_t *args, void *user);
    using BoardFn = decltype(mui_sc_board_t::fn);
    // One function for each board function that the script can call, since the VM doesn't say which one it calls.
    template <int... N> static std::array<BoardFn, sizeof...(N)> boardCalls(std::integer_sequence<int, N...>);
    void called(int board, mui_sc_vm_t *vm, const mui_sc_value_t *args);

    QList<QPair<QByteArray, QByteArray>> m_assets;      // the name and the bytes of each data asset
    std::unique_ptr<Document> m_doc;
    QByteArray m_image, m_memory, m_text;
    QList<Event> m_events;
    QList<Board> m_boards;
    QList<mui_sc_board_t> m_table;
    QList<const mui_sc_board_t *> m_tablePointers;
    QHash<quint64, QRect> m_rects;
    QHash<uint32_t, QByteArray> m_stored;
    QStringList m_log;
    mui_sc_vm_t m_vm{};
};
