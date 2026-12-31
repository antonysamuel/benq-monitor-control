QT += testlib
QT -= gui
CONFIG += c++17 console testcase
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test-monitor

SOURCES += \
    test_monitor.cpp \
    ../src/monitor.cpp

HEADERS += ../src/monitor.h
INCLUDEPATH += ../src