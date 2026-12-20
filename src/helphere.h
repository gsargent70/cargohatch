#pragma once

#include <QList>
#include <QPair>
#include <QString>

class QWidget;

// CFG-26: the part of the user guide about where you are, for Shift+F1:
// each window and panel names its section of docs/GUIDE.md.
namespace HelpHere {

// The heading for `widget`: the first of it and the widgets it's in that
// has one (a Preferences page has its own); empty if none does.
QString headingFor(const QWidget *widget);

// Each class with a section, and the section, for the test that every one
// is in the guide.
QList<QPair<QString, QString>> sections();

} // namespace HelpHere
