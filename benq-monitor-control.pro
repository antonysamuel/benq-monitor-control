QT += widgets
CONFIG += c++17
TEMPLATE = app
TARGET = benq-monitor-control

SOURCES += \
    src/main.cpp \
    src/mainwindow.cpp \
    src/monitor.cpp

HEADERS += \
    src/mainwindow.h \
    src/monitor.h

INCLUDEPATH += src
DESTDIR = $$OUT_PWD
OBJECTS_DIR = $$OUT_PWD/obj
MOC_DIR = $$OUT_PWD/moc

QMAKE_CXXFLAGS += -Wall -Wextra -Wpedantic