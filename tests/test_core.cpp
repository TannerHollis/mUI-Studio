// Tests for the document model, the XML round trip, undo, and the renderer.
#include <QtTest>
#include <functional>

#include "core/Arrange.h"
#include "core/Commands.h"
#include "core/Document.h"
#include "core/Schema.h"
#include "core/StyleRules.h"
#include "core/XmlIO.h"
#include "core/ScriptIntel.h"
#include "core/Project.h"
#include "core/Session.h"
#include <QTemporaryDir>
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QStandardPaths>
#include "core/Exporter.h"
#include "core/ScriptCheck.h"
#include "core/TsToC.h"
#include "core/ScriptSyntax.h"
#include "render/Renderer.h"

extern "C" {
#include "mui/mui_rt_schema.h"
}

class CoreTest : public QObject {
    Q_OBJECT
private slots:
    void roundTripKeepsEverything()
    {
        const QString xml =
            "<?mui-studio width=\"240\" height=\"160\" format=\"gray8\"?>\n"
            "<mui>\n"
            "  <!-- the header -->\n"
            "  <label id=\"title\" x=\"10\" y=\"8\" color=\"#336699\">Hello &amp; welcome</label>\n"
            "  <panel id=\"box\" x=\"0\" y=\"40\" w=\"50%\" h=\"80\" bg=\"#202020\">\n"
            "    <checkbox id=\"c\" text=\"Remember\" checked/>\n"
            "  </panel>\n"
            "  <script type=\"micropython\"><![CDATA[\nif 1 < 2: pass\n]]></script>\n"
            "</mui>\n";
        XmlResult r = XmlIO::parse(xml);
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.device.width, 240);
        QCOMPARE(r.device.format, QString("gray8"));
        QCOMPARE(XmlIO::write(r.root.get(), r.device), xml);
    }

    // Files from before the rename keep their display, and are written with the new names.
    void windowsLineEndingsBecomeLineFeeds()
    {
        const XmlResult r = XmlIO::parse(QStringLiteral("<mui>\r\n<script><![CDATA[a\r\nb]]></script>\r\n</mui>"));
        QVERIFY(r.ok());
        QCOMPARE(r.root->children.last()->text.contains(QLatin1Char('\r')), false);
    }
    void readsTheOldDeviceLine()
    {
        XmlResult r = XmlIO::parse("<?mgui-studio width=\"240\" height=\"160\" format=\"gray8\"?>\n<mgui/>\n");
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.device.width, 240);
        QCOMPARE(r.device.height, 160);
        QCOMPARE(r.device.format, QString("gray8"));
        QVERIFY(XmlIO::write(r.root.get(), r.device).startsWith("<?mui-studio "));
    }

    void readsTolerantSyntax()
    {
        XmlResult r = XmlIO::parse("<mui><button id='a' disabled>OK</button></mui>");
        QVERIFY(r.ok());
        const Node *b = r.root->children.at(0);
        QCOMPARE(b->attr("id"), QString("a"));
        QVERIFY(b->has("disabled"));
        QCOMPARE(b->text, QString("OK"));
    }

    void reportsErrorsWithLines()
    {
        XmlResult r = XmlIO::parse("<mui>\n<label>\n</panel>\n</mui>");
        QVERIFY(!r.ok());
        QCOMPARE(r.errorLine, 3);
        QVERIFY(!XmlIO::parse("<mui>").ok());
        QVERIFY(!XmlIO::parse("").ok());
        QVERIFY(!XmlIO::parse("<mui/><mui/>").ok());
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
        QVERIFY2(XmlIO::load(doc, QStringLiteral(MUI_ROOT_DIR "/studio/tests/export/settings.screen"), &error), qPrintable(error));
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

    // ---- the selection

    void aSelectionHasAPrimaryAndOthers()
    {
        Document doc;
        Node *a = Edit::add(&doc, doc.root(), "button", QPoint(0, 0));
        Node *b = Edit::add(&doc, doc.root(), "label", QPoint(0, 0));
        Node *c = Edit::add(&doc, doc.root(), "panel", QPoint(0, 0));
        Project project;
        Session s(&doc, &project);
        QSignalSpy spy(&s, &Session::selectionChanged);
        s.select(a);
        QCOMPARE(s.selected(), a);
        QCOMPARE(s.selection(), QList<Node *>({ a }));
        QCOMPARE(spy.count(), 1);

        s.toggle(b);                                   // adds it, and the primary stays
        s.toggle(c);
        QCOMPARE(s.selected(), a);
        QCOMPARE(s.selection(), QList<Node *>({ a, b, c }));
        QVERIFY(s.isSelected(c));
        QCOMPARE(spy.count(), 3);

        s.toggle(a);                                   // taking out the primary makes the next one primary
        QCOMPARE(s.selected(), b);
        QCOMPARE(s.selection(), QList<Node *>({ b, c }));
        s.toggle(c);
        s.toggle(c);                                   // out and in again: at the end
        QCOMPARE(s.selection(), QList<Node *>({ b, c }));

        s.select(c);                                   // a plain select drops the others
        QCOMPARE(s.selection(), QList<Node *>({ c }));
        const int before = spy.count();
        s.select(c);
        QCOMPARE(spy.count(), before);                 // nothing changed, so no signal
        s.setSelection({ b, a, b });                   // the first is the primary, and a repeat counts once
        QCOMPARE(s.selection(), QList<Node *>({ b, a }));
        s.select(nullptr);
        QVERIFY(!s.selected());
        QVERIFY(s.selection().isEmpty());
    }

    void theRootIsNeverOneOfSeveral()
    {
        Document doc;
        Node *a = Edit::add(&doc, doc.root(), "button", QPoint(0, 0));
        Project project;
        Session s(&doc, &project);
        s.select(doc.root());
        QCOMPARE(s.selected(), doc.root());            // alone, it can be selected
        s.toggle(a);
        QCOMPARE(s.selection(), QList<Node *>({ a }));
        s.setSelection({ doc.root(), a });
        QCOMPARE(s.selection(), QList<Node *>({ a }));
    }

    void anElementThatIsRemovedLeavesTheSelection()
    {
        Document doc;
        Node *a = Edit::add(&doc, doc.root(), "button", QPoint(0, 0));
        Node *b = Edit::add(&doc, doc.root(), "label", QPoint(0, 0));
        Node *c = Edit::add(&doc, doc.root(), "panel", QPoint(0, 0));
        Project project;
        Session s(&doc, &project);
        s.setSelection({ a, b, c });
        Edit::remove(&doc, { a });
        QCOMPARE(s.selection(), QList<Node *>({ b, c }));
        QCOMPARE(s.selected(), b);                     // the next one is primary
        doc.undo()->undo();                            // the element is back, and the selection doesn't grow again
        QCOMPARE(s.selection(), QList<Node *>({ b, c }));
        Edit::remove(&doc, { b, c });
        QVERIFY(s.selection().isEmpty());
    }

    // ---- the geometry of placing

    void thresholdIsSixScreenPixels()
    {
        using Arrange::thresholdFor;
        QCOMPARE(thresholdFor(1), 6);
        QCOMPARE(thresholdFor(2), 3);
        QCOMPARE(thresholdFor(3), 2);
        QCOMPARE(thresholdFor(4), 2);
        QCOMPARE(thresholdFor(6), 1);
        QCOMPARE(thresholdFor(16), 1);          // it is never 0, so a snap always has some reach
        QCOMPARE(thresholdFor(0), 6);           // a zoom that is wrong is 1
    }

    void movingSnapsToTheEdgesOfASibling()
    {
        Arrange::SnapTargets t;
        t.siblings = { QRect(0, 0, 96, 50) };
        const auto r = Arrange::snapMove(QRect(100, 200, 40, 20), t, 6);
        QCOMPARE(r.delta, QPoint(-4, 0));                // the left edge goes to the sibling's right edge, 96
        QCOMPARE(r.rect, QRect(96, 200, 40, 20));
        QCOMPARE(r.guides.size(), 1);
        QVERIFY(r.guides[0].vertical);
        QCOMPARE(r.guides[0].pos, 96.0);
        QVERIFY(!r.guides[0].center);
        QCOMPARE(r.guides[0].from, 0);                   // the line runs from the sibling to the moved element
        QCOMPARE(r.guides[0].to, 220);
    }

    void aSnapReachesExactlyTheThresholdAndNoFurther()
    {
        Arrange::SnapTargets t;
        t.siblings = { QRect(0, 0, 94, 10) };           // 6 away from a left edge at 100
        QCOMPARE(Arrange::snapMove(QRect(100, 200, 40, 20), t, 6).delta.x(), -6);
        t.siblings = { QRect(0, 0, 93, 10) };           // 7 away
        const auto r = Arrange::snapMove(QRect(100, 200, 40, 20), t, 6);
        QCOMPARE(r.delta, QPoint(0, 0));
        QVERIFY(r.guides.isEmpty());
        QCOMPARE(Arrange::snapMove(QRect(100, 200, 40, 20), t, 7).delta.x(), -7);
        QCOMPARE(Arrange::snapMove(QRect(100, 200, 40, 20), t, 0).delta, QPoint(0, 0));
    }

    void centersSnapToCenters()
    {
        Arrange::SnapTargets t;
        t.siblings = { QRect(0, 0, 100, 40) };          // its center is at x = 50
        const auto r = Arrange::snapMove(QRect(45, 200, 20, 10), t, 6);       // the center is at 55
        QCOMPARE(r.rect.x(), 40);
        QVERIFY(r.guides[0].center);
        QCOMPARE(r.guides[0].pos, 50.0);
        // The center of an odd size is half a pixel, and the guide says so. The element ends up within half a pixel of it.
        t.siblings = { QRect(0, 0, 61, 10) };           // its center is at 30.5
        const auto o = Arrange::snapMove(QRect(17, 200, 20, 10), t, 6);       // the center is at 27, and the edges are far
        QCOMPARE(o.guides[0].pos, 30.5);
        QCOMPARE(o.delta.x(), 3);                       // 3.5 is not a whole pixel
    }

    void movingSnapsToTheParentAndItsPadding()
    {
        Arrange::SnapTargets t;
        t.parent = QRect(0, 0, 320, 240);
        auto r = Arrange::snapMove(QRect(270, 100, 46, 10), t, 6);            // its right edge is 316, the parent's is 320
        QCOMPARE(r.delta.x(), 4);
        QCOMPARE(r.guides[0].pos, 320.0);
        t.padding = 8;                                  // the inner edge, 8, is nearer to a left edge at 6 than the edge at 0
        r = Arrange::snapMove(QRect(6, 100, 46, 10), t, 6);
        QCOMPARE(r.rect.x(), 8);
        // Without a parent there is nothing to snap to.
        QCOMPARE(Arrange::snapMove(QRect(6, 100, 46, 10), Arrange::SnapTargets(), 6).delta, QPoint(0, 0));
    }

    void movingSnapsToTheGridButAnElementWinsATie()
    {
        Arrange::SnapTargets t;
        t.parent = QRect(0, 0, 320, 240);
        t.grid = 10;
        auto r = Arrange::snapMove(QRect(23, 57, 40, 20), t, 6);
        QCOMPARE(r.rect.topLeft(), QPoint(20, 60));
        QVERIFY(r.guides[0].grid);
        // A sibling edge at 26 and a grid line at 20 are both 3 away from 23. The element's edge wins.
        t.siblings = { QRect(0, 0, 26, 8) };
        r = Arrange::snapMove(QRect(23, 200, 40, 20), t, 6);
        QCOMPARE(r.rect.x(), 26);
        QVERIFY(!r.guides[0].grid);
        // The grid counts from the parent's top left.
        t.siblings.clear();
        t.parent = QRect(5, 5, 300, 200);
        r = Arrange::snapMove(QRect(28, 33, 40, 20), t, 6);
        QCOMPARE(r.rect.topLeft(), QPoint(25, 35));
    }

    void resizingSnapsOnlyTheEdgesThatMove()
    {
        Arrange::SnapTargets t;
        t.siblings = { QRect(154, 300, 10, 10), QRect(0, 0, 97, 10) };
        auto r = Arrange::snapResize(QRect(100, 100, 50, 50), Arrange::EdgeRight, t, 6);
        QCOMPARE(r.rect, QRect(100, 100, 54, 50));       // the right edge goes to 154, and the left stays
        r = Arrange::snapResize(QRect(100, 100, 50, 50), Arrange::EdgeLeft, t, 6);
        QCOMPARE(r.rect, QRect(97, 100, 53, 50));        // the left edge goes to 97, and the right stays at 150
        r = Arrange::snapResize(QRect(100, 100, 50, 50), Arrange::EdgeTop, t, 6);
        QCOMPARE(r.rect, QRect(100, 100, 50, 50));       // nothing near the top edge
        // An edge can't cross the opposite one.
        t.siblings = { QRect(0, 0, 112, 10) };
        r = Arrange::snapResize(QRect(100, 100, 10, 10), Arrange::EdgeLeft, t, 20);
        QVERIFY(r.rect.width() >= 0);
        QCOMPARE(r.rect.x() + r.rect.width(), 110);
    }

    // A percent stays a percent, the way the runtime reads it: parent * n / 100, cut toward 0. A number stays a number.
    void aPercentIsNeverTurnedIntoPixels()
    {
        using namespace Arrange;
        QCOMPARE(valueLike("12", 40, 200, false).value, QString("40"));              // a number stays a number
        QCOMPARE(valueLike("", 40, 200, false).value, QString("40"));
        QCOMPARE(valueLike("50%", 100, 200, false).value, QString("50%"));           // 200 * 50 / 100
        QCOMPARE(valueLike("50%", 102, 200, false).value, QString("51%"));
        // 101 pixels is not a whole percent of 200. Without rounding, the old value stays and it says so.
        Resolved kept = valueLike("50%", 101, 200, false);
        QVERIFY(kept.kept && !kept.rounded);
        QCOMPARE(kept.value, QString("50%"));
        // With rounding, the nearest percent is written.
        Resolved near = valueLike("50%", 101, 200, true);
        QVERIFY(!near.kept && near.rounded);
        QVERIFY(near.value.endsWith('%'));
        // Whatever it writes, the runtime's formula gives back the pixels (or, rounded, a value one pixel away at most).
        for (int dim : { 100, 200, 240, 320, 479 })
            for (int px = 0; px <= dim; ++px) {
                const Resolved r = valueLike("10%", px, dim, false);
                if (r.kept) continue;
                QVERIFY(r.value.endsWith('%'));
                QCOMPARE(int(qint64(dim) * r.value.chopped(1).toInt() / 100), px);
            }
        QCOMPARE(valueLike("50%", 10, 0, false).value, QString("10"));               // no parent size known
    }

    void theParentToolsPlaceAnElementInItsParent()
    {
        using namespace Arrange;
        const QRect parent(10, 20, 100, 60);
        // Center: the extra pixel of an odd size goes after the element, as with Align.
        QCOMPARE(centerIn(QRect(0, 0, 30, 20), parent, true, true), QRect(45, 40, 30, 20));
        QCOMPARE(centerIn(QRect(0, 0, 31, 21), parent, true, true), QRect(44, 39, 31, 21));
        QCOMPARE(centerIn(QRect(5, 7, 30, 20), parent, true, false), QRect(45, 7, 30, 20));        // one axis keeps the other
        QCOMPARE(centerIn(QRect(0, 0, 130, 20), parent, true, false).left(), -5);                   // wider than the parent: it hangs out evenly
        QCOMPARE(fillParent(QRect(3, 4, 30, 20), parent, FillMode::Width), QRect(10, 4, 100, 20));
        QCOMPARE(fillParent(QRect(3, 4, 30, 20), parent, FillMode::Height), QRect(3, 20, 30, 60));
        QCOMPARE(fillParent(QRect(3, 4, 30, 20), parent, FillMode::Both), parent);
    }

    void aGapIsSetBetweenElementsInTheirOrderAlongTheAxis()
    {
        using namespace Arrange;
        // c is first along the axis, so it stays, and the others follow it in the order that they have.
        const QList<QRect> in = { QRect(100, 5, 20, 10), QRect(60, 8, 30, 10), QRect(0, 0, 10, 10) };
        const QList<QRect> out = setGaps(in, Axis::Horizontal, 4);
        QCOMPARE(out[2], QRect(0, 0, 10, 10));
        QCOMPARE(out[1], QRect(14, 8, 30, 10));
        QCOMPARE(out[0], QRect(48, 5, 20, 10));                // y never changes
        QCOMPARE(setGaps(in, Axis::Horizontal, -2)[1].left(), 8);          // a gap below 0 overlaps
        QCOMPARE(setGaps({ QRect(1, 2, 3, 4) }, Axis::Vertical, 5), QList<QRect>({ QRect(1, 2, 3, 4) }));
        QCOMPARE(setGaps(in, Axis::Vertical, 0)[0].top(), 10);
        QCOMPARE(stepOffset(3, 16, -4), QPoint(48, -12));
    }

    void theArrangeCommandsNeedEnoughElements()
    {
        auto a = [](int free, int total) { return Arrange::available(free, total); };
        QVERIFY(!a(0, 0).align && !a(0, 0).distribute && !a(0, 0).sameSize);
        QVERIFY(a(1, 1).align && !a(1, 1).distribute && !a(1, 1).sameSize);
        QVERIFY(a(2, 2).align && !a(2, 2).distribute && a(2, 2).sameSize);
        QVERIFY(a(3, 3).align && a(3, 3).distribute && a(3, 3).sameSize);
        // One child of a row is selected: its container places it, so nothing aligns. Two of them can still share a size.
        QVERIFY(!a(0, 1).align && !a(0, 1).distribute && !a(0, 1).sameSize);
        QVERIFY(!a(0, 2).align && a(0, 2).sameSize);
        // Two free ones and one child of a row: the two align, and the three don't distribute.
        QVERIFY(a(2, 3).align && !a(2, 3).distribute && a(2, 3).sameSize);
    }

    void gapsMeasureToTheNearestNeighborOnEachSide()
    {
        const QRect me(100, 100, 40, 20);
        const QList<QRect> others = { QRect(10, 95, 50, 30),        // left, overlapping in y: gap 40
                                      QRect(70, 90, 10, 50),        // left and nearer: gap 20
                                      QRect(180, 110, 20, 5),       // right: gap 40
                                      QRect(100, 20, 40, 30),       // above: gap 50
                                      QRect(300, 300, 5, 5) };      // not beside anything
        auto g = Arrange::gaps(me, others);
        QCOMPARE(g.size(), 3);                                       // no neighbor below, and no parent
        QCOMPARE(g[0].value, 20);
        QVERIFY(g[0].horizontal);
        QCOMPARE(g[0].from, QPoint(80, 110));                        // from the neighbor's right edge, at the middle of the overlap
        QCOMPARE(g[0].to, QPoint(100, 110));
        QCOMPARE(g[1].value, 40);
        QCOMPARE(g[1].to, QPoint(140, 112));
        QCOMPARE(g[2].value, 50);
        QVERIFY(!g[2].horizontal);
        // With a parent, a bare side measures to its edge. A side that touches has nothing to show.
        g = Arrange::gaps(me, others, QRect(0, 0, 320, 240));
        QCOMPARE(g.size(), 4);
        QCOMPARE(g[3].value, 240 - 120);
        QCOMPARE(g[3].from, QPoint(120, 240));
        g = Arrange::gaps(me, { QRect(60, 100, 40, 20) });           // its right edge is at 100: touching
        QVERIFY(g.isEmpty());
        // An overlapping neighbor is not on any side.
        QVERIFY(Arrange::gaps(me, { QRect(90, 90, 30, 30) }).isEmpty());
    }

    void guidesAreSnapLinesThatWinATie()
    {
        Arrange::SnapTargets t;
        t.xLines = { 120 };
        t.yLines = { 50 };
        // The left edge, 100, is 20 from the guide: out of reach. The right edge, 117, is 3 from it.
        auto r = Arrange::snapMove(QRect(77, 10, 40, 20), t, 6);
        QCOMPARE(r.rect.x(), 80);                        // the right edge is on 120
        QVERIFY(r.guides[0].vertical);
        QCOMPARE(r.guides[0].pos, 120.0);
        // A center snaps to a guide too: the middle of 20 high at y 38 is 48, 2 from the line at 50.
        r = Arrange::snapMove(QRect(300, 38, 40, 20), t, 6);
        QCOMPARE(r.rect.y(), 40);
        // A sibling edge at 114 and the guide at 120 are both 3 from the right edge at 117. The guide that you placed wins the tie.
        t.siblings = { QRect(114, 100, 20, 10) };
        r = Arrange::snapMove(QRect(77, 10, 40, 20), t, 6);
        QCOMPARE(r.rect.x(), 80);
        // Resizing snaps the edge to a guide.
        const auto rs = Arrange::snapResize(QRect(10, 10, 108, 20), Arrange::EdgeRight, t, 6);
        QCOMPARE(rs.rect.width(), 110);
    }

    void aProjectKeepsTheGuidesOfItsScreensAndUndoesThem()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("p.muiproj"), "p");
        p.screens = { "a", "b" };
        p.edit("Add guides", [](Project &q) {
            q.guides["a"] = { { true, 80 }, { false, 40 } };
        });
        QString error;
        QVERIFY(p.save(&error));
        Project q;
        QVERIFY2(q.load(dir.filePath("p.muiproj"), &error), qPrintable(error));
        QCOMPARE(q.screens, QStringList({ "a", "b" }));
        QCOMPARE(q.guides.value("a"), QList<ScreenGuide>({ { true, 80 }, { false, 40 } }));
        QVERIFY(!q.guides.contains("b"));                   // a screen with none writes no <guide>
        QVERIFY(Project::toXml(p).contains("<guide x=\"80\"/>"));
        QVERIFY(Project::toXml(p).contains("<guide y=\"40\"/>"));
        p.undo()->undo();
        QVERIFY(p.guides.isEmpty());
        p.undo()->redo();
        QCOMPARE(p.guides.value("a").size(), 2);
    }

    void zStepsMoveTheSelectionOnePlace()
    {
        using Steps = QList<std::pair<int, int>>;
        // One element in the middle of four goes one place forward, or back.
        QCOMPARE(Arrange::zSteps({ false, true, false, false }, 1), Steps({ { 1, 2 } }));
        QCOMPARE(Arrange::zSteps({ false, true, false, false }, -1), Steps({ { 1, 0 } }));
        // At the end, nothing moves.
        QCOMPARE(Arrange::zSteps({ false, false, true }, 1), Steps());
        QCOMPARE(Arrange::zSteps({ true, false, false }, -1), Steps());
        QCOMPARE(Arrange::zSteps({ false, false }, 1), Steps());
        QCOMPARE(Arrange::zSteps({}, 1), Steps());
        // A run moves as one: 1 and 2 pass 3 (one after the other), or pass 0. The order inside it stays.
        QCOMPARE(Arrange::zSteps({ false, true, true, false }, 1), Steps({ { 2, 3 }, { 1, 3 } }));
        QCOMPARE(Arrange::zSteps({ false, true, true, false }, -1), Steps({ { 1, 0 }, { 2, 0 } }));
        // Two apart each pass their own neighbor. The one at the end stays when its neighbor is also selected.
        QCOMPARE(Arrange::zSteps({ true, false, true, false }, 1), Steps({ { 2, 3 }, { 0, 1 } }));
        QCOMPARE(Arrange::zSteps({ false, false, true, true }, 1), Steps());
    }

    void aContainerTakesWhatAlignMeansForItsChildren()
    {
        using Arrange::AlignMode;
        using Arrange::LayoutKind;
        auto f = [](LayoutKind k, AlignMode m) { const auto s = Arrange::flexAlign(k, m); return s.attr + "=" + s.value; };
        // A row: left, center, and right are along it (justify), and top, middle, and bottom are across it (align).
        QCOMPARE(f(LayoutKind::Row, AlignMode::Left), QString("justify=start"));
        QCOMPARE(f(LayoutKind::Row, AlignMode::HCenter), QString("justify=center"));
        QCOMPARE(f(LayoutKind::Row, AlignMode::Right), QString("justify=end"));
        QCOMPARE(f(LayoutKind::Row, AlignMode::Top), QString("align=start"));
        QCOMPARE(f(LayoutKind::Row, AlignMode::VCenter), QString("align=center"));
        QCOMPARE(f(LayoutKind::Row, AlignMode::Bottom), QString("align=end"));
        // A column is the other way round.
        QCOMPARE(f(LayoutKind::Column, AlignMode::Top), QString("justify=start"));
        QCOMPARE(f(LayoutKind::Column, AlignMode::Bottom), QString("justify=end"));
        QCOMPARE(f(LayoutKind::Column, AlignMode::Left), QString("align=start"));
        QCOMPARE(f(LayoutKind::Column, AlignMode::HCenter), QString("align=center"));
        QVERIFY(!Arrange::flexAlign(LayoutKind::Grid, AlignMode::Left).isSet());
        // Distribute spreads along the main axis only.
        QCOMPARE(Arrange::flexDistribute(LayoutKind::Row, Arrange::Axis::Horizontal).value, QString("between"));
        QVERIFY(!Arrange::flexDistribute(LayoutKind::Row, Arrange::Axis::Vertical).isSet());
        QCOMPARE(Arrange::flexDistribute(LayoutKind::Column, Arrange::Axis::Vertical).attr, QString("justify"));
        QVERIFY(!Arrange::flexDistribute(LayoutKind::Column, Arrange::Axis::Horizontal).isSet());
        QVERIFY(!Arrange::flexDistribute(LayoutKind::Grid, Arrange::Axis::Horizontal).isSet());
        // What the menus offer.
        QVERIFY(Arrange::layoutAvailable(LayoutKind::Row).distributeHorizontally && !Arrange::layoutAvailable(LayoutKind::Row).distributeVertically);
        QVERIFY(Arrange::layoutAvailable(LayoutKind::Column).distributeVertically && !Arrange::layoutAvailable(LayoutKind::Column).distributeHorizontally);
        QVERIFY(Arrange::layoutAvailable(LayoutKind::Grid).align && !Arrange::layoutAvailable(LayoutKind::Grid).distributeVertically);
        QVERIFY(!Arrange::layoutAvailable(LayoutKind::None).align);
    }

    void aGridCellKeepsTheAxisThatAlignDoesNotName()
    {
        using Arrange::AlignMode;
        QCOMPARE(Arrange::gridCell("", AlignMode::Left), QString("left"));              // fill: the other axis centers
        QCOMPARE(Arrange::gridCell("left", AlignMode::Top), QString("top-left"));
        QCOMPARE(Arrange::gridCell("top-left", AlignMode::Right), QString("top-right"));
        QCOMPARE(Arrange::gridCell("top-right", AlignMode::VCenter), QString("right"));
        QCOMPARE(Arrange::gridCell("bottom-right", AlignMode::HCenter), QString("bottom"));
        QCOMPARE(Arrange::gridCell("bottom", AlignMode::VCenter), QString("center"));
        QCOMPARE(Arrange::gridCell("center", AlignMode::Bottom), QString("bottom"));
        QCOMPARE(Arrange::gridCell("fill", AlignMode::HCenter), QString("center"));
    }

    // The defaults and ranges that the panel shows are the runtime's: every attribute of Studio's schema that the runtime's table
    // gives a number range or a default has the same.
    void thePanelUsesTheRuntimesDefaultsAndRanges()
    {
        static const QRegularExpression range("^(-?\\d+)\\.\\.(-?\\d+)$");
        int checked = 0;
        for (const TagDef &t : Schema::tags())
            for (const QString &parent : { QString(), QString("row"), QString("grid") })
                for (const PropDef &p : Schema::propertiesFor(t.tag, parent)) {
                    const mui_rt_schema_row_t *best = nullptr;
                    for (size_t i = 0; i < mui_rt_schema_count(); ++i) {
                        const mui_rt_schema_row_t *r = mui_rt_schema_at(i);
                        if (r->kind != MUI_RT_SCHEMA_ATTR || p.name != r->name) continue;
                        const bool own = t.tag == r->tag;
                        if (!own && QString("*") != r->tag) continue;
                        if (r->parent && !parent.isEmpty() && !QString(r->parent).split(',').contains(parent)) continue;
                        if (!best || own) best = r;
                    }
                    if (!best) continue;
                    const auto m = range.match(QString::fromLatin1(best->range ? best->range : ""));
                    if (m.hasMatch()) {
                        QVERIFY2(p.min == m.captured(1).toInt() && p.max == m.captured(2).toInt(),
                                 qPrintable(QString("%1 %2: %3..%4, runtime %5").arg(t.tag, p.name).arg(p.min).arg(p.max).arg(best->range)));
                        ++checked;
                    }
                    if (best->def && *best->def && p.type != PropType::Boolean)
                        QVERIFY2(p.fallback == best->def, qPrintable(QString("%1 %2: default \"%3\", runtime \"%4\"").arg(t.tag, p.name, p.fallback, best->def)));
                }
        QVERIFY(checked > 20);
        QCOMPARE(Schema::property("progress", "value")->max, 100);
        QCOMPARE(Schema::property("button", "w")->min, -32768);
    }

    // What the panel offers for a tag is what the runtime draws: the table "What a tag draws" in docs/RUNTIME_TAGS.md, read as text.
    void theStyleAttributesAreTheOnesATagDraws()
    {
        QFile f(QStringLiteral(MUI_ROOT_DIR "/docs/RUNTIME_TAGS.md"));
        QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(f.fileName()));
        const QStringList lines = QString::fromUtf8(f.readAll()).split('\n');
        static const QStringList style = { "bg", "color", "radius", "border", "border-color", "shadow", "font" };
        static const QRegularExpression code("`([a-z-]+)`");
        int start = -1;
        for (int k = 0; k < lines.size(); ++k)
            if (lines[k].startsWith("| Tag | Uses |")) start = k + 2;
        QVERIFY(start > 0);
        int checked = 0;
        for (int k = start; k < lines.size() && lines[k].startsWith('|'); ++k) {
            const QStringList cells = lines[k].split('|');
            QStringList tags, uses;
            for (auto it = code.globalMatch(cells[1]); it.hasNext();) tags << it.next().captured(1);
            // "`bg` has no effect" is a note, so only the words before the first full stop count.
            const QString use = cells[2].section(". ", 0, 0);
            for (auto it = code.globalMatch(use); it.hasNext();) {
                const QString w = it.next().captured(1);
                if (style.contains(w)) uses << w;
            }
            for (const QString &tag : tags) {
                QStringList got = Schema::drawnStyle(tag), want = uses;
                got.sort();
                want.sort();
                QCOMPARE(got, want);
                ++checked;
            }
        }
        QVERIFY(checked >= 15);
        // What is left out is what isn't drawn, and an unknown tag is left alone.
        QVERIFY(Schema::notUsedBy("label").contains("bg") && !Schema::notUsedBy("label").contains("color"));
        QVERIFY(Schema::notUsedBy("button").contains("onchange") && !Schema::notUsedBy("button").contains("onclick"));
        QVERIFY(!Schema::notUsedBy("textfield").contains("onclick") && !Schema::notUsedBy("textfield").contains("onsubmit"));
        QVERIFY(!Schema::notUsedBy("label").contains("onclick") && !Schema::notUsedBy("panel").contains("goto"));     // every tag gets a click
        QVERIFY(!Schema::notUsedBy("button").contains("goto") && !Schema::notUsedBy("dialog").contains("back"));
        QVERIFY(Schema::notUsedBy("nonsense").isEmpty());
    }

    void theScriptsFunctionNamesAreListedSorted()
    {
        QCOMPARE(ScriptIntel::functionNames("func zed()\nend\nvar x = 1\nfunc Alpha(a, b)\nend\n  func mid ( )\nend\n"),
                 QStringList({ "Alpha", "mid", "zed" }));
        QVERIFY(ScriptIntel::functionNames("").isEmpty());
        QVERIFY(ScriptIntel::functionNames("// func hidden()\nx = 1\n").isEmpty());          // a comment declares nothing
    }

    void alignLinesUpOnTheSetsBox()
    {
        using Arrange::AlignMode;
        const QList<QRect> set = { QRect(10, 5, 20, 10), QRect(40, 15, 30, 12), QRect(25, 40, 11, 8) };     // the box is 10,5 to 70,48
        auto at = [&](AlignMode m) { return Arrange::align(set, m); };
        QCOMPARE(at(AlignMode::Left), QList<QRect>({ QRect(10, 5, 20, 10), QRect(10, 15, 30, 12), QRect(10, 40, 11, 8) }));
        QCOMPARE(at(AlignMode::Right), QList<QRect>({ QRect(50, 5, 20, 10), QRect(40, 15, 30, 12), QRect(59, 40, 11, 8) }));
        QCOMPARE(at(AlignMode::Top), QList<QRect>({ QRect(10, 5, 20, 10), QRect(40, 5, 30, 12), QRect(25, 5, 11, 8) }));
        QCOMPARE(at(AlignMode::Bottom), QList<QRect>({ QRect(10, 38, 20, 10), QRect(40, 36, 30, 12), QRect(25, 40, 11, 8) }));
        // The middle of 10..70 is 40. An odd width puts the rectangle half a pixel before it (rounded down).
        QCOMPARE(at(AlignMode::HCenter), QList<QRect>({ QRect(30, 5, 20, 10), QRect(25, 15, 30, 12), QRect(34, 40, 11, 8) }));
        QCOMPARE(at(AlignMode::VCenter)[0], QRect(10, 21, 20, 10));
        QCOMPARE(Arrange::align({}, AlignMode::Left), QList<QRect>());
    }

    void oneElementAlignsToItsParent()
    {
        using Arrange::AlignMode;
        const QRect parent(0, 0, 320, 240);
        const QList<QRect> one = { QRect(10, 10, 100, 40) };
        QCOMPARE(Arrange::align(one, AlignMode::HCenter, parent)[0].x(), 110);
        QCOMPARE(Arrange::align(one, AlignMode::VCenter, parent)[0].y(), 100);
        QCOMPARE(Arrange::align(one, AlignMode::Right, parent)[0].x(), 220);
        QCOMPARE(Arrange::align(one, AlignMode::Bottom, parent)[0].y(), 200);
        QCOMPARE(Arrange::align(one, AlignMode::Left, QRect(30, 30, 50, 50))[0].x(), 30);       // to any box, with an offset
        QCOMPARE(Arrange::align(one, AlignMode::Left)[0], one[0]);                              // alone, it is its own box
    }

    void distributeMakesTheGapsEqual()
    {
        using Arrange::Axis;
        // Three that differ in width: the first and the last stay, and the middle one gets the same gap on both sides.
        QList<QRect> three = { QRect(90, 7, 10, 5), QRect(0, 0, 10, 5), QRect(15, 3, 20, 5) };     // in a mixed order
        QList<QRect> out = Arrange::distribute(three, Axis::Horizontal);
        QCOMPARE(out[0], QRect(90, 7, 10, 5));
        QCOMPARE(out[1], QRect(0, 0, 10, 5));
        QCOMPARE(out[2], QRect(40, 3, 20, 5));            // 0..100 holds 40 of width, so each gap is 30
        // A gap that doesn't divide: four of 10 in 0..50 have 10 free in 3 gaps, which are 3, 3, and 4.
        const QList<QRect> four = { QRect(0, 0, 10, 10), QRect(5, 0, 10, 10), QRect(20, 0, 10, 10), QRect(40, 0, 10, 10) };
        out = Arrange::distribute(four, Axis::Horizontal);
        QCOMPARE(out[0].x(), 0);
        QCOMPARE(out[1].x(), 13);
        QCOMPARE(out[2].x(), 26);
        QCOMPARE(out[3].x(), 40);
        // Down the page, with the other axis untouched.
        const QList<QRect> col = { QRect(4, 0, 10, 10), QRect(9, 12, 10, 10), QRect(2, 50, 10, 10) };
        out = Arrange::distribute(col, Axis::Vertical);
        QCOMPARE(out[1], QRect(9, 25, 10, 10));
        QCOMPARE(out[0].x(), 4);
        // Fewer than three, and they overlap: nothing to do, and a negative gap that stays whole.
        QCOMPARE(Arrange::distribute({ QRect(0, 0, 5, 5), QRect(9, 0, 5, 5) }, Axis::Horizontal).size(), 2);
        const QList<QRect> tight = { QRect(0, 0, 40, 5), QRect(10, 0, 40, 5), QRect(20, 0, 40, 5) };
        out = Arrange::distribute(tight, Axis::Horizontal);
        QCOMPARE(out[0].x(), 0);
        QCOMPARE(out[2].x(), 20);
        QCOMPARE(out[1].x(), 10);
    }

    void sameSizeCopiesFromTheReference()
    {
        using Arrange::SizeMode;
        const QList<QRect> set = { QRect(0, 0, 30, 10), QRect(50, 20, 80, 40), QRect(9, 9, 5, 5) };
        auto w = Arrange::sameSize(set, SizeMode::Width, 1);
        QCOMPARE(w[0], QRect(0, 0, 80, 10));            // the width, and not the height
        QCOMPARE(w[2], QRect(9, 9, 80, 5));
        auto h = Arrange::sameSize(set, SizeMode::Height, 0);
        QCOMPARE(h[1], QRect(50, 20, 80, 10));
        auto both = Arrange::sameSize(set, SizeMode::Both, 2);
        QCOMPARE(both[0], QRect(0, 0, 5, 5));
        QCOMPARE(both[1].topLeft(), QPoint(50, 20));    // the positions stay
        QCOMPARE(Arrange::sameSize(set, SizeMode::Both, 7), set);       // a reference that isn't there changes nothing
    }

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
        const auto p = ScriptCheck::check("var n = 1\nvar m = 2\nappend(\"bar\", 5)\n", { "bar" });
        QVERIFY(!p.isEmpty());
        for (const auto &x : p) QVERIFY2(x.exportOnly, qPrintable(x.message));
        QVERIFY(std::any_of(p.begin(), p.end(), [](const auto &x) { return x.line == 3; }));
    }

    void checkGoesOnAfterBind()
    {
        // The statements after one that the export refuses are still checked.
        const auto a = ScriptCheck::check("var n = 1\nappend(\"bar\", 5)\nnothing()\nother()", { "bar" });
        QCOMPARE(a.size(), 3);
        QCOMPARE(a[0].line, 2);
        QVERIFY(a[0].exportOnly);
        QCOMPARE(a[1].line, 3);
        QVERIFY(!a[1].exportOnly);
        QCOMPARE(a[2].line, 4);
        // `bind` is part of the language, and the export supports it.
        QVERIFY(ScriptCheck::check("var n = 1\nbind bar.value = n\n", { "bar" }).isEmpty());
        // `append` is checked in the code, and so it also goes on.
        const auto s = ScriptCheck::check("append(\"bar\", 5)\nnothing()", { "bar" });
        QCOMPARE(s.size(), 2);
        QVERIFY(s[0].exportOnly);
        QVERIFY(!s[1].exportOnly);
        // The export still refuses them.
        TsToC::ScriptSource src;
        src.screen = "s";
        src.text = "append(\"bar\", 5)";
        QVERIFY(!TsToC::generate({ src }, { "s" }, { { "s", { { "bar", "bar" } } } }).ok);
        // Two syntax errors in one script are both reported, and the check stops there.
        const auto two = ScriptCheck::check("var a = (\nvar b = 1\nvar c = (", {});
        QCOMPARE(two.size(), 2);
        QCOMPARE(two[1].line, 3);
    }

    void checkKnowsTheElementsOfTheScreen()
    {
        QVERIFY(ScriptCheck::check("bar.value = 5", { "bar" }).isEmpty());
        QVERIFY(!ScriptCheck::check("baz.value = 5", { "bar" }).isEmpty());
    }

    // ---- script intellisense

    static QStringList labels(const QList<ScriptIntel::Item> &items)
    {
        QStringList out;
        for (const auto &i : items) out << i.label;
        return out;
    }

    static ScriptIntel::Scope screen()
    {
        ScriptIntel::Scope s;
        s.elements = { { "bar", "progress" }, { "ok", "button" }, { "ask", "dialog" } };
        return s;
    }

    // Completes at the `|` in `marked`.
    static QList<ScriptIntel::Item> completeAt(const QString &marked)
    {
        const int at = int(marked.indexOf('|'));
        QString text = marked;
        text.remove(at, 1);
        return ScriptIntel::complete(text, at, screen());
    }

    void completionOfAPlainWord()
    {
        const QStringList l = labels(completeAt("var count = 0\nfunc go(a) { }\nc|"));
        QVERIFY(l.contains("count"));                 // a variable of the script
        QVERIFY(l.contains("call"));                  // a builtin
        QCOMPARE(labels(completeAt("f|")).contains("func"), true);
        QVERIFY(labels(completeAt("b|")).contains("bar"));          // an element id
        QVERIFY(labels(completeAt("g|")).contains("get"));
        QVERIFY(labels(completeAt("var count = 0\nfunc go(a) { }\ng|")).contains("go"));
        // A function inserts its parentheses and puts the cursor inside when it takes arguments.
        const auto set = completeAt("se|");
        QCOMPARE(set[0].label, QString("set"));
        QCOMPARE(set[0].insert, QString("set()"));
        QCOMPARE(set[0].caretBack, 1);
        const auto back = completeAt("ba|");
        QVERIFY(labels(back).contains("back"));
        for (const auto &i : back) if (i.label == "back") QCOMPARE(i.caretBack, 0);
    }

    void nothingIsOfferedInAStringOrAComment()
    {
        QVERIFY(completeAt("print \"se|\"").isEmpty());
        QVERIFY(completeAt("x = 1 # se|").isEmpty());
        QVERIFY(completeAt("x = 12|").isEmpty());
        QCOMPARE(ScriptIntel::contextAt("print \"a\" se", 12).kind, ScriptIntel::Context::Word);
    }

    // The rule for a member that you can only write (`MUI_RT_SCHEMA_WRITE_ONLY`): ScriptIntel leaves it out
    // of a value, such as `x = w.`, and offers it at the start of a statement. The table has no such
    // member now, so nothing tests it. Add a test if one appears.
    void completionAfterADot()
    {
        // A progress bar has a value, and every element has methods.
        const QStringList l = labels(completeAt("bar.|"));
        QVERIFY(l.contains("value"));
        QVERIFY(l.contains("show"));
        QVERIFY(l.contains("hidden"));                // a member of every element
        QVERIFY(!l.contains("checked"));              // a member of a checkbox only
        QVERIFY(labels(completeAt("ok.|")).contains("text"));
        QVERIFY(labels(completeAt("bar.va|")).contains("value"));
        QVERIFY(!labels(completeAt("bar.va|")).contains("show"));
        // A dialog's choice is read-only: offered at the start of a statement, but marked and last.
        const auto d = completeAt("ask.|");
        int choice = -1, show = -1;
        for (int i = 0; i < d.size(); ++i) { if (d[i].label == "choice") choice = i; if (d[i].label == "show") show = i; }
        QVERIFY(choice >= 0);
        QVERIFY(d[choice].detail.contains("read-only"));
        QVERIFY(choice > show);
        // A name that isn't an element gives what every element has.
        QVERIFY(labels(completeAt("who.|")).contains("hidden"));
        QVERIFY(labels(completeAt("who.|")).contains("choice"));
        QVERIFY(labels(completeAt("store.|")).contains("get"));
        // After `on bar.`, the events.
        QCOMPARE(labels(completeAt("on bar.|")), QStringList({ "change", "choice", "click", "submit" }));
    }

    void theCallThatTheCursorIsIn()
    {
        auto at = [](const QString &marked) {
            const int p = int(marked.indexOf('|'));
            QString t = marked;
            t.remove(p, 1);
            return ScriptIntel::callAt(t, p);
        };
        ScriptIntel::Call c = at("set(bar, |");
        QVERIFY(c.valid);
        QCOMPARE(c.name, QString("set"));
        QCOMPARE(c.argument, 1);
        QCOMPARE(ScriptIntel::signatureText(c), QString("set(element, member, value) → number"));
        QCOMPARE(at("set(|").argument, 0);
        // A comma inside a nested call or a string doesn't count.
        QCOMPARE(at("animate(bar, \"value\", get(a, b), |").argument, 3);
        QCOMPARE(at("set(bar, \"a,b\"|").argument, 1);
        QVERIFY(!at("set(a, b)|").valid);
        QVERIFY(!at("set(a, b) |").valid);
        // A method, with optional parameters in brackets.
        c = at("bar.animate(\"value\", 5, 100, |");
        QVERIFY(c.valid);
        QCOMPARE(c.base, QString("bar"));
        QCOMPARE(c.argument, 3);
        QVERIFY(ScriptIntel::signatureText(c).startsWith("bar.animate(property, to, ms, [ease]"));
        // A function of the script.
        c = at("func go(a, b) { }\ngo(1, |");
        QVERIFY(c.valid);
        QCOMPARE(c.parameters, QStringList({ "a", "b" }));
        QVERIFY(!at("nothing(|").valid);
        QVERIFY(!at("print \"set(|\"").valid);
    }

    void helpForAWord()
    {
        const ScriptIntel::Scope s = screen();
        auto help = [&](const QString &marked) {
            const int p = int(marked.indexOf('|'));
            QString t = marked;
            t.remove(p, 1);
            return ScriptIntel::helpAt(t, p, s);
        };
        QVERIFY(help("w|hile x { }").doc.contains("Repeats"));
        QVERIFY(help("s|et(bar, \"value\", 1)").title.startsWith("set(element, member, value)"));
        QVERIFY(help("a = b|ar").title.contains("progress"));
        QVERIFY(help("bar.v|alue = 1").title.contains("number"));
        QVERIFY(help("bar.sh|ow()").title.startsWith("bar.show()"));
        QVERIFY(help("on|e bar.click").isEmpty());
        QVERIFY(help("x = \"wh|ile\"").isEmpty());
        // The static C export supports every word of the language table, so no help says that it doesn't.
        for (const char *w : { "ap|pend(\"a\", \"b\")", "b|ind x.y = 1", "o|n x.click { }", "re|move(x)" })
            QVERIFY2(!help(QString::fromLatin1(w)).doc.contains("doesn't support"), w);
    }

    // ---- the project's own images and fonts on the canvas

    static void solidPng(const QString &path, int w, int h, QColor color)
    {
        QImage img(w, h, QImage::Format_ARGB32);
        img.fill(color);
        QVERIFY(img.save(path));
    }

    void canvasDrawsTheProjectsImagesAtTheirOwnSizes()
    {
        QTemporaryDir dir;
        struct Pic { const char *name; int w, h; QColor color; };
        const Pic pics[] = { { "wide", 60, 20, QColor(255, 0, 0) }, { "tall", 20, 70, QColor(0, 255, 0) }, { "big", 96, 96, QColor(0, 0, 255) },
                             { "tiny", 5, 5, QColor(255, 255, 0) } };
        Project p;
        p.create(dir.filePath("p.muiproj"), "p");
        p.display = { 320, 240, "argb8888", false };
        p.memories = { { "flash", MemoryRegion::Kind::Mapped, 0x08040000u, 1024 * 1024, 16 } };
        QString xml = "<mui>";
        int x = 5;
        for (const Pic &pic : pics) {
            solidPng(dir.filePath(QString(pic.name) + ".png"), pic.w, pic.h, pic.color);
            Resource r;
            r.name = pic.name;
            r.source = QString(pic.name) + ".png";
            r.memory = "flash";
            p.resources << r;
            xml += QString("<image id='%1' x='%2' y='10' src='%1'/>").arg(pic.name).arg(x);
            x += pic.w + 6;
        }
        xml += "</mui>";
        Document doc;
        doc.setDevice({ 320, 240, "argb8888" });
        XmlResult parsed = XmlIO::parse(xml);
        QVERIFY(parsed.ok());
        doc.reset(parsed.root.release(), parsed.device);

        Renderer::instance().setProject(&p);
        Renderer::instance().render(doc);                          // starts baking
        QVERIFY(Renderer::instance().waitForAssets(30000));
        const RenderResult r = Renderer::instance().render(doc);
        QVERIFY2(r.problems.isEmpty(), qPrintable(r.problems.join("; ")));
        for (Node *n : doc.root()->children) {
            const QString id = n->attr("id");
            const Pic *pic = nullptr;
            for (const Pic &c : pics) if (id == c.name) pic = &c;
            const QRect rect = r.rects.value(n->uid);
            QCOMPARE(rect.size(), QSize(pic->w, pic->h));                       // its own size, not the stand-in's
            QCOMPARE(QColor(r.image.pixel(rect.center())).rgb(), pic->color.rgb());
        }
        Renderer::instance().setProject(nullptr);
    }

    // A baker that takes two seconds must not freeze the program.
    void slowBakingDoesNotBlockTheWindow()
    {
        QStandardPaths::setTestModeEnabled(true);
        QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/bake").removeRecursively();
        QTemporaryDir dir;
        const QString realBaker = Exporter::bakerPath();
        QVERIFY(QFileInfo::exists(realBaker));
#ifdef Q_OS_WIN
        const QString slow = dir.filePath("slow_bake.cmd");
        QFile w(slow);
        QVERIFY(w.open(QIODevice::WriteOnly));
        w.write(QString("@echo off\r\nping -n 3 127.0.0.1 >nul\r\n\"%1\" %*\r\n").arg(QDir::toNativeSeparators(realBaker)).toLocal8Bit());
#else
        const QString slow = dir.filePath("slow_bake.sh");
        QFile w(slow);
        QVERIFY(w.open(QIODevice::WriteOnly));
        w.write(QString("#!/bin/sh\nsleep 2\nexec \"%1\" \"$@\"\n").arg(realBaker).toLocal8Bit());
        w.setPermissions(QFile::permissions(slow) | QFile::ExeUser);
#endif
        w.close();
        qputenv("MUI_BAKE", slow.toLocal8Bit());

        solidPng(dir.filePath("pic.png"), 70, 30, QColor(200, 30, 90));
        Project p;
        p.create(dir.filePath("p.muiproj"), "p");
        p.display = { 320, 240, "argb8888", false };
        p.memories = { { "flash", MemoryRegion::Kind::Mapped, 0x08040000u, 1024 * 1024, 16 } };
        Resource r;
        r.name = "pic";
        r.source = "pic.png";
        r.memory = "flash";
        p.resources << r;
        Document doc;
        doc.setDevice({ 320, 240, "argb8888" });
        XmlResult parsed = XmlIO::parse("<mui><image id='pic' x='5' y='5' src='pic'/></mui>");
        doc.reset(parsed.root.release(), parsed.device);
        Node *img = doc.root()->children[0];

        Renderer &renderer = Renderer::instance();
        renderer.forgetAssets();
        renderer.setProject(&p);
        QSignalSpy ready(&renderer, &Renderer::assetsChanged);

        // The first render comes back at once, with the stand-in.
        QElapsedTimer clock;
        clock.start();
        RenderResult first = renderer.render(doc);
        QVERIFY2(clock.elapsed() < 800, qPrintable(QString("the render took %1 ms").arg(clock.elapsed())));
        QCOMPARE(first.rects.value(img->uid).size(), QSize(48, 48));

        // The event loop keeps running while the baker works, so the window can still paint and take clicks.
        int ticks = 0;
        QTimer pulse;
        pulse.setInterval(10);
        connect(&pulse, &QTimer::timeout, [&] { ++ticks; });
        pulse.start();
        QVERIFY(ready.wait(20000));
        QVERIFY2(ticks >= 50, qPrintable(QString("the event loop ran only %1 times").arg(ticks)));
        pulse.stop();
        QVERIFY(renderer.waitForAssets(5000));

        // Then the real picture shows.
        QCOMPARE(renderer.render(doc).rects.value(img->uid).size(), QSize(70, 30));

        // A second run finds it on disk and doesn't start the baker.
        renderer.forgetAssets();
        clock.restart();
        const RenderResult again = renderer.render(doc);
        QVERIFY2(clock.elapsed() < 1500, qPrintable(QString("%1 ms").arg(clock.elapsed())));
        QCOMPARE(again.rects.value(img->uid).size(), QSize(70, 30));

        qunsetenv("MUI_BAKE");
        renderer.setProject(nullptr);
        QStandardPaths::setTestModeEnabled(false);
    }

    void canvasUsesTheProjectsFirstFontAndNotesAMissingFile()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("p.muiproj"), "p");
        p.display = { 320, 240, "argb8888", false };
        p.memories = { { "flash", MemoryRegion::Kind::Mapped, 0x08040000u, 1024 * 1024, 16 } };
        Resource f;
        f.name = "big_font";
        f.kind = Resource::Kind::Font;
        f.source = QString(MUI_ROOT_DIR) + "/resources/fonts/Ubuntu-Regular.ttf";
        f.memory = "flash";
        f.fontSize = 30;
        f.bpp = 8;
        f.ranges = "ascii";
        p.resources << f;

        auto labelHeight = [](const Project *project) {
            Document doc;
            doc.setDevice({ 320, 240, "argb8888" });
            Node *l = Edit::add(&doc, doc.root(), "label", QPoint(5, 5));
            doc.setText(l, "Hello");
            Renderer::instance().setProject(project);
            Renderer::instance().render(doc);
            Renderer::instance().waitForAssets(30000);
            return Renderer::instance().render(doc).rects.value(l->uid).height();
        };
        const int plain = labelHeight(nullptr);
        const int big = labelHeight(&p);
        QVERIFY2(big > plain, qPrintable(QString("%1 vs %2").arg(big).arg(plain)));      // a 30 px font is taller than the 13 px one

        // A resource whose file is missing doesn't break the load, and the render says so.
        Resource gone;
        gone.name = "gone";
        gone.source = "nothing.png";
        gone.memory = "flash";
        p.resources << gone;
        Document doc;
        doc.setDevice({ 320, 240, "argb8888" });
        Edit::add(&doc, doc.root(), "label", QPoint(5, 5));
        Renderer::instance().setProject(&p);
        Renderer::instance().render(doc);
        Renderer::instance().waitForAssets(30000);
        const RenderResult r = Renderer::instance().render(doc);
        QVERIFY(!r.image.isNull());
        QVERIFY(std::any_of(r.problems.begin(), r.problems.end(), [](const QString &s) { return s.contains("gone"); }));
        Renderer::instance().setProject(nullptr);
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
            for (size_t i = 0; i < mui_rt_schema_count(); ++i) {
                const mui_rt_schema_row_t *r = mui_rt_schema_at(i);
                if (QLatin1String(r->name) == name && (QLatin1String(r->tag) == QLatin1String("*") || QLatin1String(r->tag) == tag))
                    return true;
            }
            return false;
        };
        for (const TagDef &t : Schema::tags()) {
            QVERIFY2(mui_rt_schema_has_tag(t.tag.toUtf8().constData()), qPrintable(t.tag));
            for (const PropDef &p : Schema::propertiesFor(t.tag)) {
                if (p.name == QLatin1String("text") && t.hasText) continue;     // the element's text content
                if (p.name.startsWith(QLatin1Char('@'))) continue;                   // a row that edits the children, not an attribute
                QVERIFY2(inTable(t.tag, p.name), qPrintable(t.tag + "." + p.name));
            }
        }
    }

    // Every property that Studio offers for a layout is in the runtime's table, with the same choices, and a
    // per-child property names the same parents as the table does.
    void layoutPropertiesAreInTheRuntimeTable()
    {
        auto rowFor = [](const QString &tag, const QString &name, int kind) -> const mui_rt_schema_row_t * {
            for (size_t i = 0; i < mui_rt_schema_count(); ++i) {
                const mui_rt_schema_row_t *r = mui_rt_schema_at(i);
                if (QLatin1String(r->name) == name && r->kind == kind && QLatin1String(r->tag) == tag) return r;
            }
            return nullptr;
        };
        auto sameChoices = [](const mui_rt_schema_row_t *r, const PropDef &p) {
            if (p.type != PropType::Choice) return true;
            return QString::fromLatin1(r->choices).split(',') == p.choices;
        };
        for (const QString &tag : { "row", "column", "grid" }) {
            const TagDef *t = Schema::find(tag);
            QVERIFY2(t && t->layout && t->container, qPrintable(tag));
            for (const PropDef &p : t->props) {
                const auto *r = rowFor(tag, p.name, MUI_RT_SCHEMA_ATTR);
                QVERIFY2(r, qPrintable(tag + "." + p.name));
                QVERIFY2(sameChoices(r, p), qPrintable(tag + "." + p.name + " has other choices"));
            }
        }
        QVERIFY(!Schema::childProperties().isEmpty());
        for (const PropDef &p : Schema::childProperties()) {
            const mui_rt_schema_row_t *r = nullptr;
            for (size_t i = 0; i < mui_rt_schema_count(); ++i) {
                const mui_rt_schema_row_t *c = mui_rt_schema_at(i);
                if (QLatin1String(c->name) == p.name && c->parent) r = c;
            }
            QVERIFY2(r, qPrintable(p.name + " has no per-child row in the table"));
            QCOMPARE(QString::fromLatin1(r->parent).split(','), p.parents);
            QVERIFY2(sameChoices(r, p), qPrintable(p.name + " has other choices"));
        }
        // And the other way round: every per-child row of the table is offered.
        for (size_t i = 0; i < mui_rt_schema_count(); ++i) {
            const mui_rt_schema_row_t *r = mui_rt_schema_at(i);
            if (!r->parent || r->kind != MUI_RT_SCHEMA_ATTR) continue;
            bool offered = false;
            for (const PropDef &p : Schema::childProperties()) offered = offered || p.name == QLatin1String(r->name);
            QVERIFY2(offered, r->name);
        }
        // A child of a layout has no position of its own, and gets the properties that the layout reads.
        auto names = [](const QList<PropDef> &l) { QStringList n; for (const PropDef &p : l) n << p.name; return n; };
        const QStringList inRow = names(Schema::propertiesFor("button", "row"));
        QVERIFY(!inRow.contains("x") && !inRow.contains("y") && inRow.contains("w") && inRow.contains("grow") && !inRow.contains("col"));
        const QStringList inGrid = names(Schema::propertiesFor("button", "grid"));
        QVERIFY(inGrid.contains("col") && inGrid.contains("cell") && !inGrid.contains("grow"));
        const QStringList inPanel = names(Schema::propertiesFor("button", "panel"));
        QVERIFY(inPanel.contains("x") && !inPanel.contains("grow"));
    }

    // What the runtime does with the layout: the rectangle that it computes is the one on the canvas, and a child
    // of a row or column ignores its own x and y.
    void layoutChildrenSitWhereTheRuntimePutsThem()
    {
        Document doc;
        doc.setDevice({ 320, 240, "argb8888" });
        XmlResult r = XmlIO::parse("<mui>"
            "<column id='c' x='10' y='10' w='200' h='200' padding='6' gap='4'>"
            "<button id='a' x='99' y='99' w='80' h='20'>A</button>"
            "<button id='b' w='80' h='20'>B</button>"
            "<row id='r' w='200' h='30' gap='10'><button id='d' w='40' h='20'>D</button><button id='e' w='40' h='20' grow='1'>E</button></row>"
            "</column></mui>");
        QVERIFY(r.ok());
        doc.reset(r.root.release(), r.device);
        const RenderResult out = Renderer::instance().render(doc);
        auto rect = [&](const char *id) {
            Node *found = nullptr;
            std::function<void(Node *)> walk = [&](Node *n) { if (n->attr("id") == id) found = n; for (Node *c : n->children) if (c->isElement()) walk(c); };
            walk(doc.root());
            return found ? out.rects.value(found->uid) : QRect();
        };
        QVERIFY(rect("c").isValid());
        QCOMPARE(rect("a").topLeft(), QPoint(10 + 6, 10 + 6));                      // x=99 and y=99 are ignored
        QCOMPARE(rect("a").size(), QSize(80, 20));
        QCOMPARE(rect("b").topLeft(), QPoint(10 + 6, 10 + 6 + 20 + 4));              // under it, after the gap
        QVERIFY(rect("r").top() >= rect("b").bottom());
        QCOMPARE(rect("e").left(), rect("d").right() + 1 + 10);                    // the gap of the row
        QVERIFY2(rect("e").width() > 40, "grow=1 takes the space that is left");
    }

    // ---- style rules

    void styleRulesFollowTheRuntimesOrder()
    {
        const auto rules = StyleRules::parse("button { radius: 4; border: 1 }\n.primary, .danger { radius: 9 }\n.danger { bg: red }\n.danger { radius: 11 }");
        QCOMPARE(rules.size(), 5);                              // a rule with two selectors is two rules
        QCOMPARE(rules[1].selector, QString(".primary"));
        QCOMPARE(rules[2].selector, QString(".danger"));
        QCOMPARE(rules[2].line, 2);
        // A class beats a tag, and a later class rule beats an earlier one.
        QCOMPARE(StyleRules::valueFor(rules, "button", "danger", "radius").value_or("none"), QString("11"));
        QCOMPARE(StyleRules::valueFor(rules, "button", "primary", "radius").value_or("none"), QString("9"));
        QCOMPARE(StyleRules::valueFor(rules, "button", "", "radius").value_or("none"), QString("4"));
        QCOMPARE(StyleRules::valueFor(rules, "button", "danger", "border").value_or("none"), QString("1"));      // from the tag rule
        QCOMPARE(StyleRules::valueFor(rules, "label", "danger", "bg").value_or("none"), QString("red"));
        QVERIFY(!StyleRules::valueFor(rules, "label", "", "bg"));
        // Several classes: the later rule wins, whatever the order in the attribute.
        QCOMPARE(StyleRules::valueFor(rules, "label", "danger primary", "radius").value_or("none"), QString("11"));
        // Only eight declarations of a rule count, as in the runtime.
        const auto many = StyleRules::parse("a { radius:1; border:1; shadow:1; bg:1; color:1; border-color:1; radius:2; radius:3; shadow:9 }");
        QCOMPARE(many[0].decls.size(), 8);
    }

    void styleChecksNameWhatTheRuntimeSkips()
    {
        auto texts = [](const QList<StyleRules::Problem> &p) { QStringList t; for (const auto &x : p) t << QString::number(x.line) + ": " + x.text; return t.join("\n"); };
        const QStringList tags = { "button", "label", "panel" };
        QVERIFY2(StyleRules::check("button { radius: 4 }\n.a, .b { bg: red; color: blue }", tags).isEmpty(), "a good sheet has problems");
        const auto bad = StyleRules::check("buton { radius: 4 }\n.a { size: 3 }\n.b { radius 4 }\n. { bg: red }\n.c { bg: red", tags);
        const QString t = texts(bad);
        QVERIFY2(t.contains("1: “buton” isn't a tag"), qPrintable(t));
        QVERIFY2(t.contains("2: A rule can't set “size”"), qPrintable(t));
        QVERIFY2(t.contains("3: “radius 4” needs a colon"), qPrintable(t));
        QVERIFY2(t.contains("4: “.” isn't a class name"), qPrintable(t));
        QVERIFY2(t.contains("5: This rule is missing its }"), qPrintable(t));
        QVERIFY(StyleRules::properties().contains("bg") && StyleRules::properties().contains("border-color") && !StyleRules::properties().contains("w"));
    }

    // The fold gives the picture that the runtime gives from the rules. The cases are the edges: an empty value (which
    // is a value, and beats the rules below it), a property that no rule sets, and a ninth declaration, which the
    // runtime ignores.
    void foldingDrawsWhatTheRuntimeDrawsFromRules_data()
    {
        QTest::addColumn<QString>("style");
        QTest::addColumn<QString>("attrs");
        QTest::newRow("empty value beats the tag rule") << "button { radius: 12; bg: #2255CC } .flat { radius: }" << "class='flat'";
        QTest::newRow("empty color is not a color") << "button { bg: #2255CC } .none { bg: }" << "class='none'";
        QTest::newRow("a property no rule sets") << "label { color: #00AA00 }" << "";
        QTest::newRow("no class, a tag rule") << "button { radius: 10; border: 2; bg: #AA2255 }" << "";
        QTest::newRow("the ninth declaration is ignored")
            << ".many { radius: 1; border: 1; shadow: 1; color: #FFFFFF; radius: 2; border: 2; shadow: 2; border-color: #FF00FF; bg: #00FF00 }" << "class='many'";
        QTest::newRow("a tag rule beaten by an attribute") << "button { radius: 14 } .a { bg: #CC3333 }" << "class='a' radius='3'";
        QTest::newRow("two classes") << ".a { bg: #CC3333; radius: 9 } .b { radius: 2 }" << "class='b a'";
    }

    void foldingDrawsWhatTheRuntimeDrawsFromRules()
    {
        QFETCH(QString, style);
        QFETCH(QString, attrs);
        const QString body = QString("<button id='b' x='10' y='10' w='120' h='40' %1>Go</button><label id='l' x='10' y='70' %1>Hi</label>").arg(attrs);
        XmlResult withRules = XmlIO::parse("<mui><style>" + style + "</style>" + body + "</mui>");
        XmlResult folded = XmlIO::parse("<mui><style>" + style + "</style>" + body + "</mui>");
        QVERIFY(withRules.ok() && folded.ok());
        StyleRules::fold(folded.root.get());
        Document a, b;
        a.setDevice({ 160, 120, "argb8888" });
        b.setDevice({ 160, 120, "argb8888" });
        a.reset(withRules.root.release(), withRules.device);
        b.reset(folded.root.release(), folded.device);
        const QImage want = Renderer::instance().render(a).image;
        const QImage got = Renderer::instance().render(b).image;
        QVERIFY2(want == got, "the folded tree draws differently from the rules");
        // And the picture isn't empty: something is drawn.
        QVERIFY(want != QImage(want.size(), want.format()));
    }

    // find("id") names an element of the script's own screen. Completion offers those ids, and the check says what
    // happens to an id that is on another screen of the project, or on none.
    void findCompletesTheIdsOfTheScreen()
    {
        ScriptIntel::Scope scope;
        scope.elements = { { "bar", "progress" }, { "title", "label" } };
        const QString text = "var h = find(\"b";
        const auto items = ScriptIntel::complete(text, int(text.size()), scope);
        QCOMPARE(items.size(), 1);
        QCOMPARE(items[0].label, QString("bar"));
        QCOMPARE(ScriptIntel::contextAt(text, int(text.size())).kind, ScriptIntel::Context::FindId);
        // Nothing typed yet lists every id, and a single quote works as well.
        QCOMPARE(ScriptIntel::complete("find('", 6, scope).size(), 2);
        // Outside the call, or in a comment, an id isn't offered as a string.
        QVERIFY(ScriptIntel::complete("# find(\"b", 9, scope).isEmpty());
        QVERIFY(ScriptIntel::contextAt("print(\"b", 8).kind != ScriptIntel::Context::FindId);
    }

    void findChecksIdsAgainstTheProject()
    {
        const QHash<QString, QString> others = { { "menu", "home" } };
        const QString script = "var a = find(\"bar\")\nvar b = find(\"menu\")\nvar c = find(\"nowhere\")\n# find(\"menu\")\n";
        const auto p = ScriptCheck::check(script, { "bar" }, others);
        QCOMPARE(p.size(), 2);
        QCOMPARE(p[0].line, 2);
        QVERIFY2(p[0].message.contains("“menu” is on the screen “home”"), qPrintable(p[0].message));
        QVERIFY(!p[0].exportOnly);          // at run time it gives nothing, which is a mistake
        QCOMPARE(p[1].line, 3);
        QVERIFY(p[1].exportOnly);           // may be an element that the script adds, which the runtime allows
    }

    void theEditorKnowsTheDataAssets()
    {
        const ScriptCheck::TypedBlock block{ "void f() { asset(\"tabel\"); }" };
        const QList<QByteArray> names{ "table" };
        QVERIFY(ScriptCheck::checkTyped({ block }).isEmpty());
        QCOMPARE(ScriptCheck::checkTyped({ block }, {}, {}, &names).size(), 1);
        const QString text = "void f() { asset(\"ta";
        const ScriptIntel::Context ctx = ScriptIntel::typedContextAt(text, int(text.size()));
        QCOMPARE(ctx.kind, ScriptIntel::Context::AssetName);
        QCOMPARE(ctx.prefix, QString("ta"));
        ScriptIntel::Scope scope;
        scope.assets << "table";
        QCOMPARE(ScriptIntel::completeTyped(text, int(text.size()), scope).size(), 1);
    }

    void idsOfOtherScreensSkipsTheOpenOneAndFollowsEdits()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto write = [&](const QString &name, const QString &xml) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(xml.toUtf8());
        };
        write("home.screen", "<mui><button id='go' x='0' y='0' w='10' h='10'/></mui>");
        write("menu.screen", "<mui><label id='cap' x='0' y='0'>Hi</label></mui>");
        Project project;
        project.create(dir.filePath("p.muiproj"), "p");
        project.screens = { "home.screen", "menu.screen" };
        QVERIFY2(project.inlineScreenFiles(nullptr), "the screens of the test");
        QHash<QString, QString> ids = ScriptCheck::idsOfOtherScreens(project, "home");
        QCOMPARE(ids.value("cap"), QString("menu"));
        QVERIFY(!ids.contains("go"));
        // An edit shows at once.
        project.screenText["menu"] = "<mui><label id='cap2' x='0' y='0'>Hi there</label></mui>";
        ids = ScriptCheck::idsOfOtherScreens(project, "home");
        QVERIFY(ids.contains("cap2") && !ids.contains("cap"));
    }

    void foldingMakesATreeThatNeedsNoRules()
    {
        XmlResult r = XmlIO::parse("<mui><style>.hot { bg: red; radius: 8 } button { radius: 2 }</style>"
                                   "<button id='a' class='hot'>A</button><button id='b' class='hot' radius='5'>B</button><label id='c'>C</label></mui>");
        QVERIFY(r.ok());
        Node *root = r.root.get();
        StyleRules::fold(root);
        QStringList tags;
        for (Node *c : root->children) if (c->isElement()) tags << c->tag;
        QCOMPARE(tags, QStringList({ "button", "button", "label" }));          // the style element is gone
        Node *a = root->children[0], *b = root->children[1], *c = root->children[2];
        QCOMPARE(a->attr("bg"), QString("red"));
        QCOMPARE(a->attr("radius"), QString("8"));          // the class beats the tag
        QCOMPARE(b->attr("radius"), QString("5"));          // the element beats both
        QVERIFY(!a->has("class") && !b->has("class"));
        QVERIFY(!c->has("bg") && !c->has("radius"));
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
