#include <QClipboard>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QtTest>

#include "Widgets.h"

// G3: the UI kit's focus, activation, sliders, text entry and screen stack, driven with synthetic keys and points.
class TstUiWidgets : public QObject {
    Q_OBJECT

    static std::unique_ptr<UiScreen> menu(int* log, QVector<UiSound>* sounds = nullptr) {
        auto s = std::make_unique<UiScreen>();
        if (sounds) s->sound = [sounds](UiSound x) { sounds->push_back(x); };
        s->add<UiButton>("PLAY", [log] { *log = 1; });
        s->add<UiButton>("SETTINGS", [log] { *log = 2; });
        s->add<UiButton>("QUIT", [log] { *log = 3; });
        s->layoutColumn(QRect(100, 100, 300, 40), 40, 10);
        return s;
    }

private slots:
    void arrowsAndWasdMoveFocusAndWrap() {
        int log = 0;
        auto s = menu(&log);
        QCOMPARE(s->focusIndex(), 0);
        s->handleKey(Qt::Key_Down);
        QCOMPARE(s->focusIndex(), 1);
        s->handleKey(Qt::Key_S);
        s->handleKey(Qt::Key_S); // wraps from the last back to the first
        QCOMPARE(s->focusIndex(), 0);
        s->handleKey(Qt::Key_W); // and backwards
        QCOMPARE(s->focusIndex(), 2);
    }

    void enterAndSpaceActivateTheFocusedButton() {
        int log = 0;
        auto s = menu(&log);
        s->handleKey(Qt::Key_Down);
        s->handleKey(Qt::Key_Return);
        QCOMPARE(log, 2);
        s->handleKey(Qt::Key_Up);
        s->handleKey(Qt::Key_Space);
        QCOMPARE(log, 1);
    }

    void disabledWidgetsAreSkipped() {
        int log = 0;
        auto s = menu(&log);
        s->widget(1)->enabled = false;
        s->handleKey(Qt::Key_Down);
        QCOMPARE(s->focusIndex(), 2);
    }

    void hoverSetsFocusAndClickActivates() {
        int log = 0;
        auto s = menu(&log);
        s->mouseMove(QPoint(150, 160)); // second button spans y 150..190
        QCOMPARE(s->focusIndex(), 1);
        QVERIFY(s->mousePress(QPoint(150, 210))); // third button
        QCOMPARE(log, 3);
        QVERIFY(!s->mousePress(QPoint(5, 5))); // empty space is not consumed
    }

    void soundsFireForFocusActivateAndBack() {
        int log = 0;
        QVector<UiSound> heard;
        auto s = menu(&log, &heard);
        s->handleKey(Qt::Key_Down);
        s->handleKey(Qt::Key_Return);
        s->handleKey(Qt::Key_Escape);
        QCOMPARE(heard, (QVector<UiSound>{UiSound::Focus, UiSound::Activate, UiSound::Back}));
    }

    void sliderStepsAndClampsAndClickSets() {
        UiScreen s;
        qreal seen = -1;
        auto* sl = s.add<UiSlider>("VOLUME", 0.0, 1.0, 0.25, 0.5, [&](qreal v) { seen = v; });
        s.layoutColumn(QRect(0, 0, 400, 40), 40, 0);
        s.handleKey(Qt::Key_Right);
        QCOMPARE(sl->value, 0.75);
        s.handleKey(Qt::Key_Right);
        s.handleKey(Qt::Key_Right);
        QCOMPARE(sl->value, 1.0); // clamped at the top
        QCOMPARE(seen, 1.0);
        QVERIFY(s.mousePress(QPoint(sl->rect.right() - 190, 20))); // far left of the bar
        QCOMPARE(sl->value, 0.0);
    }

    void toggleFlipsOnEnterAndClick() {
        UiScreen s;
        bool v = false;
        auto* t = s.add<UiToggle>("MUTE", false, [&](bool b) { v = b; });
        s.layoutColumn(QRect(0, 0, 300, 40), 40, 0);
        s.handleKey(Qt::Key_Return);
        QVERIFY(t->value && v);
        s.mousePress(QPoint(10, 10));
        QVERIFY(!t->value && !v);
    }

