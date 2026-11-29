#include "Widgets.h"
#include <QFont>
#include <QtGlobal>

namespace {
void frame(QPainter& p, const QRect& r, bool focused, bool enabled) {
    p.setBrush(focused ? QColor(0, 200, 235, 60) : QColor(20, 28, 42, 220));
    p.setPen(QPen(!enabled ? QColor(60, 66, 78) : (focused ? QColor(0, 235, 255) : QColor(70, 86, 110)), focused ? 2.0 : 1.4));
    p.drawRoundedRect(r, 8, 8);
}
QColor textColor(bool enabled) { return enabled ? QColor(Qt::white) : QColor(110, 118, 132); }
} // namespace

// ---------------- Button
void UiButton::paint(QPainter& p, bool focused) const {
    p.save();
    frame(p, rect, focused, enabled);
    p.setFont(QFont("Arial", 13, QFont::Bold));
    p.setPen(textColor(enabled));
    p.drawText(rect, Qt::AlignCenter, label);
    p.restore();
}
bool UiButton::key(int k, const QString&) {
    if ((k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space) && onActivate) {
        onActivate();
        return true;
    }
    return false;
}

// ---------------- Toggle
void UiToggle::set(bool v) {
    value = v;
    if (onChange) onChange(value);
}
void UiToggle::paint(QPainter& p, bool focused) const {
    p.save();
    frame(p, rect, focused, enabled);
    p.setFont(QFont("Arial", 13, QFont::Bold));
    p.setPen(textColor(enabled));
    p.drawText(rect.adjusted(14, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, label);
    p.setPen(value ? QColor(90, 255, 170) : QColor(170, 180, 200));
    p.drawText(rect.adjusted(0, 0, -16, 0), Qt::AlignRight | Qt::AlignVCenter, value ? "ON" : "OFF");
    p.restore();
}
bool UiToggle::key(int k, const QString&) {
    if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space || k == Qt::Key_Left || k == Qt::Key_Right) {
        set(!value);
        return true;
    }
    return false;
}

