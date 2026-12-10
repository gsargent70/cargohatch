# Takes docs/screenshot.png; run it with bin/screenshot.
QT += core gui widgets concurrent dbus multimedia multimediawidgets qml gui-private network
CONFIG += c++17 release link_pkgconfig
PKGCONFIG += libraw_r libarchive
TARGET = screenshot
TEMPLATE = app

INCLUDEPATH += ../../src
HEADERS += $$files(../../src/*.h)
HEADERS -= ../../src/testcontrol.h
SOURCES += screenshot.cpp $$files(../../src/*.cpp)
SOURCES -= ../../src/main.cpp ../../src/testcontrol.cpp
RESOURCES += ../../src/resources.qrc
