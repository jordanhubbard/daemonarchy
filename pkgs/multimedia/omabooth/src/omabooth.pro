QT += core gui qml quick quickcontrols2 multimedia
CONFIG += c++17

TARGET = omabooth
TEMPLATE = app

SOURCES += \
    src/main.cpp \
    src/effects.cpp \
    src/previewprovider.cpp \
    src/boothbackend.cpp

HEADERS += \
    src/effects.h \
    src/previewprovider.h \
    src/boothbackend.h

RESOURCES += \
    src/resources.qrc

target.path = /usr/bin
desktop.files = pkgbuild/omabooth.desktop
desktop.path = /usr/share/applications
icon.files = pkgbuild/omabooth.svg
icon.path = /usr/share/icons/hicolor/scalable/apps

INSTALLS += target desktop icon
