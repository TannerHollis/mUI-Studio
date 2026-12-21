// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QStringList>
#include <QWidget>

class QListWidget;
class QListWidgetItem;
class QToolButton;

// An editor for an attribute that is a list: the tracks of a grid ("28,1fr"), the buttons of a dialog ("Yes,No"), or the titles of
// the tabs of a tab view. Each entry is a row that you edit in place, with buttons to add, remove, and move rows. A row that isn't
// valid is red, with a hint, and the list keeps the last good value: `valueChanged()` fires only for a list in which every row is
// valid.
class ListEditor : public QWidget {
    Q_OBJECT
public:
    enum class Kind {
        Tracks,         // pixels or shares of what is left: 40 or 1fr. Up to 16.
        Buttons,        // text for each button of a dialog, without a comma. Up to 6, and 95 letters in all.
        Titles,         // the title of each tab of a tab view
        Items           // the rows of a list box, without a |. Up to 32.
    };
    explicit ListEditor(Kind kind, QWidget *parent = nullptr);

    // Says what is wrong with one entry, or returns an empty string if it is fine.
    static QString check(Kind kind, const QString &entry);
    // Says what is wrong with the list as a whole (too many entries, too long), or returns an empty string.
    static QString checkList(Kind kind, const QStringList &entries);
    // Splits the text of an attribute into entries, and joins entries into the text again.
    static QStringList split(Kind kind, const QString &text);
    static QString join(Kind kind, const QStringList &entries);

    // Shows these entries without sending `valueChanged()`. Does nothing while you are typing in a row.
    void setEntries(const QStringList &entries);
    QStringList entries() const;
    // The entry that is being edited, if it isn't valid, is red. True if every row is valid.
    bool isValid() const { return m_valid; }
    // What the buttons do. `Titles` lists are changed by the owner, which also adds, removes, and moves the tabs.
    QToolButton *addButton() const { return m_add; }
    QToolButton *removeButton() const { return m_remove; }
    QToolButton *upButton() const { return m_up; }
    QToolButton *downButton() const { return m_down; }
    QListWidget *list() const { return m_list; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

signals:
    // The list changed and every row is valid.
    void valueChanged(const QStringList &entries);
    // Rows were added, removed, or moved, for an owner that keeps the rows somewhere else. `row` is the row, and `from`
    // and `to` are the places of a move.
    void rowAdded(int row);
    void rowRemoved(int row);
    void rowMoved(int from, int to);
    void rowRenamed(int row, const QString &text);

private:
    static QString frame(bool bad);
    void edited(QListWidgetItem *item);
    void mark(QListWidgetItem *item);
    void send(bool tell = true);
    void updateButtons();

    Kind m_kind;
    QListWidget *m_list;
    QToolButton *m_add, *m_remove, *m_up, *m_down;
    bool m_valid = true;
    bool m_quiet = false;
};
