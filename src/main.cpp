// SPDX-License-Identifier: GPL-3.0-only
#include <QApplication>
#include <QDir>
#include <cstdio>
#include <QCommandLineParser>
#include <QDialog>
#include <QLineEdit>
#include <QMenu>
#include <QSettings>
#include <QTimer>

#include "core/Embedded.h"
#include "ui/AppIcon.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/ThemeManager.h"
#include "ui/TitleBar.h"

// Settings from before the rename to mUI are under the old names. Copies them the first time, while the new
// settings are still empty, so your recent projects and window layout carry over.
static void copyOldSettings()
{
    QSettings now;
    if (!now.allKeys().isEmpty()) return;
    const QSettings old(QStringLiteral("mgui"), QStringLiteral("mgui Studio"));
    const QStringList keys = old.allKeys();
    for (const QString &key : keys) now.setValue(key, old.value(key));
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("mUI");
    QApplication::setApplicationName("mUI Studio");
    copyOldSettings();
    QApplication::setApplicationVersion("0.1.0");
    QApplication::setWindowIcon(AppIcon::icon());
    chrome::useOwnTitleBars();

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addPositionalArgument("file", "A project to open.");
    QCommandLineOption grab("grab", "Save a picture of the window to <png>, then exit.", "png");
    QCommandLineOption theme("theme", "Use a theme for this run.", "dark|light|mui-dark|mui-light");
    QCommandLineOption project("project", "Open a project.", "file");
    QCommandLineOption build("build", "Build the project resources after opening it.");
    QCommandLineOption screen("screen", "Open a screen of the project in a tab. Repeat it for more. The last one shows.", "file");
    QCommandLineOption select("select", "Select the element with this id.", "id");
    QCommandLineOption script("script", "Show the script editor.");
    QCommandLineOption grabPane("grab-pane", "With --grab, save only the pane with this object name, such as properties.", "name");
    parser.addOption(grabPane);
    QCommandLineOption collapse("collapse", "Close these property groups for this run, such as Layout,Appearance. For pictures.", "names");
    parser.addOption(collapse);
    QCommandLineOption drag("drag", "Hold the button down on <id> after moving it by <dx> and <dy> design pixels. For pictures.", "id,dx,dy");
    parser.addOption(drag);
    QCommandLineOption zoom("zoom", "Set the canvas zoom, such as 2. For pictures.", "n");
    parser.addOption(zoom);
    QCommandLineOption grid("grid", "Show the grid for this run, with this size in pixels. For pictures.", "size");
    parser.addOption(grid);
    QCommandLineOption recent("recent", "Put these projects in the Open Recent menu, for a picture. It needs --grab, and it changes only the settings that a picture run uses.", "files");
    parser.addOption(recent);
    QCommandLineOption search("search", "Type this in the search box of the property panel. For pictures.", "text");
    parser.addOption(search);
    QCommandLineOption doCmd("do", "Run the command with this text, such as \"Center in Parent\", after the selection. For pictures.", "text");
    parser.addOption(doCmd);
    QCommandLineOption step("step", "Run Step and Repeat with these values. For pictures.", "count,dx,dy");
    parser.addOption(step);
    QCommandLineOption saveExample("save-example", "Save the thermostat example in <folder>, print the path of its project, and exit.", "folder");
    parser.addOption(saveExample);
    QCommandLineOption size("size", "Open the window at this size, for pictures.", "WxH");
    parser.addOption(project);
    parser.addOption(screen);
    parser.addOption(select);
    parser.addOption(script);
    parser.addOption(size);
    QCommandLineOption defaultLayout("default-layout", "Put the panes where they start, whatever you saved. For pictures.");
    parser.addOption(defaultLayout);
    parser.addOption(build);
    parser.addOption(grab);
    parser.addOption(theme);
    parser.process(app);

    if (parser.isSet(saveExample)) {
        QString err;
        const QString path = Embedded::saveExample(parser.value(saveExample), &err);
        if (path.isEmpty()) {
            std::fprintf(stderr, "%s\n", qPrintable(err));
            return 1;
        }
        std::printf("%s\n", qPrintable(QDir::toNativeSeparators(path)));
        return 0;
    }

    // A picture run has settings of its own, so a picture never adds a project to your recent list or changes your layout.
    if (parser.isSet(grab)) {
        QApplication::setApplicationName("mUI Studio pictures");
        QSettings().remove("recent");
        if (parser.isSet(recent)) QSettings().setValue("recent/projects", parser.value(recent).split(','));
    }

    Theme::Mode mode = Theme::load();
    if (parser.isSet(theme) && Theme::fromName(parser.value(theme)) != Theme::Mode::System) mode = Theme::fromName(parser.value(theme));
    ThemeManager::instance().setMode(mode, false);      // a --theme choice is for this run only

    MainWindow w;
    const QStringList wh = parser.value(size).split('x');
    if (wh.size() == 2 && wh[0].toInt() > 0 && wh[1].toInt() > 0) w.resize(wh[0].toInt(), wh[1].toInt());
    w.show();
    if (parser.isSet(defaultLayout)) w.resetLayout();
    if (!parser.positionalArguments().isEmpty()) w.openFile(parser.positionalArguments().first());
    if (parser.isSet(project)) w.openProjectFile(parser.value(project));
    for (const QString &s : parser.values(screen)) w.openScreen(s);
    if (parser.isSet(select)) w.selectElement(parser.value(select));
    if (parser.isSet(search))
        if (auto *box = w.findChild<QLineEdit *>("propertySearch")) box->setText(parser.value(search));
    if (parser.isSet(doCmd)) w.runCommand(parser.value(doCmd));
    if (parser.isSet(step)) {
        const QStringList v = parser.value(step).split(',');
        if (v.size() == 3) w.stepAndRepeatForPicture(v[0].toInt(), v[1].toInt(), v[2].toInt());
    }
    if (parser.isSet(collapse)) w.collapsePropertyGroups(parser.value(collapse).split(','));
    if (parser.isSet(drag)) {
        const QStringList d = parser.value(drag).split(',');
        // After the window has its size, so that the canvas has a frame to hit.
        if (d.size() == 3) QTimer::singleShot(450, &w, [&w, d, &parser, &zoom] {
            if (parser.isSet(zoom)) w.setZoomForPicture(parser.value(zoom).toInt());
            w.demoDrag(d[0], d[1].toInt(), d[2].toInt());
        });
    }
    if (parser.isSet(zoom)) w.setZoomForPicture(parser.value(zoom).toInt());
    if (parser.isSet(grid)) w.showGridForPicture(parser.value(grid).toInt());
    if (parser.isSet(script)) w.showScript();
    if (parser.isSet(build)) w.buildResources();
    if (parser.isSet(grab)) {
        const QString path = parser.value(grab);
        QTimer::singleShot(900, &w, [&w, path, &app, &parser, &grabPane] {
            QWidget *pane = parser.isSet(grabPane) ? w.findChild<QWidget *>(parser.value(grabPane)) : nullptr;
            if (parser.isSet(grabPane) && parser.value(grabPane) == QLatin1String("stepDialog")) {
                QDialog *d = w.stepDialog();
                d->show();
                QTimer::singleShot(400, &w, [d, path, &app] { d->grab().save(path); app.quit(); });
                return;
            }
            if (parser.isSet(grabPane) && parser.value(grabPane) == QLatin1String("targetDialog")) {
                QDialog *d = w.targetDialog(QStringLiteral("standard"));
                d->show();
                QTimer::singleShot(400, &w, [d, path, &app] { d->grab().save(path); app.quit(); });
                return;
            }
            if (auto *menu = qobject_cast<QMenu *>(pane)) {         // a menu has to be open to have a picture
                menu->popup(w.mapToGlobal(QPoint(60, 40)));
                QTimer::singleShot(400, &w, [menu, path, &app] { menu->grab().save(path); app.quit(); });
                return;
            }
            (pane ? pane : &w)->grab().save(path);
            app.quit();
        });
    }
    return app.exec();
}
