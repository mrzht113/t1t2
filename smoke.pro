QT += widgets network concurrent
CONFIG += c++17
isEmpty(ROLE): ROLE = 1
DEFINES += ROLE=$$ROLE
SOURCES += smoke.cpp
HEADERS += restore.h
