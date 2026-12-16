#include "ui/Theme.h"

#include <QApplication>
#include <QFont>
#include <QGuiApplication>
#include <QPainter>
#include <QPalette>
#include <QSettings>
#include <QStyleHints>
#include <QSvgRenderer>

namespace {

ThemeColors g_colors;

ThemeColors darkColors()
{
    ThemeColors c;
    c.window = "#252526";
    c.editor = "#1e1e1e";
    c.workspace = "#2d2d30";
    c.border = "#3f3f46";
    c.text = "#f1f1f1";
    c.textDim = "#9d9d9d";
    c.hover = "#2a2d2e";
    c.selection = "#094771";
    c.accent = "#007acc";
    c.accentText = "#ffffff";
    c.dark = true;
    c.error = "#f14c4c";
    c.warning = "#cca700";
    c.success = "#89d185";
    c.gutter = "#1e1e1e";
    c.gutterText = "#858585";
    c.currentLine = "#282828";
    c.matchingBracket = "#515c6a";
    c.errorUnderline = "#f14c4c";
    c.syntaxKeyword = "#569cd6";
    c.syntaxBuiltin = "#dcdcaa";
    c.syntaxString = "#ce9178";
    c.syntaxNumber = "#b5cea8";
    c.syntaxComment = "#6a9955";
    c.syntaxElement = "#4ec9b0";
    c.syntaxMember = "#9cdcfe";
    return c;
}

ThemeColors lightColors()
{
    ThemeColors c;
    c.window = "#f3f3f3";
    c.editor = "#ffffff";
    c.workspace = "#e6e6ea";
    c.border = "#cccedb";
    c.text = "#1e1e1e";
    c.textDim = "#6e6e6e";
    c.hover = "#e8e8ea";
    c.selection = "#cce8ff";
    c.accent = "#0066b8";
    c.accentText = "#ffffff";
    c.dark = false;
    c.error = "#c72e2e";
    c.warning = "#946b00";
    c.success = "#2e7d32";
    c.gutter = "#f7f7f7";
    c.gutterText = "#6e7681";
    c.currentLine = "#f1f4f9";
    c.matchingBracket = "#c8d6ea";
    c.errorUnderline = "#c72e2e";
    c.syntaxKeyword = "#0000ff";
    c.syntaxBuiltin = "#795e26";
    c.syntaxString = "#a31515";
    c.syntaxNumber = "#098658";
    c.syntaxComment = "#008000";
    c.syntaxElement = "#267f99";
    c.syntaxMember = "#001080";
    return c;
}

QString styleSheet(const ThemeColors &c)
{
    auto s = [](const QColor &q) { return q.name(); };
    QString css = R"(
* { outline: 0; }
QMainWindow, QDialog { background: %window%; }
QMainWindow::separator { background: %border%; width: 1px; height: 1px; }
QWidget { color: %text%; }
QToolTip { background: %editor%; color: %text%; border: 1px solid %border%; padding: 3px 6px; }

QMenuBar { background: %window%; border-bottom: 1px solid %border%; padding: 0; }
QMenuBar::item { padding: 5px 9px; background: transparent; }
QMenuBar::item:selected { background: %hover%; }
QMenu { background: %editor%; border: 1px solid %border%; padding: 3px 0; }
QMenu::item { padding: 5px 28px 5px 28px; }
QMenu::item:selected { background: %selection%; }
QMenu::item:disabled { color: %dim%; }
QMenu::separator { height: 1px; background: %border%; margin: 3px 0; }
QMenu::indicator { left: 6px; }

QToolBar { background: %window%; border: 0; border-bottom: 1px solid %border%; spacing: 2px; padding: 3px 6px; }
QToolBar::separator { background: %border%; width: 1px; margin: 4px 6px; }
QToolButton { background: transparent; border: 1px solid transparent; padding: 3px; border-radius: 2px; }
QToolButton:hover { background: %hover%; border-color: %border%; }
QToolButton:pressed, QToolButton:checked { background: %selection%; border-color: %accent%; }
QToolButton:disabled { color: %dim%; }

QDockWidget { titlebar-close-icon: none; titlebar-normal-icon: none; }
QDockWidget::title { background: %window%; padding: 6px 8px; border-bottom: 1px solid %border%; text-align: left; }

QStatusBar { background: %accent%; color: %accenttext%; }
QStatusBar QLabel { color: %accenttext%; padding: 0 8px; }
QStatusBar::item { border: 0; }

QTreeView, QListView, QTreeWidget, QListWidget { background: %window%; border: 0; show-decoration-selected: 1; }
QTreeView::item, QListView::item { padding: 3px 2px; border: 0; }
QTreeView::item:hover, QListView::item:hover { background: %hover%; }
QTreeView::item:selected, QListView::item:selected { background: %selection%; color: %text%; }
QTreeView::branch { background: transparent; }

QLineEdit, QSpinBox, QComboBox, QPlainTextEdit {
    background: %editor%; border: 1px solid %border%; padding: 2px 4px; border-radius: 0;
    selection-background-color: %accent%; selection-color: %accenttext%; min-height: 18px; }
QLineEdit:focus, QSpinBox:focus, QComboBox:focus { border-color: %accent%; }
QLineEdit:disabled, QSpinBox:disabled, QComboBox:disabled { color: %dim%; }
/* A value that the file doesn't set shows what the runtime uses, dimmed. A value that the runtime limits has an amber border. */
QSpinBox[unset="true"], QComboBox[unset="true"], QLineEdit[unset="true"] { color: %dim%; }
QLineEdit[warn="true"], QSpinBox[warn="true"], QComboBox[warn="true"] { border-color: %warning%; }
QComboBox::drop-down { border: 0; width: 18px; }
QComboBox::down-arrow { image: url(:/icons/chev-down-%mode%.svg); width: 10px; height: 10px; }
QComboBox QAbstractItemView { background: %editor%; border: 1px solid %border%; selection-background-color: %selection%; }
QSpinBox::up-button { subcontrol-origin: border; subcontrol-position: top right; width: 16px; border: 0; border-left: 1px solid %border%; }
QSpinBox::down-button { subcontrol-origin: border; subcontrol-position: bottom right; width: 16px; border: 0; border-left: 1px solid %border%; border-top: 1px solid %border%; }
QSpinBox::up-button:hover, QSpinBox::down-button:hover { background: %hover%; }
QSpinBox::up-arrow { image: url(:/icons/chev-up-%mode%.svg); width: 8px; height: 8px; }
QSpinBox::down-arrow { image: url(:/icons/chev-down-%mode%.svg); width: 8px; height: 8px; }
QCheckBox:focus { border: 1px solid %accent%; }

QPushButton { background: %window%; border: 1px solid %border%; padding: 4px 14px; min-width: 64px; border-radius: 2px; }
QPushButton:hover { background: %hover%; }
QPushButton:default { background: %accent%; border-color: %accent%; color: %accenttext%; }
QPushButton:default:hover { background: %accenthover%; }

QCheckBox { spacing: 6px; }
QCheckBox::indicator { width: 13px; height: 13px; border: 1px solid %border%; background: %editor%; }
QCheckBox::indicator:checked { background: %accent%; border-color: %accent%; image: url(:/icons/check.svg); }

QScrollBar:vertical { background: transparent; width: 12px; margin: 0; }
QScrollBar:horizontal { background: transparent; height: 12px; margin: 0; }
QScrollBar::handle { background: %scroll%; margin: 2px; border-radius: 4px; min-height: 24px; min-width: 24px; }
QScrollBar::handle:hover { background: %textdim%; }
QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: none; border: 0; width: 0; height: 0; }

QLabel#dockHint { color: %dim%; padding: 8px; }
QLabel#propHelp { background: %window%; border-top: 1px solid %border%; padding: 6px 8px; color: %textdim%; }
QLabel#propHelp b { color: %text%; }
QTabBar#docTabs { background: %window%; }
QTabBar#docTabs::tab { background: %window%; color: %textdim%; border-top: 2px solid transparent; border-right: 1px solid %border%; padding: 5px 12px; }
QTabBar#docTabs::tab:selected { background: %editor%; color: %text%; border-top: 2px solid %accent%; }
QTabBar#docTabs::tab:hover:!selected { background: %editor%; }
QWidget#tabStrip { background: %window%; border-bottom: 1px solid %border%; }
QFrame#palette { background: %editor%; border: 1px solid %border%; }
QFrame#palette QLineEdit { border: 0; border-bottom: 1px solid %border%; padding: 6px 8px; }
QFrame#palette QListWidget { background: %editor%; }
)";
    const QColor scroll = c.dark ? QColor("#4b4b4f") : QColor("#c2c3c9");
    const QColor accentHover = c.dark ? QColor("#1c8ad6") : QColor("#0a78d1");
    const QPair<QString, QString> repl[] = {
        { "%window%", s(c.window) }, { "%editor%", s(c.editor) }, { "%border%", s(c.border) },
        { "%textdim%", s(c.textDim) }, { "%text%", s(c.text) }, { "%dim%", s(c.textDim) },
        { "%mode%", c.dark ? "dark" : "light" }, { "%hover%", s(c.hover) }, { "%selection%", s(c.selection) }, { "%accenthover%", s(accentHover) },
        { "%accenttext%", s(c.accentText) }, { "%warning%", s(c.warning) }, { "%accent%", s(c.accent) }, { "%scroll%", s(scroll) },
    };
    for (const auto &r : repl) css.replace(r.first, r.second);
    return css;
}

}  // namespace

