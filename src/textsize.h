#pragma once

#include <QFont>
#include <QList>

// VIEW-16: how big the text is in the file lists and the folder tree, as a
// percentage of the desktop's own size. Their small icons grow with it.
namespace TextSize {

// The sizes offered, smallest first; 100 is the desktop's.
const QList<int> &steps();
int percent();
// Kept between the smallest and biggest step.
void setPercent(int percent);
// The next step up or down from `percent`.
int bigger(int percent);
int smaller(int percent);

// The application's font at the current size, or at `percent` of the
// desktop's.
QFont font();
QFont font(int percent);
// A small icon's size, `base` pixels at 100%.
int iconSize(int base = 16);
int iconSize(int base, int percent);

} // namespace TextSize
