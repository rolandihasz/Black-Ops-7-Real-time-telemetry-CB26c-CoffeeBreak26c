TEMPLATE = app
TARGET = cb26_tests
CONFIG += console c++20 testcase
CONFIG -= app_bundle
msvc: QMAKE_CXXFLAGS += /utf-8

QT += core gui sql network testlib

INCLUDEPATH += $$PWD/..

include($$PWD/googletest.pri)

HEADERS += \
    $$PWD/../databasemanager.h \
    $$PWD/../eagleeye_classifier.h \
    $$PWD/../telemetrymanager.h

SOURCES += \
    $$PWD/../databasemanager.cpp \
    $$PWD/../eagleeye_classifier.cpp \
    $$PWD/../telemetrymanager.cpp

SOURCES += \
    $$PWD/main_test.cpp \
    $$PWD/test_databasemanager.cpp \
    $$PWD/test_eagleeye_classifier.cpp \
    $$PWD/test_telemetrymanager.cpp

win32-msvc*: LIBS += bcrypt.lib advapi32.lib
win32-g++: LIBS += -lbcrypt
