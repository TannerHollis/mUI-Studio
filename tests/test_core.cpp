// Tests for the document model, the XML round trip, undo, and the renderer.
#include <QtTest>

#include "core/Commands.h"
#include "core/Document.h"
#include "core/Schema.h"
#include "core/XmlIO.h"
#include "core/ScriptCheck.h"
#include "core/ScriptSyntax.h"
#include "render/Renderer.h"

extern "C" {
#include "mgui/mg_rt_schema.h"
}

class CoreTest : public QObject {
    Q_OBJECT
private slots:
    void roundTripKeepsEverything()
    {
        const QString xml =
            "<?mgui-studio width=\"240\" height=\"160\" format=\"gray8\"?>\n"
            "<mgui>\n"
            "  <!-- the header -->\n"
            "  <label id=\"title\" x=\"10\" y=\"8\" color=\"#336699\">Hello &amp; welcome</label>\n"
            "  <panel id=\"box\" x=\"0\" y=\"40\" w=\"50%\" h=\"80\" bg=\"#202020\">\n"
            "    <checkbox id=\"c\" text=\"Remember\" checked/>\n"
            "  </panel>\n"
            "  <script type=\"micropython\"><![CDATA[\nif 1 < 2: pass\n]]></script>\n"
            "</mgui>\n";
        XmlResult r = XmlIO::parse(xml);
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.device.width, 240);
        QCOMPARE(r.device.format, QString("gray8"));
        QCOMPARE(XmlIO::write(r.root.get(), r.device), xml);
    }

    void readsTolerantSyntax()
    {
        XmlResult r = XmlIO::parse("<mgui><button id='a' disabled>OK</button></mgui>");
        QVERIFY(r.ok());
        const Node *b = r.root->children.at(0);
        QCOMPARE(b->attr("id"), QString("a"));
        QVERIFY(b->has("disabled"));
        QCOMPARE(b->text, QString("OK"));
    }

    void reportsErrorsWithLines()
    {
        XmlResult r = XmlIO::parse("<mgui>\n<label>\n</panel>\n</mgui>");
        QVERIFY(!r.ok());
        QCOMPARE(r.errorLine, 3);
        QVERIFY(!XmlIO::parse("<mgui>").ok());
        QVERIFY(!XmlIO::parse("").ok());
        QVERIFY(!XmlIO::parse("<mgui/><mgui/>").ok());
    }

    void undoRedoAndMerging()
    {
        Document doc;
        Node *n = Edit::add(&doc, doc.root(), "button", QPoint(4, 5));
        QVERIFY(n);
        QCOMPARE(n->attr("x"), QString("4"));
        Edit::setAttr(&doc, n, "x", QString("10"));
        Edit::setAttr(&doc, n, "x", QString("11"));      // merges with the step before
        QCOMPARE(doc.undo()->count(), 2);
        doc.undo()->undo();
        QCOMPARE(n->attr("x"), QString("4"));
        doc.undo()->undo();                              // the add itself
        QCOMPARE(doc.root()->children.size(), 0);
        doc.undo()->redo();
        QCOMPARE(doc.root()->children.size(), 1);
        QCOMPARE(doc.find(n->uid), n);                   // the same node comes back
    }

    void removeAndRestore()
    {
        Document doc;
        Node *p = Edit::add(&doc, doc.root(), "panel", QPoint(0, 0));
        Node *c = Edit::add(&doc, p, "label", QPoint(1, 1));
        const quint64 cuid = c->uid;
        Edit::remove(&doc, { p });
        QCOMPARE(doc.root()->children.size(), 0);
        QVERIFY(!doc.find(cuid));
        doc.undo()->undo();
        QVERIFY(doc.find(cuid));
        QCOMPARE(doc.root()->children.size(), 1);
    }

    void moveBetweenParents()
    {
        Document doc;
        Node *p = Edit::add(&doc, doc.root(), "panel", QPoint(0, 0));
        Node *l = Edit::add(&doc, doc.root(), "label", QPoint(0, 0));
        Edit::move(&doc, l, p, 0);
        QCOMPARE(l->parent, p);
        doc.undo()->undo();
        QCOMPARE(l->parent, doc.root());
        Edit::move(&doc, p, p, 0);                       // a panel can't go inside itself
        QCOMPARE(p->parent, doc.root());
    }

    void uniqueIds()
    {
        Document doc;
        Node *a = Edit::add(&doc, doc.root(), "button", QPoint());
        Node *b = Edit::add(&doc, doc.root(), "button", QPoint());
        QVERIFY(a->attr("id") != b->attr("id"));
        Node *c = Edit::duplicate(&doc, a);
        QVERIFY(c->attr("id") != a->attr("id"));
    }

    void schemaMatchesRuntimeNames()
    {
        for (const char *tag : { "panel", "label", "button", "checkbox", "toggle", "slider", "progress",
                                 "separator", "textfield", "image" })
            QVERIFY2(Schema::find(tag), tag);
        QVERIFY(Schema::property("button", "onclick"));
        QVERIFY(Schema::property("slider", "max"));
        QVERIFY(!Schema::property("button", "nonsense"));
    }

    void rendererDrawsAndReportsRects()
    {
        Document doc;
        doc.setDevice({ 200, 120, "argb8888" });
        Node *b = Edit::add(&doc, doc.root(), "button", QPoint(20, 30));
        doc.setAttr(b, "w", QString("80"));
        doc.setAttr(b, "h", QString("28"));
        const RenderResult r = Renderer::instance().render(doc);
        QCOMPARE(r.image.size(), QSize(200, 120));
        QVERIFY(r.problems.isEmpty());
        QVERIFY(r.rects.contains(b->uid));
        QCOMPARE(r.rects.value(b->uid), QRect(20, 30, 80, 28));
        // The button changes the pixels it covers.
        QVERIFY(r.image.pixel(60, 44) != r.image.pixel(150, 100));
    }

    // A screen with an <image> loads, and the canvas shows a stand-in for the picture.
    void anImageDoesNotBreakTheLoad()
    {
        Document doc;
        QString error;
        QVERIFY2(XmlIO::load(doc, QStringLiteral(MGUI_ROOT_DIR "/studio/tests/export/settings.xml"), &error), qPrintable(error));
        const RenderResult r = Renderer::instance().render(doc);
        QVERIFY2(r.problems.isEmpty(), qPrintable(r.problems.join("; ")));
        // The canvas is not one flat color, and the image area has the stand-in's pixels.
        QSet<QRgb> colors;
        for (int y = 0; y < r.image.height(); y += 4)
            for (int x = 0; x < r.image.width(); x += 4) colors.insert(r.image.pixel(x, y));
        QVERIFY(colors.size() > 4);
        Node *img = nullptr;
        for (Node *n : doc.root()->children) if (n->tag == "image") img = n;
        QVERIFY(img);
        const QRect area = r.rects.value(img->uid);
        QVERIFY(area.width() >= 8 && area.height() >= 8);
        QSet<QRgb> inside;
        for (int y = area.top(); y <= area.bottom(); ++y)
            for (int x = area.left(); x <= area.right(); ++x) inside.insert(r.image.pixel(x, y));
        QVERIFY(inside.size() >= 2);
    }

    // ---- the script highlighter

    static QStringList marked(const QString &line, const QSet<QString> &ids = {})
    {
        QStringList out;
        for (const ScriptSyntax::Span &s : ScriptSyntax::highlightLine(line, ids)) {
            const char *k[] = { "kw", "fn", "str", "num", "cmt", "el", "mem" };
            out << QStringLiteral("%1:%2").arg(k[int(s.kind)], line.mid(s.start, s.length));
        }
        return out;
    }

    void highlighterFindsTheKinds()
    {
        QCOMPARE(marked("var n = 12"), QStringList({ "kw:var", "num:12" }));
        QCOMPARE(marked("if x > 0x1F { return 1 }"), QStringList({ "kw:if", "num:0x1F", "kw:return", "num:1" }));
        QCOMPARE(marked("print \"hi # not a comment\", 'a'"), QStringList({ "kw:print", "str:\"hi # not a comment\"", "str:'a'" }));
        QCOMPARE(marked("x = 1 # the rest"), QStringList({ "num:1", "cmt:# the rest" }));
        QCOMPARE(marked("print \"open"), QStringList({ "kw:print", "str:\"open" }));
    }

    void highlighterKnowsBuiltinsElementsAndMembers()
    {
        const QSet<QString> ids = { "bar", "vol" };
        // A function is a builtin only when it is called, so a variable called `text` stays plain.
        QCOMPARE(marked("text = text()", ids), QStringList({ "fn:text" }));
        QCOMPARE(marked("set(bar, \"value\", 5)", ids), QStringList({ "fn:set", "el:bar", "str:\"value\"", "num:5" }));
        // After a dot: a method that is called is a builtin, and any other word is a member.
        QCOMPARE(marked("bar.show()", ids), QStringList({ "el:bar", "fn:show" }));
        QCOMPARE(marked("bar.value = vol.value", ids), QStringList({ "el:bar", "mem:value", "el:vol", "mem:value" }));
        QCOMPARE(marked("bar.value = vol.show", ids), QStringList({ "el:bar", "mem:value", "el:vol", "mem:show" }));
        // The event constants, and words that are in no group.
        QCOMPARE(marked("on bar.change { call(\"f\", CLICK) }", ids), QStringList({ "kw:on", "el:bar", "mem:change", "fn:call", "str:\"f\"", "fn:CLICK" }));
        QCOMPARE(marked("somethingElse", ids), QStringList());
        // A name that starts with a keyword is not the keyword.
        QCOMPARE(marked("variable = 1"), QStringList({ "num:1" }));
    }

    // ---- the script check

    void checkFindsMistakesWithLines()
    {
        QVERIFY(ScriptCheck::check("var n = 1\nn = n + 1\n", {}).isEmpty());
        QVERIFY(ScriptCheck::check("", {}).isEmpty());
        const auto p = ScriptCheck::check("var n = 1\nnothing()\nvar m = 2", {});
        QCOMPARE(p.size(), 1);
        QCOMPARE(p[0].line, 2);
        QVERIFY(!p[0].exportOnly);
        QVERIFY(p[0].message.contains("nothing"));
        // A syntax error carries its line too.
        const auto s = ScriptCheck::check("var a = 1\nvar b = (2\n", {});
        QVERIFY(!s.isEmpty());
        QCOMPARE(s[0].line, 2);
    }

    void checkMarksWhatTheCExportRefuses()
    {
        // The parser stops at `on` and `bind`, so each gets its own script.
        const auto o = ScriptCheck::check("var n = 1\non bar.click { n = 2 }\n", { "bar" });
        QCOMPARE(o.size(), 1);
        QCOMPARE(o[0].line, 2);
        QVERIFY(o[0].exportOnly);
        const auto p = ScriptCheck::check("var n = 1\nvar m = 2\nstore.volume = 30\n", { "bar" });
        QVERIFY(!p.isEmpty());
        for (const auto &x : p) QVERIFY2(x.exportOnly, qPrintable(x.message));
        QVERIFY(std::any_of(p.begin(), p.end(), [](const auto &x) { return x.line == 3; }));
    }

    void checkKnowsTheElementsOfTheScreen()
    {
        QVERIFY(ScriptCheck::check("bar.value = 5", { "bar" }).isEmpty());
        QVERIFY(!ScriptCheck::check("baz.value = 5", { "bar" }).isEmpty());
    }

    void rendererFollowsDeviceChanges()
    {
        Document doc;
        doc.setDevice({ 100, 80, "rgb565" });
        QCOMPARE(Renderer::instance().render(doc).image.size(), QSize(100, 80));
        doc.setDevice({ 64, 32, "mono1" });
        const RenderResult r = Renderer::instance().render(doc);
        QCOMPARE(r.image.size(), QSize(64, 32));
        const QRgb px = r.image.pixel(5, 5);
        QVERIFY(qRed(px) == qGreen(px) && qGreen(px) == qBlue(px));
        QVERIFY(qRed(px) == 0 || qRed(px) == 255);
    }

    // The runtime's table is the list of what a document can say. Studio adds
    // labels and defaults to it, but it can't offer a property the runtime lacks.
    void everyPropertyIsInTheRuntimeTable()
    {
        auto inTable = [](const QString &tag, const QString &name) {
            for (size_t i = 0; i < mg_rt_schema_count(); ++i) {
                const mg_rt_schema_row_t *r = mg_rt_schema_at(i);
                if (QLatin1String(r->name) == name && (QLatin1String(r->tag) == QLatin1String("*") || QLatin1String(r->tag) == tag))
                    return true;
            }
            return false;
        };
        for (const TagDef &t : Schema::tags()) {
            QVERIFY2(mg_rt_schema_has_tag(t.tag.toUtf8().constData()), qPrintable(t.tag));
            for (const PropDef &p : Schema::propertiesFor(t.tag)) {
                if (p.name == QLatin1String("text") && t.hasText) continue;     // the element's text content
                QVERIFY2(inTable(t.tag, p.name), qPrintable(t.tag + "." + p.name));
            }
        }
    }

    void aTabViewStartsWithTabsAndADialogHasNoPosition()
    {
        Document doc;
        Node *tabs = Edit::add(&doc, doc.root(), "tabview", QPoint(4, 4));
        QCOMPARE(tabs->children.size(), 2);
        QCOMPARE(tabs->children[0]->attr("title"), QString("Tab 1"));
        QCOMPARE(tabs->children[1]->attr("title"), QString("Tab 2"));
        Node *dlg = Edit::add(&doc, doc.root(), "dialog", QPoint(4, 4));
        QVERIFY(!dlg->has("x") && !dlg->has("w"));
        QCOMPARE(dlg->attr("open"), QString("true"));
        for (const PropDef &p : Schema::propertiesFor("dialog")) QVERIFY(p.name != "x" && p.name != "w");
        doc.undo()->undo();
        QCOMPARE(doc.root()->children.size(), 1);
        QCOMPARE(doc.root()->children[0]->children.size(), 2);     // the tab view kept its tabs
    }
};

QTEST_MAIN(CoreTest)
#include "test_core.moc"
