QT += widgets testlib
CONFIG += c++17 console testcase
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test-window

SOURCES += \
    test_window.cpp \
    ../src/mainwindow.cpp \
    ../src/monitor.cpp

HEADERS += \
    ../src/mainwindow.h \
    ../src/monitor.h

INCLUDEPATH += ../src