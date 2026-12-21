// SPDX-License-Identifier: GPL-3.0-only
// Checks the links in the Studio documents: every relative link points to a file that exists, and every anchor
// matches a heading in the file that it points to. A page that moves, or a heading that someone renames, fails here
// and not in a reader's browser.
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryFile>
#include <QtTest>

namespace {

QString root() { return QDir::cleanPath(QString::fromUtf8(STUDIO_DIR)); }

QString readText(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

// The anchors of a Markdown file, spelled the way GitHub spells them: lower case, no punctuation except hyphens and
// underscores, spaces as hyphens, and -1, -2 for a heading that repeats. Headings inside code fences don't count.
QSet<QString> anchors(const QString &path)
{
    QSet<QString> out;
    QHash<QString, int> seen;
    bool fenced = false;
    for (const QString &line : readText(path).split(QLatin1Char('\n'))) {
        if (line.trimmed().startsWith(QLatin1String("```"))) { fenced = !fenced; continue; }
        if (fenced || !line.startsWith(QLatin1Char('#'))) continue;
        QString title = line;
        title.remove(QRegularExpression("^#+\\s*"));
        title.remove(QRegularExpression("\\s*#*\\s*$"));

        QString slug;
        for (QChar c : title.toLower()) {
            if (c.isLetterOrNumber() || c == QLatin1Char('-') || c == QLatin1Char('_')) slug += c;
            else if (c == QLatin1Char(' ')) slug += QLatin1Char('-');
        }
        const int n = seen[slug]++;
        out.insert(n ? slug + QLatin1Char('-') + QString::number(n) : slug);
    }
    return out;
}

}  // namespace

class DocsTest : public QObject {
    Q_OBJECT
private slots:
    void linksInTheStudioDocumentsResolve()
    {
        QStringList pages = { "EXPORT.md", "README.md", "docs/GUIDE.md", "docs/HOW_STUDIO_WORKS.md",
                                    "docs/SHORTCUTS.md", "docs/TARGET_PROFILE.md" };
        for (const QString &name : QDir(root() + "/docs/guide").entryList({ "*.md" }, QDir::Files)) pages << "docs/guide/" + name;
        static const QRegularExpression link("!?\\[[^\\]]*\\]\\(([^)\\s]+)\\)");
        int checked = 0;
        for (const QString &page : pages) {
            const QString file = root() + '/' + page;
            const QString text = readText(file);
            QVERIFY2(!text.isEmpty(), qPrintable(page + " can't be read"));
            // Links inside code blocks are examples.
            QString prose;
            bool fenced = false;
            for (const QString &line : text.split(QLatin1Char('\n'))) {
                if (line.trimmed().startsWith(QLatin1String("```"))) { fenced = !fenced; continue; }
                if (!fenced) prose += line + QLatin1Char('\n');
            }
            auto it = link.globalMatch(prose);
            while (it.hasNext()) {
                const QString target = it.next().captured(1);
                if (target.startsWith("http:") || target.startsWith("https:") || target.startsWith("mailto:")) continue;
                const int hash = target.indexOf(QLatin1Char('#'));
                const QString path = hash < 0 ? target : target.left(hash);
                const QString anchor = hash < 0 ? QString() : target.mid(hash + 1);
                const QString dest = path.isEmpty() ? file : QDir::cleanPath(QFileInfo(file).absolutePath() + '/' + path);
                QVERIFY2(QFileInfo::exists(dest), qPrintable(QString("%1: the link %2 points to a file that doesn't exist").arg(page, target)));
                if (!anchor.isEmpty()) {
                    QVERIFY2(dest.endsWith(".md"), qPrintable(QString("%1: the anchor in %2 is in a file that isn't Markdown").arg(page, target)));
                    QVERIFY2(anchors(dest).contains(anchor),
                             qPrintable(QString("%1: %2 has no heading that makes the anchor #%3").arg(page, QFileInfo(dest).fileName(), anchor)));
                }
                ++checked;
            }
        }
        QVERIFY2(checked >= 10, qPrintable(QString("only %1 links were found").arg(checked)));
    }

    void theAnchorRuleMatchesGitHub()
    {
        QTemporaryFile f;
        QVERIFY(f.open());
        f.write("# Title\n## Style a document\n### `button`\n## Tabs, dialogs, and the keyboard\n## Again\n## Again\n```\n# not a heading\n```\n");
        f.close();
        const QSet<QString> a = anchors(f.fileName());
        for (const char *want : { "title", "style-a-document", "button", "tabs-dialogs-and-the-keyboard", "again", "again-1" })
            QVERIFY2(a.contains(QString(want)), want);
        QVERIFY(!a.contains("not-a-heading"));
    }
};

QTEST_APPLESS_MAIN(DocsTest)
#include "test_docs.moc"
