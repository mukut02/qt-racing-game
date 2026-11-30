#include "Widgets.h"
#include <QClipboard>
#include <QFont>
#include <QGuiApplication>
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
    if (onChange) {
        onChange(value);
    }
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
    if (onChange) {
        onChange(value);
    }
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
    if (pos.x() < bar.left() - 8) {
        return false; // the label area does nothing
    }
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
    if (editing) {
        shown += "_";
    }
    p.drawText(rect.adjusted(0, 0, -16, 0), Qt::AlignRight | Qt::AlignVCenter, shown);
    p.restore();
}
void UiTextField::append(const QString& text) {
    for (const QChar c : text) {
        if (value.size() >= maxLength) {
            break;
        }
        if (c.isPrint()) {
            value += c;
        }
    }
}
bool UiTextField::key(int k, const QString& text) {
    const bool printable = !text.isEmpty() && text.at(0).isPrint();
    const bool paste = text.size() == 1 && text.at(0).unicode() == 0x16; // Ctrl+V
    if (!editing) {
        if (k == Qt::Key_Return || k == Qt::Key_Enter) {
            editing = true;
            return true;
        }
        if (!(editOnFocus && (printable || paste))) {
            return false; // a plain field: the keys go to the screen
        }
        editing = true;                                            // an account field: typing starts the edit
    }
    // Tab and the arrow keys stop the edit and go to the screen, so focus can leave the field.
    if (k == Qt::Key_Tab || k == Qt::Key_Up || k == Qt::Key_Down) {
        editing = false;
        return false;
    }
    if (k == Qt::Key_Return || k == Qt::Key_Enter) {
        editing = false;
        if (onSubmit) {
            onSubmit();
        }
        return true;
    }
    if (k == Qt::Key_Escape) {
        editing = false; // the field swallows Esc so it cancels the edit, not the screen
        return true;
    }
    if (k == Qt::Key_Backspace) {
        value.chop(1);
    } else if (paste) { // the first line of the clipboard
        const QString clip = QGuiApplication::clipboard()->text();
        append(clip.section(QLatin1Char('\n'), 0, 0).trimmed());
    } else if (printable) {
        append(text);
    } else {
        return true; // while editing every other key belongs to the field
    }
    if (onChange) {
        onChange(value);
    }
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
        if (paintRow) {
            paintRow(p, r, i, sel, focused);
            continue;
        }
        p.setBrush(sel ? (focused ? QColor(0, 200, 235, 70) : QColor(0, 200, 235, 35)) : QColor(20, 28, 42, 200));
        p.setPen(QPen(sel && focused ? QColor(0, 235, 255) : QColor(70, 86, 110), sel ? 1.8 : 1.0));
        p.drawRoundedRect(r, 6, 6);
        p.setPen(textColor(enabled));
        p.drawText(r.adjusted(12, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, items[i]);
    }
    p.restore();
}
bool UiList::key(int k, const QString&) {
    if (items.isEmpty()) {
        return false;
    }
    int ni = index;
    if (k == Qt::Key_Left || k == Qt::Key_A) {
        ni = qMax(0, index - 1);
    } else if (k == Qt::Key_Right || k == Qt::Key_D) {
        ni = qMin(int(items.size()) - 1, index + 1);
    } else if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space) {
        if (onActivate) {
            onActivate();
        }
        return true;
    } else {
        return false;
    }
    if (ni != index) {
        index = ni;
        if (onSelect) {
            onSelect(index);
        }
    }
    return true;
}
bool UiList::click(const QPoint& pos) {
    const int rh = rowHeight();
    if (rh <= 0) {
        return false;
    }
    const int i = qBound(0, (pos.y() - rect.top()) / rh, int(items.size()) - 1);
    index = i;
    if (onSelect) {
        onSelect(index);
    }
    if (onActivate) {
        onActivate();
    }
    return true;
}