namespace Theme {

const ThemeColors &colors() { return g_colors; }

Mode load()
{
    const QString v = QSettings().value("theme", "system").toString();
    return v == "dark" ? Mode::Dark : v == "light" ? Mode::Light : Mode::System;
}

void save(Mode m)
{
    QSettings().setValue("theme", m == Mode::Dark ? "dark" : m == Mode::Light ? "light" : "system");
}

void apply(QApplication &app, Mode mode)
{
    QGuiApplication::styleHints()->setColorScheme(mode == Mode::Dark    ? Qt::ColorScheme::Dark
                                                  : mode == Mode::Light ? Qt::ColorScheme::Light
                                                                        : Qt::ColorScheme::Unknown);
    // A choice wins over what the platform reports, because some platforms ignore the override.
    const bool dark = mode == Mode::Dark    ? true
                      : mode == Mode::Light ? false
                                            : QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    g_colors = dark ? darkColors() : lightColors();
    const ThemeColors &c = g_colors;

    app.setStyle("Fusion");
    QPalette p;
    p.setColor(QPalette::Window, c.window);
    p.setColor(QPalette::WindowText, c.text);
    p.setColor(QPalette::Base, c.editor);
    p.setColor(QPalette::AlternateBase, c.window);
    p.setColor(QPalette::Text, c.text);
    p.setColor(QPalette::Button, c.window);
    p.setColor(QPalette::ButtonText, c.text);
    p.setColor(QPalette::Highlight, c.accent);
    p.setColor(QPalette::HighlightedText, c.accentText);
    p.setColor(QPalette::ToolTipBase, c.editor);
    p.setColor(QPalette::ToolTipText, c.text);
    p.setColor(QPalette::PlaceholderText, c.textDim);
    p.setColor(QPalette::Disabled, QPalette::Text, c.textDim);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, c.textDim);
    p.setColor(QPalette::Disabled, QPalette::WindowText, c.textDim);
    app.setPalette(p);

