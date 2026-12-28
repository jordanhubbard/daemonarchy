QT += core gui quick multimedia testlib
CONFIG += c++17 console testcase
CONFIG -= app_bundle
TARGET = omabooth_backend_test
TEMPLATE = app
INCLUDEPATH += ../src/src
SOURCES += backend_test.cpp \
    ../src/src/effects.cpp \
    ../src/src/boothbackend.cpp \
    ../src/src/previewprovider.cpp
HEADERS += ../src/src/effects.h \
    ../src/src/boothbackend.h \
    ../src/src/previewprovider.h