// ---------------- Segmented choice
void UiSegmented::setIndex(int i) { index = qBound(0, i, int(options.size()) - 1); }
int UiSegmented::visibleCount() const { return qMin(int(options.size()), qMax(1, maxVisible)); }
int UiSegmented::firstVisible() const {
    // Keep the chosen option one place in from the left edge, so Left and Right both show what is coming.
    return qBound(0, index - 1, qMax(0, int(options.size()) - visibleCount()));
}
int UiSegmented::segmentAt(const QPoint& pos) const {
    if (options.isEmpty() || !rect.contains(pos)) {
        return -1;
    }
    const int vis = visibleCount();
    const int segW = rect.width() / vis;
    return firstVisible() + qBound(0, (pos.x() - rect.left()) / qMax(1, segW), vis - 1);
}
void UiSegmented::paint(QPainter& p, bool focused) const {
    p.save();
    p.setFont(QFont("Arial", 9, QFont::Bold));
    const int n = options.size();
    if (n == 0) {
        p.restore();
        return;
    }
    if (focused) { // a ring around the whole row, so the focus shows even when the chosen option is not the focused one
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0, 235, 255), 2.0));
        p.drawRoundedRect(rect.adjusted(-4, -4, 4, 4), 8, 8);
    }
    if (!label.isEmpty()) { // the caption sits just above the row
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(focused ? QColor(0, 235, 255) : QColor(175, 195, 220));
        p.drawText(QRect(rect.left(), rect.top() - 17, rect.width(), 15), Qt::AlignLeft | Qt::AlignVCenter, label);
        p.setFont(QFont("Arial", 9, QFont::Bold));
    }
    const int gap = 6;
    const int vis = visibleCount();
    const int first = firstVisible();
    const int segW = (rect.width() - gap * (vis - 1)) / vis;
    if (vis < n) { // windowed: say where in the list the choice is
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(QColor(175, 195, 220));
        p.drawText(QRect(rect.left(), rect.top() - 17, rect.width(), 15), Qt::AlignRight | Qt::AlignVCenter,
                   QString("%1 / %2   ←  →").arg(index + 1).arg(n));
        p.setFont(QFont("Arial", 9, QFont::Bold));
    }
    for (int k = 0; k < vis; ++k) {
        const int i = first + k;
        const QRect r(rect.left() + k * (segW + gap), rect.top(), segW, rect.height());
        const bool sel = (i == index);
        p.setBrush(sel ? (focused ? QColor(0, 200, 235, 95) : QColor(0, 200, 235, 45)) : QColor(16, 23, 36, 225));
        p.setPen(QPen(sel && focused ? QColor(0, 235, 255) : (sel ? QColor(0, 185, 220) : QColor(52, 68, 92)), sel ? 1.8 : 1.0));
        p.drawRoundedRect(r, 6, 6);
        p.setPen(!enabled ? QColor(110, 118, 132) : (sel ? QColor(230, 250, 255) : QColor(170, 186, 210)));
        p.drawText(r.adjusted(4, 0, -4, 0), Qt::AlignCenter, p.fontMetrics().elidedText(options[i], Qt::ElideRight, r.width() - 8));
    }
    p.restore();
}
bool UiSegmented::key(int k, const QString&) {
    if (options.isEmpty()) {
        return false;
    }
    if (k == Qt::Key_Left || k == Qt::Key_A || k == Qt::Key_Right || k == Qt::Key_D) {
        const int ni = qBound(0, index + ((k == Qt::Key_Left || k == Qt::Key_A) ? -1 : 1), int(options.size()) - 1);
        if (ni != index) {
            index = ni;
            if (onChange) {
                onChange(index);
            }
        }
        return true;
    }
    if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space) {
        if (onActivate) {
            onActivate();
        }
        return true;
    }
    return false;
}
bool UiSegmented::click(const QPoint& pos) {
    const int i = segmentAt(pos);
    if (i < 0) {
        return false;
    }
    if (i != index) {
        index = i;
        if (onChange) {
            onChange(index);
        }
    }
    if (onActivate) {
        onActivate();
    }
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
bool UiScreen::editingField() const {
    const auto* f = dynamic_cast<const UiTextField*>(focused());
    return f && f->editing;
}
void UiScreen::setFocus(int i) {
    if (i < 0 || i >= count() || !m_widgets[i]->focusable() || i == m_focus) {
        return;
    }
    if (auto* old = dynamic_cast<UiTextField*>(focused())) {
        old->editing = false; // leaving a field ends its edit
    }
    m_focus = i;
    play(UiSound::Focus);
}
void UiScreen::moveFocus(int dir) {
    if (m_widgets.empty()) {
        return;
    }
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
    // The focused widget sees the key first. A text field being edited takes everything except Tab and the arrows.
    if (UiWidget* f = focused()) {
        if (f->key(k, text)) {
            if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space) {
                play(UiSound::Activate);
            }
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
            if (onBack) {
                onBack();
            }
            return true;
        default:
            return false;
    }
}
void UiScreen::mouseMove(const QPoint& pos) {
    if (editingField()) {
        return; // hovering must not pull the keyboard away from a field being typed in
    }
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
            if (w->click(pos)) {
                play(UiSound::Activate);
            }
            return true;
        }
    }
    return false;
}
void UiScreen::paint(QPainter& p) const {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    for (int i = 0; i < count(); ++i) {
        m_widgets[i]->paint(p, i == m_focus);
    }
    p.restore();
}

// ---------------- Stack
UiScreen* UiStack::push(std::unique_ptr<UiScreen> s) {
    if (!s->sound) {
        s->sound = sound;
    }
    m_screens.push_back(std::move(s));
    return m_screens.back().get();
}
void UiStack::pop() {
    if (!m_screens.empty()) {
        m_screens.pop_back();
    }
}
bool UiStack::handleKey(int k, const QString& text) {
    UiScreen* t = top();
    if (!t) {
        return false;
    }
    const bool wasBack = (k == Qt::Key_Escape || k == Qt::Key_Backspace);
    const UiWidget* f = t->focused();
    const bool wasEditing = f && dynamic_cast<const UiTextField*>(f) && static_cast<const UiTextField*>(f)->editing; // before the key is applied
    const bool handled = t->handleKey(k, text);
    if (handled && wasBack && !wasEditing && !t->onBack) {
        pop(); // no custom handler: Esc simply goes back
    }
    applyPendingPop();
    return handled;
}
