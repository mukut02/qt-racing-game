#ifndef WIDGETS_H
#define WIDGETS_H

#include <QPainter>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QStringList>
#include <functional>
#include <memory>
#include <vector>

// A small retained-mode UI kit drawn with QPainter (plan G3). Every widget has a rect, a focus state and an
// onActivate callback. A UiScreen owns widgets and the focus; a UiStack holds screens (push and pop).
// Input comes in as plain key codes and points, so the kit has no dependency on QWidget and is easy to test.

enum class UiSound { Focus, Activate, Back }; // played by the host through its event hook (plan AU4)

class UiWidget {
public:
    virtual ~UiWidget() = default;
    QRect rect;
    bool enabled = true;
    std::function<void()> onActivate;
    virtual bool focusable() const { return enabled; }
    virtual void paint(QPainter& p, bool focused) const = 0;
    // Left/Right/Enter and typed text reach the focused widget first. Returns true when the key was used.
    virtual bool key(int /*qtKey*/, const QString& /*text*/) { return false; }
    // Click inside the rect. Returns true when it did something (so the screen can play the activate sound).
    virtual bool click(const QPoint& /*pos*/) {
        if (onActivate) {
            onActivate();
            return true;
        }
        return false;
    }
};

class UiButton : public UiWidget {
public:
    explicit UiButton(QString text, std::function<void()> cb = {}) : label(std::move(text)) { onActivate = std::move(cb); }
    QString label;
    void paint(QPainter& p, bool focused) const override;
    bool key(int k, const QString&) override;
};

class UiToggle : public UiWidget {
public:
    UiToggle(QString text, bool v, std::function<void(bool)> change = {}) : label(std::move(text)), value(v), onChange(std::move(change)) {}
    QString label;
    bool value;
    std::function<void(bool)> onChange;
    void set(bool v);
    void paint(QPainter& p, bool focused) const override;
    bool key(int k, const QString&) override;
    bool click(const QPoint&) override {
        set(!value);
        return true;
    }
};

class UiSlider : public UiWidget {
public:
    UiSlider(QString text, qreal lo, qreal hi, qreal step_, qreal v, std::function<void(qreal)> change = {})
        : label(std::move(text)), min(lo), max(hi), step(step_), value(v), onChange(std::move(change)) {}
    QString label;
    qreal min, max, step, value;
    std::function<void(qreal)> onChange;
    QString suffix; // drawn after the number when showValue is on, for example "%"
    bool showValue = false;
    void set(qreal v);
    void paint(QPainter& p, bool focused) const override;
    bool key(int k, const QString&) override;
    bool click(const QPoint& pos) override; // sets the value from where the bar was hit
};

class UiTextField : public UiWidget {
public:
    UiTextField(QString text, QString initial = {}, int maxLen = 32, bool pass = false)
        : label(std::move(text)), value(std::move(initial)), maxLength(maxLen), password(pass) {}
    QString label, value;
    int maxLength;
    bool password;
    bool editing = false;    // Enter starts editing, Enter or Esc stops
    bool editOnFocus = false; // typing goes straight into the field when it has focus (account fields)
    std::function<void(const QString&)> onChange;
    std::function<void()> onSubmit; // Enter while editing (after the edit has stopped)
    void paint(QPainter& p, bool focused) const override;
    bool key(int k, const QString& text) override;
    bool click(const QPoint&) override {
        editing = true;
        return true;
    }

private:
    void append(const QString& text); // printable characters only, up to maxLength
};

// A row of labelled options (plan G3 B0): the tab bar, difficulty, time of day, car. Left and Right move the choice and
// call onChange; Enter, Space and a click call onActivate. Each widget decides what those two mean.
class UiSegmented : public UiWidget {
public:
    UiSegmented(QString text, QStringList opts, int sel = 0, std::function<void(int)> change = {})
        : label(std::move(text)), options(std::move(opts)), index(sel), onChange(std::move(change)) {}
    QString label; // drawn above the row when not empty
    QStringList options;
    int index;
    int maxVisible = 5; // a row with more options than this shows a window of them that slides with the choice
    std::function<void(int)> onChange;
    int firstVisible() const; // the first option drawn: 0 unless the row is windowed
    int visibleCount() const; // how many options are drawn
    void setIndex(int i); // no callback: used when the screen syncs with the game
    void paint(QPainter& p, bool focused) const override;
    bool key(int k, const QString&) override;
    bool click(const QPoint& pos) override;
    int segmentAt(const QPoint& pos) const;
};

