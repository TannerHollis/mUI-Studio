#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

#include "ui/MainWindow.h"
#include "ui/Theme.h"

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("mgui");
    QApplication::setApplicationName("mgui Studio");
    QApplication::setApplicationVersion("0.1.0");

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addPositionalArgument("file", "A document to open.");
    QCommandLineOption grab("grab", "Save a picture of the window to <png>, then exit.", "png");
    QCommandLineOption theme("theme", "Use the dark or light theme for this run.", "dark|light");
    parser.addOption(grab);
    parser.addOption(theme);
    parser.process(app);

    Theme::Mode mode = Theme::load();
    if (parser.value(theme) == "dark") mode = Theme::Mode::Dark;
    else if (parser.value(theme) == "light") mode = Theme::Mode::Light;
    Theme::apply(app, mode);

    MainWindow w;
    w.show();
    if (!parser.positionalArguments().isEmpty()) w.openFile(parser.positionalArguments().first());
    if (parser.isSet(grab)) {
        const QString path = parser.value(grab);
        QTimer::singleShot(900, &w, [&w, path, &app] {
            w.grab().save(path);
            app.quit();
        });
    }
    return app.exec();
}
