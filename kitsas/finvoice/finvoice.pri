HEADERS += $$PWD/finvoice.h
SOURCES += $$PWD/finvoice.cpp $$PWD/skeema.cpp
RESOURCES += $$PWD/finvoice.qrc
win32:LIBS += -lole32 -loleaut32