    QFont f;
    f.setFamilies({ "Segoe UI Variable Text", "Segoe UI", "Inter", "Helvetica Neue", "sans-serif" });
    f.setPointSizeF(9);
    app.setFont(f);
    app.setStyleSheet(styleSheet(c));
}

}  // namespace Theme

namespace Icons {

QPixmap pixmap(const QString &name, int size, const QColor &color, qreal dpr)
{
    const int px = int(size * dpr);
    QPixmap pm(px, px);
    pm.fill(Qt::transparent);
    {
        QSvgRenderer r(QStringLiteral(":/icons/%1.svg").arg(name));
        QPainter p(&pm);
        r.render(&p, QRectF(0, 0, px, px));
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(pm.rect(), color);
    }
    pm.setDevicePixelRatio(dpr);
    return pm;
}

QIcon get(const QString &name, const QColor &color)
{
    const QColor c = color.isValid() ? color : Theme::colors().text;
    QIcon icon;
    for (qreal dpr : { 1.0, 1.5, 2.0, 3.0 }) icon.addPixmap(pixmap(name, 16, c, dpr));
    QPixmap dim = pixmap(name, 16, Theme::colors().textDim, 2.0);
    icon.addPixmap(dim, QIcon::Disabled);
    return icon;
}

}  // namespace Icons
