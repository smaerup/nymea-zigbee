include(../../config.pri)

TARGET = testsilabs
TEMPLATE = app
CONFIG += testcase console
CONFIG -= app_bundle

QT += testlib serialport

greaterThan(QT_MAJOR_VERSION, 5) {
    CONFIG *= c++17
} else {
    CONFIG *= c++11
}

INCLUDEPATH += $$sourceDir/libnymea-zigbee \
               $$sourceDir/libnymea-zigbee/backends/silabs/interface
LIBS += -L$$buildDir/libnymea-zigbee -lnymea-zigbee -lutil

# Make sure the test finds the freshly built library
QMAKE_RPATHDIR += $$buildDir/libnymea-zigbee

SOURCES += \
    simulatedncp.cpp \
    simulatedstack.cpp \
    simulatedbootloader.cpp \
    testsilabscontroller.cpp \
    testsilabsnetwork.cpp \
    testsilabsbootloader.cpp \
    testsilabs.cpp \
    main.cpp

HEADERS += \
    simulatedncp.h \
    simulatedstack.h \
    simulatedbootloader.h