    void textFieldEditsAndEscapeCancelsTheEditNotTheScreen() {
        UiStack st;
        auto scr = std::make_unique<UiScreen>();
        auto* f = scr->add<UiTextField>("NAME", "", 5);
        scr->layoutColumn(QRect(0, 0, 300, 40), 40, 0);
        st.push(std::move(scr));
        st.handleKey(Qt::Key_Return); // start editing
        QVERIFY(f->editing);
        for (QChar c : QString("abcdefg")) st.handleKey(Qt::Key_A, QString(c)); // 7 chars typed, 5 allowed
        QCOMPARE(f->value, QString("abcde"));
        st.handleKey(Qt::Key_Backspace);
        QCOMPARE(f->value, QString("abcd")); // Backspace edits, it does not go back
        QCOMPARE(st.depth(), 1);
        st.handleKey(Qt::Key_Escape); // ends the edit only
        QVERIFY(!f->editing);
        QCOMPARE(st.depth(), 1);
    }

    void listSelectsWithArrowsAndClicks() {
        UiScreen s;
        int picked = -1;
        auto* l = s.add<UiList>(QStringList{"A", "B", "C"}, 0);
        l->onSelect = [&](int i) { picked = i; };
        s.layoutColumn(QRect(0, 0, 200, 30), 30, 0); // 3 rows of 30
        s.handleKey(Qt::Key_Right);
        QCOMPARE(picked, 1);
        s.mousePress(QPoint(10, 80));
        QCOMPARE(l->index, 2);
    }

    void stackPushPopAndEscapeGoesBack() {
        int log = 0;
        UiStack st;
        st.push(menu(&log));
        auto sub = std::make_unique<UiScreen>();
        sub->add<UiButton>("BACK");
        st.push(std::move(sub));
        QCOMPARE(st.depth(), 2);
        QVERIFY(st.handleKey(Qt::Key_Escape)); // the submenu pops itself
        QCOMPARE(st.depth(), 1);
        st.handleKey(Qt::Key_Return);
        QCOMPARE(log, 1); // the menu underneath is live again
    }

    // ---- plan G3 B0: segmented choices, custom widgets, text entry rules
    void segmentedMovesClampsAndActivates() {
        int changed = -1, activated = 0;
        UiScreen s;
        auto* seg = s.add<UiSegmented>("TIME", QStringList{"DAY", "SUNSET", "NIGHT"}, 0, [&](int i) { changed = i; });
        seg->onActivate = [&] { ++activated; };
        s.layoutColumn(QRect(0, 0, 600, 40), 40, 0);
        s.handleKey(Qt::Key_Left); // clamps at the first option, no change
        QCOMPARE(seg->index, 0);
        QCOMPARE(changed, -1);
        s.handleKey(Qt::Key_Right);
        QCOMPARE(seg->index, 1);
        QCOMPARE(changed, 1);
        s.handleKey(Qt::Key_Right);
        s.handleKey(Qt::Key_Right); // clamps at the last
        QCOMPARE(seg->index, 2);
        QCOMPARE(activated, 0);
        s.handleKey(Qt::Key_Return);
        QCOMPARE(activated, 1);
        QVERIFY(s.mousePress(QPoint(10, 20))); // the first third of the row
        QCOMPARE(seg->index, 0);
        QCOMPARE(activated, 2);
        QCOMPARE(changed, 0);
        QVERIFY(!s.mousePress(QPoint(700, 20))); // outside the row
    }

    void customWidgetsFocusOnlyWhenTheyCan() {
        int keys = 0, clicks = 0;
        UiScreen s;
        s.add<UiCustom>(false, [](QPainter&, const QRect&, bool) {}); // a preview panel: not focusable
        auto* card = s.add<UiCustom>(true, [](QPainter&, const QRect&, bool) {},
                                     [&](int k, const QString&) { return k == Qt::Key_Left && ++keys > 0; },
                                     [&](const QPoint&) { ++clicks; return true; });
        s.layoutColumn(QRect(0, 0, 300, 40), 40, 0);
        QCOMPARE(s.focusIndex(), 1); // the panel was skipped
        QVERIFY(card->focusable());
        s.handleKey(Qt::Key_Left);
        QCOMPARE(keys, 1);
        QVERIFY(s.mousePress(QPoint(5, 45)));
        QCOMPARE(clicks, 1);
    }

