// SPDX-License-Identifier: GPL-3.0-only
// Tests Studio's use of the typed script language: the check that gives the
// editor its problems, and that the compiler and VM build into Studio.
#include <QtTest>

#include "core/ScriptCheck.h"
#include "core/ScriptIntel.h"
#include "core/ScriptSyntax.h"
#include "mui/mui_sc.h"

using ScriptCheck::checkTyped;

class TestSc : public QObject {
    Q_OBJECT
private slots:
    void theTypedEditorColorsAndHintsCalls()
    {
        using ScriptSyntax::Kind;
        bool comment = false;
        const QSet<QString> ids{ "bar" };
        QList<ScriptSyntax::Span> s = ScriptSyntax::highlightTypedLine("int x = after(10, f); bar->animate(\"value\", 1, 2); // done", ids, comment);
        QVERIFY(!comment);
        QVERIFY(s.contains({ 0, 3, Kind::Keyword }));
        QVERIFY(s.contains({ 8, 5, Kind::Builtin }));
        QVERIFY(s.contains({ 22, 3, Kind::Element }));
        QVERIFY(s.contains({ 27, 7, Kind::Builtin }));
        QCOMPARE(s.last().kind, Kind::Comment);
        ScriptSyntax::highlightTypedLine("/* a", ids, comment);
        QVERIFY(comment);
        s = ScriptSyntax::highlightTypedLine("if */ if", ids, comment);
        QVERIFY(!comment);
        QCOMPARE(s.size(), 2);
        QCOMPARE(s.first().kind, Kind::Comment);

        ScriptIntel::Scope scope;
        scope.names.append({ "mean", "float mean(const int v[], int n)", QString(), true });
        auto hint = [&](const QString &text) {
            const ScriptIntel::Call c = ScriptIntel::callAtTyped(text, int(text.size()), scope);
            return c.valid ? QString("%1 @%2").arg(ScriptIntel::signatureText(c)).arg(c.argument) : QString();
        };
        QCOMPARE(hint("void f() { mean(a, "), QString("mean(const int v[], int n) → float @1"));
        QCOMPARE(hint("void f() { after("), QString("after(int ms, f) → int @0"));
        QCOMPARE(hint("void f() { bar->animate(\"val"), QString("bar.animate(\"member\", int to, int ms, \"ease\") → bool @0"));
        QCOMPARE(hint("void f() { mean(a[1], g(2), "), QString("mean(const int v[], int n) → float @2"));
        QCOMPARE(hint("void f() { // mean("), QString());
        QCOMPARE(hint("void f() { if ("), QString());
    }

    void aRightScriptHasNoProblems()
    {
        QVERIFY(checkTyped({}).isEmpty());
        QVERIFY(checkTyped({ { "int twice(int x) { return x * 2; }\n" } }).isEmpty());
    }

    void aProblemSaysWhereItIs()
    {
        const auto problems = checkTyped({ { "int f() {\n    return nothing;\n}\n" } });
        QCOMPARE(problems.size(), 1);
        QCOMPARE(problems[0].block, 0);
        QCOMPARE(problems[0].line, 2);
        QCOMPARE(problems[0].column, 12);
        QCOMPARE(problems[0].length, 7);
    }

    void columnsCountCharactersNotBytes()
    {
        // The two letters in the comment are two bytes each in UTF-8.
        const auto problems = checkTyped({ { QString::fromUtf8("/* \xc3\xa9\xc3\xa9 */ int a = nothing;\n") } });
        QCOMPARE(problems.size(), 1);
        QCOMPARE(problems[0].column, 18);
        QCOMPARE(problems[0].length, 7);
    }

    void blocksAreOneProgramAndKeepTheirLineNumbers()
    {
        const auto problems = checkTyped({ { "int one() { return 1; }\n", 10 }, { "int two() {\n    return one() + nothing;\n}\n", 40 } });
        QCOMPARE(problems.size(), 1);
        QCOMPARE(problems[0].block, 1);
        QCOMPARE(problems[0].line, 41);
        QCOMPARE(problems[0].column, 20);
    }

