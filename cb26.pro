TEMPLATE = app
TARGET = cb26
QT += core gui widgets sql network concurrent
qtHaveModule(multimedia): QT += multimedia
CONFIG += c++20
msvc: QMAKE_CXXFLAGS += /utf-8
INCLUDEPATH += .

HEADERS += mainwindow.h \
           eagleeye_classifier.h \
           laptimechart.h \
           signalchart.h \
           wavepacketchart.h \
           videofeedwidget.h \
           dshow_capture.h \
           telemetrymanager.h \
           databasemanager.h \
           logindialog.h

FORMS += mainwindow.ui \
         logindialog.ui

SOURCES += main.cpp \
           mainwindow.cpp \
           eagleeye_classifier.cpp \
           laptimechart.cpp \
           signalchart.cpp \
           wavepacketchart.cpp \
           videofeedwidget.cpp \
           dshow_capture.cpp \
           telemetrymanager.cpp \
           databasemanager.cpp \
           logindialog.cpp

win32-msvc*: LIBS += bcrypt.lib strmiids.lib ole32.lib oleaut32.lib user32.lib advapi32.lib
win32-g++: LIBS += -lbcrypt -lstrmiids -lole32 -loleaut32

RESOURCES += icons.qrc
