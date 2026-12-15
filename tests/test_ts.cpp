// Tests that the script transpiler accepts what the runtime accepts, and
// refuses what C code can't do the same way.
#include <QtTest>

#include "core/TsToC.h"

using namespace TsToC;

static Result compile(const QString &script, const QList<ElementId> &ids = {})
{
    ScriptSource s;
    s.screen = QStringLiteral("main");
    s.file = QStringLiteral("main.xml");
    s.text = script;
    return generate({ s }, { QStringLiteral("main") }, { { QStringLiteral("main"), ids } });
}

class TestTs : public QObject {
    Q_OBJECT
private slots:
    void acceptsTheCore()
    {
        const Result r = compile(QStringLiteral("var n = 3\nfunc twice(x) { return x + x }\nprint \"n \", twice(n)\n"));
        QVERIFY2(r.errors.isEmpty(), qPrintable(r.errors.join('\n')));
        QVERIFY(r.ok);
        QCOMPARE(r.functions.value("main").value("twice"), 1);
    }

    void unaryTakesTheWholeExpression()
    {
        // The runtime reads -2 + 3 as -(2 + 3), so the C code must too.
        const Result r = compile(QStringLiteral("print -2 + 3\n"));
        QVERIFY2(r.errors.isEmpty(), qPrintable(r.errors.join('\n')));
        QVERIFY(r.code.contains(QStringLiteral("0 - (((2) + (3)))")));
    }

    void refusesACallersVariable()
    {
        const Result r = compile(QStringLiteral("func inner() { return x }\nfunc outer() {\n    var x = 3\n    return inner()\n}\n"));
        QVERIFY(!r.ok);
        QVERIFY2(r.errors.join('\n').contains(QStringLiteral("caller")), qPrintable(r.errors.join('\n')));
    }

    void refusesAGlobalThatACallerShadows()
    {
        const Result r = compile(QStringLiteral("var x = 1\nfunc inner() { return x }\nfunc outer() {\n    var x = 3\n    return inner()\n}\n"));
        QVERIFY(!r.ok);
        QVERIFY2(r.errors.join('\n').contains(QStringLiteral("caller")), qPrintable(r.errors.join('\n')));
    }

    void refusesWhatNeedsTheRuntime()
    {
        for (const char *line : { "append(\"box\", \"<label/>\")", "var s = 1\nbind s = 2", "store.volume = 3" }) {
            const Result r = compile(QString::fromLatin1(line));
            QVERIFY2(!r.ok, line);
            QVERIFY2(r.errors.join('\n').contains(QStringLiteral("supported")), qPrintable(r.errors.join('\n')));
        }
    }

    void namesTheLine()
    {
        const Result r = compile(QStringLiteral("var a = 1\n\nvar b = oops + 1\n"));
        QVERIFY(!r.ok);
        QVERIFY2(r.errors.join('\n').contains(QStringLiteral("main.xml:3:")), qPrintable(r.errors.join('\n')));
    }

    void findsElements()
    {
        const Result r = compile(QStringLiteral("status.text = \"Hi\"\nstatus.hide()\n"), { { QStringLiteral("status"), QStringLiteral("ui_main_status") } });
        QVERIFY2(r.errors.isEmpty(), qPrintable(r.errors.join('\n')));
        QVERIFY(r.code.contains(QStringLiteral("&ui_main_status")));
    }

    void callsOnlyKnownFunctionsAfterTheyExist()
    {
        const Result r = compile(QStringLiteral("show()\nfunc show() { return 1 }\n"));
        QVERIFY(!r.ok);
        QVERIFY2(r.errors.join('\n').contains(QStringLiteral("defined further down")), qPrintable(r.errors.join('\n')));
    }

    void checksArgumentCounts()
    {
        QVERIFY(!compile(QStringLiteral("func f(a) { return a }\nvar x = f(1, 2)\n")).ok);
        QVERIFY(!compile(QStringLiteral("log(1, 2)\n")).ok);
    }

    void needsALiteralNativeName()
    {
        QVERIFY(!compile(QStringLiteral("var n = \"beep\"\ncall(n, 1)\n")).ok);
        const Result r = compile(QStringLiteral("call(\"beep\", 1)\n"));
        QVERIFY(r.ok);
        QCOMPARE(r.natives, QStringList({ "beep" }));
    }
};

QTEST_APPLESS_MAIN(TestTs)
#include "test_ts.moc"