    void anIdOfTheScreenIsAName()
    {
        const QList<ScriptCheck::TypedBlock> blocks{ { "void show() { status->text = \"Ready\"; }", 1, 1 } };
        const QHash<int, QByteArray> screen{ { 1, "<mui><label id=\"status\"/></mui>" } };
        QVERIFY(checkTyped(blocks, {}, screen).isEmpty());
        QVERIFY(!checkTyped(blocks).isEmpty());
        // The root script sees no element of a screen.
        QVERIFY(!checkTyped({ { blocks[0].text } }, {}, screen).isEmpty());
    }

    void completionKnowsTheNamesAndTheMembers()
    {
        const QString text = "int count;\nvoid show(int extra) {\n    int local = extra;\n    co\n}\n";
        ScriptIntel::Scope scope;
        scope.elements.insert("level", "slider");
        scope.names = ScriptCheck::typedNames({ { text, 1, 1 } }, "board int adc_read(int channel);",
                                              { { 1, "<mui><slider id=\"level\"/></mui>" } });
        auto offered = [&](const QString &typed, int at) {
            QStringList out;
            for (const auto &i : ScriptIntel::completeTyped(typed, at, scope)) out << i.label;
            return out;
        };
        const int inside = int(text.indexOf("co\n}")) + 2;
        QCOMPARE(offered(text, inside), (QStringList{ "count", "const", "continue" }));
        QString more = text;
        more.replace("    co\n", "    lo\n");
        QVERIFY(offered(more, inside).contains("local"));               // a local, in its function
        QVERIFY(!offered(text + "lo", int(text.size()) + 2).contains("local"));
        QVERIFY(offered("adc", 3).contains("adc_read"));
        QCOMPARE(offered("level->v", 8), QStringList{ "value" });
        QVERIFY(!offered("level->", 7).contains("text"));
        QVERIFY(offered("// co", 5).isEmpty());
        QVERIFY(offered("\"co", 3).isEmpty());
    }

    void theBoardDeclarationsAreChecked()
    {
        const QString board = "board int adc_read(int channel);\n";
        const QString script = "int f() { return adc_read(1); }\n";
        QVERIFY(checkTyped({ { script } }, board).isEmpty());
        QVERIFY(!checkTyped({ { script } }).isEmpty());
        const auto problems = checkTyped({ { "int a = 0;\n" } }, "board nothing x();\n");
        QVERIFY(!problems.isEmpty());
        QCOMPARE(problems[0].block, ScriptCheck::kBoard);
    }

    void staticInTheRootScriptIsAWarning()
    {
        const auto root = checkTyped({ { "static int n = 0;\n" } });
        QCOMPARE(root.size(), 1);
        QVERIFY(root[0].warning);
        QVERIFY(checkTyped({ { "static int n = 0;\n", 1, 1 } }).isEmpty());
    }

    void theVmRunsWhatTheCompilerMakes()
    {
        const QByteArray text = "int twice(int x) { return x * 2; }\n";
        const mui_sc_source_t unit{ "script", text.constData(), size_t(text.size()), 1 };
        mui_sc_input_t in{};
        in.units = &unit;
        in.unit_count = 1;
        mui_sc_result_t made{};
        QVERIFY(mui_sc_compile(&in, &made));
        mui_sc_vm_t vm;
        quint32 memory[64];
        QCOMPARE(mui_sc_init(&vm, made.image, made.size, memory, sizeof memory, nullptr, 0, nullptr), MUI_SC_OK);
        mui_sc_value_t arg, out;
        arg.i = 21;
        QCOMPARE(mui_sc_call(&vm, "twice", "ii", &arg, &out), MUI_SC_OK);
        QCOMPARE(out.i, 42);
        mui_sc_result_free(&made);
    }
};

QTEST_GUILESS_MAIN(TestSc)
#include "test_sc.moc"
