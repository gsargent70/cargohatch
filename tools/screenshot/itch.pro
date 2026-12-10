# Takes the itch.io screenshots; run it with bin/itch-screenshots.
QT += core gui widgets concurrent dbus multimedia multimediawidgets qml gui-private network
CONFIG += c++17 release link_pkgconfig
PKGCONFIG += libraw_r libarchive
TARGET = itch
TEMPLATE = app

INCLUDEPATH += ../../src
HEADERS += $$files(../../src/*.h)
HEADERS -= ../../src/testcontrol.h
SOURCES += itch.cpp $$files(../../src/*.cpp)
SOURCES -= ../../src/main.cpp ../../src/testcontrol.cpp
RESOURCES += ../../src/resources.qrc
