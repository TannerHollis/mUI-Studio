// Tests that the script transpiler accepts what the runtime accepts, and
// refuses what C code can't do the same way.
#include <QtTest>

#include "core/TsToC.h"

using namespace TsToC;

static Result compile(const QString &script, const QList<ElementId> &ids = {})
{
    ScriptSource s;
    s.screen = QStringLiteral("main");
    s.file = QStringLiteral("main.screen");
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
        const struct { const char *script, *word; } cases[] = {
            { "var t = \"<label/>\"\nappend(\"box\", t)", "supported" },
            // A template that the script builds at run time has no fixed XML to turn into C.
            { "var t = \"<label/>\"\nappend(\"box\", t)", "string that the script writes out" },
            { "var t = \"<label/>\"\nbar.add(t)", "string that the script writes out" },
            { "bar.add(\"<label text='$1'/>\")", "slot" },
        };
        for (const auto &k : cases) {
            const Result r = compile(QString::fromLatin1(k.script));
            QVERIFY2(!r.ok || !*k.word, k.script);
            QVERIFY2(r.errors.join('\n').contains(QString::fromLatin1(k.word)), qPrintable(r.errors.join('\n')));
        }
    }

    void compilesBind()
    {
        const QList<ElementId> ids = { { QStringLiteral("bar"), QStringLiteral("ui_main_bar"), QStringLiteral("slider") },
                                       { QStringLiteral("lab"), QStringLiteral("ui_main_lab"), QStringLiteral("label") } };
        const Result r = compile(QStringLiteral("var n = 1\nbind lab.text = bar.value + n\nbind lab.w = bar.value\n"), ids);
        QVERIFY2(r.errors.isEmpty(), qPrintable(r.errors.join('\n')));
        QVERIFY(r.features.contains(QStringLiteral("bind")));
        QCOMPARE(r.bindings, 2);
        // The first reads a variable, the second doesn't.
        QVERIFY2(r.code.contains(QStringLiteral("b_main_1, 1)")), qPrintable(r.code));
        QVERIFY2(r.code.contains(QStringLiteral("b_main_2, 0)")), qPrintable(r.code));
    }

    void aBindingSeesNoLocals()
    {
        const QList<ElementId> ids = { { QStringLiteral("lab"), QStringLiteral("ui_main_lab"), QStringLiteral("label") } };
        const Result r = compile(QStringLiteral("func f() {\n    var x = 3\n    bind lab.w = x\n}\n"), ids);
        QVERIFY(!r.ok);
        QVERIFY2(r.errors.join('\n').contains(QStringLiteral("local")), qPrintable(r.errors.join('\n')));
        // The target can be a local, because the statement runs when the script reaches it.
        const Result t = compile(QStringLiteral("func f() {\n    var t = find(\"lab\")\n    bind t.w = 5\n}\n"), ids);
        QVERIFY2(t.errors.isEmpty(), qPrintable(t.errors.join('\n')));
    }

    void compilesOn()
    {
        const QList<ElementId> ids = { { QStringLiteral("b"), QStringLiteral("ui_main_b") } };
        const Result r = compile(QStringLiteral("var n = 0\non b.click { n = n + event }\non b.click { n = 5 }\non b.submit { n = 2 }\n"), ids);
        QVERIFY2(r.errors.isEmpty(), qPrintable(r.errors.join('\n')));
        QVERIFY(r.features.contains(QStringLiteral("on")));
        QCOMPARE(r.onHandlers, 3);
        QVERIFY2(r.code.contains(QStringLiteral("muis_on(")), qPrintable(r.code));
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

    void onCannotAttachToADialog()
    {
        // Run in the runtime: `on ask.click {...}` for a dialog logs "no such element or member" and stops the
        // script, because the runtime keeps no handler record for a dialog. The export says so too.
        const QList<ElementId> ids = { { QStringLiteral("ask"), QStringLiteral("ui_main_ask"), QStringLiteral("dialog") } };
        const Result r = compile(QStringLiteral("on ask.click { }\n"), ids);
        QVERIFY(!r.ok);
        QVERIFY2(r.errors.join('\n').contains(QStringLiteral("onchoice")), qPrintable(r.errors.join('\n')));
    }

    void onWorksInsideABlock()
    {
        // The runtime attaches an `on` inside a function, an if, or a while, and the handler sees the globals.
        const QList<ElementId> ids = { { QStringLiteral("b"), QStringLiteral("ui_main_b") } };
        for (const char *text : { "var n = 0\nfunc arm() { on b.click { n = 1 } }\narm()\n", "var n = 0\nif 1 { on b.click { n = 1 } }\n",
                                  "var n = 0\nvar i = 0\nwhile i < 1 {\n    on b.click { n = i }\n    i = i + 1\n}\n" }) {
            const Result r = compile(QString::fromLatin1(text), ids);
            QVERIFY2(r.errors.isEmpty(), qPrintable(QString::fromLatin1(text) + r.errors.join('\n')));
            QCOMPARE(r.onHandlers, 1);
        }
    }

    void anOnBodyDoesNotSeeTheLocalsOfTheFunctionThatAttachedIt()
    {
        // The body runs when the event arrives, with no caller, so it reads globals and not the locals of the function that ran `on`.
        const Result r = compile(QStringLiteral("func arm() {\n    var local = 1\n    on b.click { local = 2 }\n}\narm()\n"), { { QStringLiteral("b"), QStringLiteral("ui_main_b") } });
        QVERIFY(!r.ok);
        QVERIFY2(r.errors.join('\n').contains(QStringLiteral("local")), qPrintable(r.errors.join('\n')));
    }

    void anOnBodyKeepsItsOwnVariables()
    {
        // The body is a function of its own, so it may declare a variable and read a global.
        const Result r = compile(QStringLiteral("var n = 0\non b.click { var q = n\n    q = q + 1 }\n"), { { QStringLiteral("b"), QStringLiteral("ui_main_b") } });
        QVERIFY2(r.errors.isEmpty(), qPrintable(r.errors.join('\n')));
    }

    void compilesStore()
    {
        const Result r = compile(QStringLiteral("store.vol = 30\nvar x = store.vol + store.get(\"other\", 4)\n"));
        QVERIFY2(r.errors.isEmpty(), qPrintable(r.errors.join('\n')));
        QVERIFY(r.features.contains(QStringLiteral("store")));
        QVERIFY2(r.code.contains(QStringLiteral("muis_store_set(\"vol\", 30)")), qPrintable(r.code));
        QVERIFY2(r.code.contains(QStringLiteral("muis_store_get(\"vol\")")), qPrintable(r.code));
        QVERIFY2(r.code.contains(QStringLiteral("muis_store_get_or(")), qPrintable(r.code));
    }

    void storeKeysAndMethodsAreChecked()
    {
        // The runtime reads a key of at most 23 characters after `store.`, and the store has one method.
        const Result k = compile(QStringLiteral("store.abcdefghijklmnopqrstuvwx = 1\n"));
        QVERIFY(!k.ok);
        QVERIFY2(k.errors.join('\n').contains(QStringLiteral("23")), qPrintable(k.errors.join('\n')));
        QVERIFY(compile(QStringLiteral("store.abcdefghijklmnopqrstuvw = 1\n")).ok);
        QVERIFY(!compile(QStringLiteral("var x = store.put(\"a\", 1)\n")).ok);
        QVERIFY(!compile(QStringLiteral("var x = store\n")).ok);
    }

    void aScriptNamedStoreKeepsItsMeaning()
    {
        // A variable called `store` wins over the store, as in the runtime.
        const Result r = compile(QStringLiteral("var store = 3\nvar y = store + 1\n"));
        QVERIFY2(r.errors.isEmpty(), qPrintable(r.errors.join('\n')));
        QVERIFY(!r.features.contains(QStringLiteral("store")));
    }

    void namesTheLine()
    {
        const Result r = compile(QStringLiteral("var a = 1\n\nvar b = oops + 1\n"));
        QVERIFY(!r.ok);
        QVERIFY2(r.errors.join('\n').contains(QStringLiteral("main.screen:3:")), qPrintable(r.errors.join('\n')));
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
