#ifndef PRESENTMATH_H
#define PRESENTMATH_H

#include <QRect>
#include <QSize>
#include <algorithm>

// Integer-scale fit for the game frame (plan R4). The internal frame is drawn at the largest whole multiple k (at
// least 1) that fits the window, centred, and the leftover border is letterboxed. Pure maths, no window.
inline QRect integerFitRect(QSize win, QSize internal)
{
    const int iw = std::max(1, internal.width());
    const int ih = std::max(1, internal.height());
    const int kx = win.width() / iw;
    const int ky = win.height() / ih;
    const int k = std::max(1, std::min(kx, ky));
    const int w = iw * k;
    const int h = ih * k;
    const int x = (win.width() - w) / 2;
    const int y = (win.height() - h) / 2;
    return QRect(x, y, w, h);
}

#endif // PRESENTMATH_H
