HEADERS += $$PWD/finvoice.h
HEADERS += $$PWD/tuonti.h
SOURCES += $$PWD/lukija.cpp $$PWD/pakettituonti.cpp $$PWD/luonnos.cpp
QT += sql
SOURCES += $$PWD/finvoice.cpp $$PWD/skeema.cpp
RESOURCES += $$PWD/finvoice.qrc
win32:LIBS += -lole32 -loleaut32

MINIZ_DIR = $$(KITSAS_MINIZ_DIR)
isEmpty(MINIZ_DIR): MINIZ_DIR = $$PWD/../../dist/miniz-3.1.2
MINIZ_DIR = $$clean_path($$MINIZ_DIR)
!exists($$MINIZ_DIR/miniz.c): error("Set KITSAS_MINIZ_DIR to the extracted miniz 3.1.2 source directory.")
INCLUDEPATH += $$MINIZ_DIR
SOURCES += $$MINIZ_DIR/miniz.c $$PWD/paketti.cpp
