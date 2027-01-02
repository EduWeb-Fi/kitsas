QT += testlib gui
CONFIG += qt console testcase c++17
TEMPLATE = app
INCLUDEPATH += $$PWD/../../kitsas
include(../../kitsas/finvoice/finvoice.pri)
RESOURCES += ../../kitsas/sqlite/sqlite.qrc
SOURCES += tst_finvoice.cpp \
    ../../kitsas/model/euro.cpp \
    ../../kitsas/laskutus/iban.cpp \
    ../../kitsas/laskutus/viitenumero.cpp \
    ../../kitsas/validator/ibanvalidator.cpp \
    ../../kitsas/validator/viitevalidator.cpp \
    ../../kitsas/validator/ytunnusvalidator.cpp
HEADERS += ../../kitsas/validator/ibanvalidator.h \
    ../../kitsas/validator/viitevalidator.h \
    ../../kitsas/validator/ytunnusvalidator.h
