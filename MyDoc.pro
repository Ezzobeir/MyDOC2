QT       += core gui sql network printsupport

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    appointmentswidget.cpp \
    assistantdoctorsdialog.cpp \
    assistantengine.cpp \
    assistantpanel.cpp \
    assistanttext.cpp \
    cabinetconfig.cpp \
    changepassworddialog.cpp \
    consultationsessiondialog.cpp \
    consultationwidget.cpp \
    databasemanager.cpp \
    emailservice.cpp \
    homewidget.cpp \
    loginwindow.cpp \
    main.cpp \
    mainwindow.cpp \
    ollamaclient.cpp \
    patientdialog.cpp \
    patientfilewidget.cpp \
    patientfolder.cpp \
    preconsultationdialog.cpp \
    prescriptiondialog.cpp \
    prescriptionprinter.cpp \
    startupsound.cpp \
    usermanagerdialog.cpp \
    voiceinputbutton.cpp \
    voicerecorder.cpp \
    waitingroomwidget.cpp \
    whispertranscriber.cpp

HEADERS += \
    appointmentswidget.h \
    assistantdoctorsdialog.h \
    assistantengine.h \
    assistantpanel.h \
    assistanttext.h \
    cabinetconfig.h \
    changepassworddialog.h \
    consultationsessiondialog.h \
    consultationwidget.h \
    databasemanager.h \
    emailservice.h \
    homewidget.h \
    loginwindow.h \
    mainwindow.h \
    numberparse.h \
    ollamaclient.h \
    patientdialog.h \
    patientfilewidget.h \
    patientfolder.h \
    preconsultationdialog.h \
    prescriptiondialog.h \
    prescriptionprinter.h \
    startupsound.h \
    usermanagerdialog.h \
    voiceinputbutton.h \
    voicerecorder.h \
    waitingroomwidget.h \
    whispertranscriber.h

FORMS += \
    mainwindow.ui

# Son d'accueil (PlaySound) et enregistrement du micro (MCI).
win32: LIBS += -lwinmm



# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