// A widget drawn by its owner (track cards, car rows, a preview panel). The owner decides what keys and clicks do.
class UiCustom : public UiWidget {
public:
    using PaintFn = std::function<void(QPainter&, const QRect&, bool focused)>;
    using KeyFn = std::function<bool(int, const QString&)>;
    using ClickFn = std::function<bool(const QPoint&)>;
    UiCustom(bool canFocus, PaintFn paint_, KeyFn key_ = {}, ClickFn click_ = {})
        : focusCapable(canFocus), paintFn(std::move(paint_)), keyFn(std::move(key_)), clickFn(std::move(click_)) {}
    QString label;     // what the screen calls this widget (menuFocusLabel); not drawn by the kit
    bool focusCapable; // false for a non-focusable panel (a preview that only shows things)
    PaintFn paintFn;
    KeyFn keyFn;
    ClickFn clickFn;
    bool focusable() const override { return enabled && focusCapable; }
    void paint(QPainter& p, bool focused) const override {
        if (paintFn) {
            paintFn(p, rect, focused);
        }
    }
    bool key(int k, const QString& text) override { return keyFn ? keyFn(k, text) : false; }
    bool click(const QPoint& pos) override { return clickFn ? clickFn(pos) : UiWidget::click(pos); }
};

// A vertical list of choices with its own selection (a settings choice, a saved-account picker).
class UiList : public UiWidget {
public:
    UiList(QStringList it, int sel = 0) : items(std::move(it)), index(sel) {}
    QStringList items;
    int index;
    std::function<void(int)> onSelect;
    // Draws one row itself when set (plan G3 B3: the saved profiles). Rows are rowHeight() tall.
    std::function<void(QPainter&, const QRect&, int row, bool selected, bool focused)> paintRow;
    void paint(QPainter& p, bool focused) const override;
    bool key(int k, const QString&) override;
    bool click(const QPoint& pos) override;
    int rowHeight() const { return items.isEmpty() ? 0 : rect.height() / items.size(); }
};

class UiScreen {
public:
    UiScreen() = default;
    template <class T, class... A> T* add(A&&... args) {
        auto w = std::make_unique<T>(std::forward<A>(args)...);
        T* raw = w.get();
        m_widgets.push_back(std::move(w));
        if (m_focus < 0 && raw->focusable()) {
            m_focus = int(m_widgets.size()) - 1;
        }
        return raw;
    }
    // Stacks every widget in one column inside `area`, each `itemH` tall with `gap` between them.
    void layoutColumn(const QRect& area, int itemH, int gap);
    std::function<void()> onBack; // Esc; when empty the stack just pops the screen
    std::function<void(UiSound)> sound;
    QString title;

    int focusIndex() const { return m_focus; }
    UiWidget* focused() const { return m_focus >= 0 ? m_widgets[m_focus].get() : nullptr; }
    UiWidget* widget(int i) const { return m_widgets[i].get(); }
    int count() const { return int(m_widgets.size()); }
    void setFocus(int i);
    bool editingField() const; // a text field on this screen is taking the keyboard
    bool handleKey(int qtKey, const QString& text = {}); // true when consumed
    void mouseMove(const QPoint& pos);                   // hover sets focus, but never while a field is being typed in
    bool mousePress(const QPoint& pos);                  // click activates
    void paint(QPainter& p) const;

private:
    void moveFocus(int dir);
    void play(UiSound s) const {
        if (sound) {
            sound(s);
        }
    }
    std::vector<std::unique_ptr<UiWidget>> m_widgets;
    int m_focus = -1;
};

class UiStack {
public:
    UiScreen* push(std::unique_ptr<UiScreen> s);
    void pop();
    // Pops after the current key or click has finished. A button may not destroy the screen it is running in.
    void popLater() { m_popPending = true; }
    bool empty() const { return m_screens.empty(); }
    int depth() const { return int(m_screens.size()); }
    UiScreen* top() const { return m_screens.empty() ? nullptr : m_screens.back().get(); }
    bool handleKey(int qtKey, const QString& text = {});
    void mouseMove(const QPoint& pos) {
        if (top()) {
            top()->mouseMove(pos);
        }
    }
    bool mousePress(const QPoint& pos) {
        const bool used = top() && top()->mousePress(pos);
        applyPendingPop();
        return used;
    }
    void paint(QPainter& p) const {
        if (top()) {
            top()->paint(p);
        }
    }
    std::function<void(UiSound)> sound; // applied to screens as they are pushed

private:
    void applyPendingPop() {
        if (m_popPending) {
            m_popPending = false;
            pop();
        }
    }
    std::vector<std::unique_ptr<UiScreen>> m_screens;
    bool m_popPending = false;
};

#endif // WIDGETS_H
