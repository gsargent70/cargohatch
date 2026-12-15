#include "textsize.h"

#include <QApplication>

#include <algorithm>

namespace {
int s_percent = 100;
} // namespace

const QList<int> &TextSize::steps() {
    static const QList<int> list{80, 90, 100, 110, 125, 150, 175, 200};
    return list;
}

int TextSize::percent() {
    return s_percent;
}

void TextSize::setPercent(int percent) {
    s_percent = std::clamp(percent, steps().first(), steps().last());
}

int TextSize::bigger(int percent) {
    for (int step : steps())
        if (step > percent)
            return step;
    return steps().last();
}

int TextSize::smaller(int percent) {
    for (auto it = steps().crbegin(); it != steps().crend(); ++it)
        if (*it < percent)
            return *it;
    return steps().first();
}

QFont TextSize::font() {
    return font(s_percent);
}

QFont TextSize::font(int percent) {
    QFont font = QApplication::font();
    if (percent == 100)
        return font;
    if (font.pointSizeF() > 0)
        font.setPointSizeF(font.pointSizeF() * percent / 100.0);
    else if (font.pixelSize() > 0)
        font.setPixelSize(qRound(font.pixelSize() * percent / 100.0));
    return font;
}

int TextSize::iconSize(int base) {
    return iconSize(base, s_percent);
}

int TextSize::iconSize(int base, int percent) {
    return std::max(12, qRound(base * percent / 100.0));
}
