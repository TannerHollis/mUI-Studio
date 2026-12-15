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

    void compilesOn()
    {
        const QList<ElementId> ids = { { QStringLiteral("b"), QStringLiteral("ui_main_b") } };
        const Result r = compile(QStringLiteral("var n = 0\non b.click { n = n + event }\non b.click { n = 5 }\non b.submit { n = 2 }\n"), ids);
        QVERIFY2(r.errors.isEmpty(), qPrintable(r.errors.join('\n')));
        QVERIFY(r.features.contains(QStringLiteral("on")));
        QCOMPARE(r.onHandlers, 3);
        QVERIFY2(r.code.contains(QStringLiteral("mgs_on(")), qPrintable(r.code));
        // The body of an `on` is not a function that a script can name.
        QVERIFY(r.functions.value("main").isEmpty());
    }

    void onNeedsAnEventAndAnElement()
    {
        const Result e = compile(QStringLiteral("on b.press { }\n"), { { QStringLiteral("b"), QStringLiteral("ui_main_b") } });
        QVERIFY(!e.ok);
        QVERIFY2(e.errors.join('\n').contains(QStringLiteral("isn't an event")), qPrintable(e.errors.join('\n')));
        const Result n = compile(QStringLiteral("on nothing.click { }\n"));
        QVERIFY(!n.ok);
        QVERIFY2(n.errors.join('\n').contains(QStringLiteral("nothing")), qPrintable(n.errors.join('\n')));
    }

    void onInsideABlockIsRefused()
    {
        // The runtime reports an unknown symbol for an `on` inside a function, an if, or a while, so the export says so.
        const QList<ElementId> ids = { { QStringLiteral("b"), QStringLiteral("ui_main_b") } };
        for (const char *text : { "func arm() { on b.click { } }\n", "if 1 { on b.click { } }\n", "var i = 0\nwhile i < 1 {\n    on b.click { }\n    i = i + 1\n}\n" }) {
            const Result r = compile(QString::fromLatin1(text), ids);
            QVERIFY2(!r.ok, text);
            QVERIFY2(r.errors.join('\n').contains(QStringLiteral("top level")), qPrintable(r.errors.join('\n')));
        }
    }

    void anOnBodyKeepsItsOwnVariables()
    {
        // The body is a function of its own, so it may declare a variable and read a global.
        const Result r = compile(QStringLiteral("var n = 0\non b.click { var q = n\n    q = q + 1 }\n"), { { QStringLiteral("b"), QStringLiteral("ui_main_b") } });
        QVERIFY2(r.errors.isEmpty(), qPrintable(r.errors.join('\n')));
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
