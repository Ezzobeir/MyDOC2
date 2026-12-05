#ifndef PRESCRIPTIONDIALOG_H
#define PRESCRIPTIONDIALOG_H

#include <QDialog>

#include "databasemanager.h"
#include "prescriptionprinter.h"

class QTextEdit;
class QPushButton;

class PrescriptionDialog : public QDialog
{
    Q_OBJECT

public:
    PrescriptionDialog(const PatientRecord &patient, const QString &doctorLogin, const QString &weightKg,
                       QWidget *parent = nullptr);

    // Chemin du fichier PDF créé, valable après acceptation du dialogue.
    QString savedFilePath() const { return m_savedFilePath; }

public slots:
    // Échap, croix et « Annuler » : confirmation si une ordonnance non enregistrée a été rédigée.
    void reject() override;

private slots:
    void onPreviewClicked();
    void onSaveClicked();
    void onSaveAndPrintClicked();

private:
    void setupUi();
    PrescriptionData currentData() const;
    bool hasText();
    // Enregistre le PDF dans le dossier du patient ; remplit m_savedFilePath.
    bool savePdf(const PrescriptionData &data);

    PatientRecord m_patient;
    QString m_doctorLogin;
    QString m_weightKg;
    QString m_savedFilePath;

    QTextEdit *prescriptionEdit;
    QPushButton *previewButton;
    QPushButton *saveButton;
    QPushButton *printButton;
    QPushButton *cancelButton;
};

#endif // PRESCRIPTIONDIALOG_H