// ---------------- Slider
void UiSlider::set(qreal v) {
    value = qBound(min, v, max);
    if (onChange) onChange(value);
}
void UiSlider::paint(QPainter& p, bool focused) const {
    p.save();
    frame(p, rect, focused, enabled);
    p.setFont(QFont("Arial", 13, QFont::Bold));
    p.setPen(textColor(enabled));
    p.drawText(rect.adjusted(14, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, label);
    const QRect bar(rect.right() - 190, rect.center().y() - 5, 170, 10);
    p.fillRect(bar, QColor(36, 44, 60));
    const qreal t = max > min ? (value - min) / (max - min) : 0.0;
    p.fillRect(QRect(bar.left(), bar.top(), qRound(bar.width() * t), bar.height()), QColor(0, 220, 255));
    if (showValue) {
        p.setPen(QColor(200, 214, 235));
        p.drawText(QRect(bar.left() - 66, rect.top(), 56, rect.height()), Qt::AlignRight | Qt::AlignVCenter,
                   QString::number(qRound(value)) + suffix);
    }
    p.restore();
}
bool UiSlider::key(int k, const QString&) {
    if (k == Qt::Key_Left) {
        set(value - step);
        return true;
    }
    if (k == Qt::Key_Right) {
        set(value + step);
        return true;
    }
    return false;
}
bool UiSlider::click(const QPoint& pos) {
    const QRect bar(rect.right() - 190, rect.center().y() - 5, 170, 10);
    if (pos.x() < bar.left() - 8) return false; // the label area does nothing
    const qreal t = qBound(0.0, qreal(pos.x() - bar.left()) / bar.width(), 1.0);
    set(min + t * (max - min));
    return true;
}

// ---------------- Text field
void UiTextField::paint(QPainter& p, bool focused) const {
    p.save();
    frame(p, rect, focused || editing, enabled);
    p.setFont(QFont("Arial", 13, QFont::Bold));
    p.setPen(QColor(160, 175, 200));
    p.drawText(rect.adjusted(14, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, label);
    p.setPen(textColor(enabled));
    QString shown = password ? QString(value.size(), QChar(0x2022)) : value;
    if (editing) shown += "_";
    p.drawText(rect.adjusted(0, 0, -16, 0), Qt::AlignRight | Qt::AlignVCenter, shown);
    p.restore();
}
bool UiTextField::key(int k, const QString& text) {
    if (!editing) {
        if (k == Qt::Key_Return || k == Qt::Key_Enter) {
            editing = true;
            return true;
        }
        return false;
    }
    if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Escape) {
        editing = false; // the field swallows Esc so it cancels the edit, not the screen
        return true;
    }
    if (k == Qt::Key_Backspace) {
        value.chop(1);
    } else if (!text.isEmpty() && text.at(0).isPrint() && value.size() < maxLength) {
        value += text.left(1);
    } else {
        return true; // while editing every key belongs to the field
    }
    if (onChange) onChange(value);
    return true;
}

// ---------------- List
void UiList::paint(QPainter& p, bool focused) const {
    p.save();
    p.setFont(QFont("Arial", 12, QFont::Bold));
    const int rh = rowHeight();
    for (int i = 0; i < items.size(); ++i) {
        const QRect r(rect.left(), rect.top() + i * rh, rect.width(), rh - 4);
        const bool sel = (i == index);
        p.setBrush(sel ? (focused ? QColor(0, 200, 235, 70) : QColor(0, 200, 235, 35)) : QColor(20, 28, 42, 200));
        p.setPen(QPen(sel && focused ? QColor(0, 235, 255) : QColor(70, 86, 110), sel ? 1.8 : 1.0));
        p.drawRoundedRect(r, 6, 6);
        p.setPen(textColor(enabled));
        p.drawText(r.adjusted(12, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, items[i]);
    }
    p.restore();
}
bool UiList::key(int k, const QString&) {
    if (items.isEmpty()) return false;
    int ni = index;
    if (k == Qt::Key_Left || k == Qt::Key_A) ni = qMax(0, index - 1);
    else if (k == Qt::Key_Right || k == Qt::Key_D) ni = qMin(int(items.size()) - 1, index + 1);
    else if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space) {
        if (onActivate) onActivate();
        return true;
    } else return false;
    if (ni != index) {
        index = ni;
        if (onSelect) onSelect(index);
    }
    return true;
}
bool UiList::click(const QPoint& pos) {
    const int rh = rowHeight();
    if (rh <= 0) return false;
    const int i = qBound(0, (pos.y() - rect.top()) / rh, int(items.size()) - 1);
    index = i;
    if (onSelect) onSelect(index);
    if (onActivate) onActivate();
    return true;
}

// ---------------- Screen
void UiScreen::layoutColumn(const QRect& area, int itemH, int gap) {
    int y = area.top();
    for (auto& w : m_widgets) {
        const int h = (dynamic_cast<UiList*>(w.get()) ? itemH * qMax(1, int(static_cast<UiList*>(w.get())->items.size())) : itemH);
        w->rect = QRect(area.left(), y, area.width(), h);
        y += h + gap;
    }
}
void UiScreen::setFocus(int i) {
    if (i < 0 || i >= count() || !m_widgets[i]->focusable() || i == m_focus) return;
    m_focus = i;
    play(UiSound::Focus);
}
void UiScreen::moveFocus(int dir) {
    if (m_widgets.empty()) return;
    int i = m_focus;
    for (int n = 0; n < count(); ++n) {
        i = (i + dir + count()) % count();
        if (m_widgets[i]->focusable()) {
            setFocus(i);
            return;
        }
    }
}
bool UiScreen::handleKey(int k, const QString& text) {
    if (UiWidget* f = focused()) {
        const bool editing = dynamic_cast<UiTextField*>(f) && static_cast<UiTextField*>(f)->editing;
        if (editing) return f->key(k, text); // text entry owns the keyboard
        if (f->key(k, text)) {
            if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space) play(UiSound::Activate);
            return true;
        }
    }
    switch (k) {
        case Qt::Key_Up:
        case Qt::Key_W:
            moveFocus(-1);
            return true;
        case Qt::Key_Down:
        case Qt::Key_S:
        case Qt::Key_Tab:
            moveFocus(+1);
            return true;
        case Qt::Key_Escape:
        case Qt::Key_Backspace:
            play(UiSound::Back);
            if (onBack) onBack();
            return true;
        default:
            return false;
    }
}
void UiScreen::mouseMove(const QPoint& pos) {
    for (int i = 0; i < count(); ++i) {
        if (m_widgets[i]->rect.contains(pos)) {
            setFocus(i);
            return;
        }
    }
}
bool UiScreen::mousePress(const QPoint& pos) {
    for (int i = 0; i < count(); ++i) {
        UiWidget* w = m_widgets[i].get();
        if (w->enabled && w->rect.contains(pos)) {
            setFocus(i);
            if (w->click(pos)) play(UiSound::Activate);
            return true;
        }
    }
    return false;
}
void UiScreen::paint(QPainter& p) const {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    for (int i = 0; i < count(); ++i) m_widgets[i]->paint(p, i == m_focus);
    p.restore();
}

// ---------------- Stack
UiScreen* UiStack::push(std::unique_ptr<UiScreen> s) {
    if (!s->sound) s->sound = sound;
    m_screens.push_back(std::move(s));
    return m_screens.back().get();
}
void UiStack::pop() {
    if (!m_screens.empty()) m_screens.pop_back();
}
bool UiStack::handleKey(int k, const QString& text) {
    UiScreen* t = top();
    if (!t) return false;
    const bool wasBack = (k == Qt::Key_Escape || k == Qt::Key_Backspace);
    const UiWidget* f = t->focused();
    const bool wasEditing = f && dynamic_cast<const UiTextField*>(f) && static_cast<const UiTextField*>(f)->editing; // before the key is applied
    const bool handled = t->handleKey(k, text);
    if (handled && wasBack && !wasEditing && !t->onBack) pop(); // no custom handler: Esc simply goes back
    applyPendingPop();
    return handled;
}
