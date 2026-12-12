QT += widgets network sql testlib
CONFIG += c++17 testcase
TARGET = rssreader-tests
INCLUDEPATH += ..
SOURCES += tst_rssreader.cpp \
    ../src/core/rssitem.cpp \
    ../src/core/rssparser.cpp \
    ../src/core/rssfetcher.cpp \
    ../src/core/repositories/feedrepository.cpp \
    ../src/db/databasemanager.cpp \
    ../src/delegates/htmldelegate.cpp \
    ../src/models/feedtablemodel.cpp \
    ../src/models/rssmodel.cpp \
    ../src/ui/mainwindow.cpp \
    ../src/ui/dialogs/addfeeddialog.cpp
HEADERS += ../src/core/rssfetcher.h \
    ../src/models/feedtablemodel.h \
    ../src/models/rssmodel.h \
    ../src/ui/mainwindow.h \
    ../src/ui/dialogs/addfeeddialog.h
FORMS += ../src/ui/mainwindow.ui ../src/ui/dialogs/addfeeddialog.ui
RESOURCES += ../resources/resources.qrc