    void textFieldTypesWhenFocusedAndTabLeaves() {
        UiScreen s;
        auto* name = s.add<UiTextField>("NAME", "", 6);
        auto* pass = s.add<UiTextField>("PASS", "", 8, true);
        name->editOnFocus = true;
        pass->editOnFocus = true;
        int submitted = 0;
        name->onSubmit = [&] { ++submitted; };
        s.layoutColumn(QRect(0, 0, 300, 40), 40, 0);
        s.handleKey(Qt::Key_Return); // the first field is focused, not editing yet
        QVERIFY(s.focused() == name);
        s.handleKey(Qt::Key_A, QStringLiteral("a1 b!"));
        QCOMPARE(name->value, QString("a1 b!")); // the whole text, not just its first character
        s.handleKey(Qt::Key_Tab); // Tab stops the edit and moves focus on
        QVERIFY(!name->editing);
        QCOMPARE(s.focusIndex(), 1);
        s.handleKey(Qt::Key_S, QStringLiteral("s")); // typing into the password field starts its edit
        QVERIFY(pass->editing);
        QCOMPARE(pass->value, QString("s"));
        QVERIFY(s.editingField());
        s.handleKey(Qt::Key_W, QStringLiteral("w"));
        QCOMPARE(pass->value, QString("sw")); // W types, it does not move the focus
        QCOMPARE(s.focusIndex(), 1);
        s.handleKey(Qt::Key_Up); // Up also leaves the field
        QCOMPARE(s.focusIndex(), 0);
        QVERIFY(!pass->editing);
        s.handleKey(Qt::Key_Return); // Enter starts the name edit again; Enter again submits
        s.handleKey(Qt::Key_Return);
        QCOMPARE(submitted, 1);
        QVERIFY(!name->editing);
    }

    void textFieldLimitsLengthAndPastesOneLine() {
        QGuiApplication::clipboard()->setText(QStringLiteral("hello\nsecond"));
        UiScreen s;
        auto* f = s.add<UiTextField>("NAME", "", 8);
        f->editOnFocus = true;
        s.layoutColumn(QRect(0, 0, 300, 40), 40, 0);
        s.handleKey(Qt::Key_V, QString(QChar(0x16))); // Ctrl+V
        QCOMPARE(f->value, QString("hello"));
        s.handleKey(Qt::Key_X, QStringLiteral("xyzabc"));
        QCOMPARE(f->value, QString("helloxyz")); // capped at 8
    }

    void hoverDoesNotStealFocusFromAnEdit() {
        UiScreen s;
        s.add<UiButton>("A");
        auto* f = s.add<UiTextField>("NAME", "", 8);
        s.add<UiButton>("C");
        s.layoutColumn(QRect(0, 0, 300, 40), 40, 0);
        s.setFocus(1);
        s.handleKey(Qt::Key_Return); // edit the field
        QVERIFY(f->editing);
        s.mouseMove(QPoint(10, 10)); // over the first button
        QCOMPARE(s.focusIndex(), 1);
        QVERIFY(f->editing);
    }

    void everyWidgetPaintsWithoutCrashing() {
        UiScreen s;
        s.add<UiButton>("B");
        s.add<UiToggle>("T", true);
        s.add<UiSlider>("S", 0, 1, 0.1, 0.3);
        s.add<UiTextField>("F", "secret", 16, true);
        s.add<UiList>(QStringList{"x", "y"});
        s.add<UiSegmented>("SEG", QStringList{"one", "two"}, 0);
        s.add<UiCustom>(true, [](QPainter& q, const QRect& r, bool) { q.fillRect(r, Qt::red); });
        s.layoutColumn(QRect(10, 10, 400, 40), 40, 8);
        QImage img(500, 500, QImage::Format_RGB32);
        img.fill(Qt::black);
        QPainter p(&img);
        s.paint(p);
        QVERIFY(img.pixel(100, 30) != qRgb(0, 0, 0)); // the first button drew something
    }
};

QTEST_MAIN(TstUiWidgets)
#include "tst_ui_widgets.moc"
