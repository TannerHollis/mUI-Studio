// Tests Studio's use of the typed script language: the check that gives the
// editor its problems, and that the compiler and VM build into Studio.
#include <QtTest>

#include "core/ScriptCheck.h"
#include "mg_sc.h"

using ScriptCheck::checkTyped;

class TestSc : public QObject {
    Q_OBJECT
private slots:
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
        const QHash<int, QByteArray> screen{ { 1, "<mgui><label id=\"status\"/></mgui>" } };
        QVERIFY(checkTyped(blocks, {}, screen).isEmpty());
        QVERIFY(!checkTyped(blocks).isEmpty());
        // The root script sees no element of a screen.
        QVERIFY(!checkTyped({ { blocks[0].text } }, {}, screen).isEmpty());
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
        const mg_sc_source_t unit{ "script", text.constData(), size_t(text.size()), 1 };
        mg_sc_input_t in{};
        in.units = &unit;
        in.unit_count = 1;
        mg_sc_result_t made{};
        QVERIFY(mg_sc_compile(&in, &made));
        mg_sc_vm_t vm;
        quint32 memory[64];
        QCOMPARE(mg_sc_init(&vm, made.image, made.size, memory, sizeof memory, nullptr, 0, nullptr), MG_SC_OK);
        mg_sc_value_t arg, out;
        arg.i = 21;
        QCOMPARE(mg_sc_call(&vm, "twice", "ii", &arg, &out), MG_SC_OK);
        QCOMPARE(out.i, 42);
        mg_sc_result_free(&made);
    }
};

QTEST_GUILESS_MAIN(TestSc)
#include "test_sc.moc"
