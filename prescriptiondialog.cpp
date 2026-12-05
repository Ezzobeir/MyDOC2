#include "prescriptiondialog.h"

#include "patientfolder.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPrintDialog>
#include <QPrintPreviewDialog>
#include <QPrinter>
#include <QPushButton>
#include <QTextEdit>
#include <QVBoxLayout>

PrescriptionDialog::PrescriptionDialog(const PatientRecord &patient, const QString &doctorLogin,
                                       const QString &weightKg, QWidget *parent)
    : QDialog(parent), m_patient(patient), m_doctorLogin(doctorLogin), m_weightKg(weightKg.trimmed())
{
    setWindowTitle("Ordonnance — " + patient.firstName + " " + patient.lastName);
    setupUi();
}

void PrescriptionDialog::setupUi()
{
    QLabel *titleLabel = new QLabel(m_patient.firstName + " " + m_patient.lastName, this);
    titleLabel->setStyleSheet("font-weight: 600; font-size: 12pt;");

    QLabel *headerHint = new QLabel("En-tête incomplet : l'adresse et le téléphone du cabinet ne sont pas "
                                    "renseignés. Fichier à compléter : " +
                                        QDir::toNativeSeparators(PrescriptionPrinter::configPath()),
                                    this);
    headerHint->setWordWrap(true);
    headerHint->setStyleSheet("color: #92400E; font-size: 9pt;");
    headerHint->setVisible(PrescriptionPrinter::headerIsIncomplete());

    prescriptionEdit = new QTextEdit(this);
    prescriptionEdit->setPlaceholderText("Rédigez l'ordonnance...");
    prescriptionEdit->setAcceptRichText(false);

    cancelButton = new QPushButton("Annuler", this);
    connect(cancelButton, &QPushButton::clicked, this, &QDialog::reject);

    previewButton = new QPushButton("Aperçu", this);
    connect(previewButton, &QPushButton::clicked, this, &PrescriptionDialog::onPreviewClicked);

    saveButton = new QPushButton("Enregistrer", this);
    connect(saveButton, &QPushButton::clicked, this, &PrescriptionDialog::onSaveClicked);

    printButton = new QPushButton("Enregistrer et imprimer", this);
    connect(printButton, &QPushButton::clicked, this, &PrescriptionDialog::onSaveAndPrintClicked);

    QHBoxLayout *buttonLayout = new QHBoxLayout;
    for (QPushButton *button : {cancelButton, previewButton, saveButton, printButton}) {
        button->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        button->setAutoDefault(false);
        buttonLayout->addWidget(button);
    }

    QVBoxLayout *mainLayout = new QVBoxLayout;
    mainLayout->addWidget(titleLabel);
    mainLayout->addWidget(headerHint);
    mainLayout->addWidget(prescriptionEdit);
    mainLayout->addLayout(buttonLayout);

    setLayout(mainLayout);
    resize(560, 520);
}

void PrescriptionDialog::reject()
{
    if (!prescriptionEdit->toPlainText().trimmed().isEmpty() &&
        QMessageBox::question(this, "Ordonnance", "Abandonner cette ordonnance ? Elle ne sera pas enregistrée.",
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    QDialog::reject();
}

PrescriptionData PrescriptionDialog::currentData() const
{
    PrescriptionData data;
    data.patientName = m_patient.firstName + " " + m_patient.lastName;
    data.birthDate = m_patient.birthDate;
    data.weightKg = m_weightKg;
    data.doctorLogin = m_doctorLogin;
    data.doctorName = m_doctorLogin;
    data.text = prescriptionEdit->toPlainText().trimmed();
    data.date = QDateTime::currentDateTime();

    const QList<UserRecord> users = DatabaseManager::getAllUsers();
    for (const UserRecord &user : users) {
        if (user.login == m_doctorLogin) {
            const QString fullName = (user.firstName + " " + user.lastName).trimmed();
            if (!fullName.isEmpty()) {
                data.doctorName = fullName;
            }
            break;
        }
    }

    return data;
}

bool PrescriptionDialog::hasText()
{
    if (prescriptionEdit->toPlainText().trimmed().isEmpty()) {
        QMessageBox::warning(this, "Ordonnance", "L'ordonnance est vide.");
        return false;
    }
    return true;
}

void PrescriptionDialog::onPreviewClicked()
{
    if (!hasText()) {
        return;
    }

    const PrescriptionData data = currentData();
    QPrinter printer(QPrinter::HighResolution);
    PrescriptionPrinter::configure(printer);

    QPrintPreviewDialog preview(&printer, this);
    preview.setWindowTitle("Aperçu de l'ordonnance");
    connect(&preview, &QPrintPreviewDialog::paintRequested, this,
            [&data](QPrinter *target) { PrescriptionPrinter::render(*target, data); });
    preview.resize(700, 800);
    preview.exec();
}

bool PrescriptionDialog::savePdf(const PrescriptionData &data)
{
    QString errorMessage;
    const QString folder = PatientFolder::ensure(m_patient, errorMessage);
    if (folder.isEmpty()) {
        QMessageBox::warning(this, "Ordonnance",
                              errorMessage + "\n\nL'ordonnance n'a pas été enregistrée, elle reste dans cette fenêtre.");
        return false;
    }

    const QDir dir(folder);
    const QString baseName = "Ordonnance_" + data.date.toString("yyyy-MM-dd_HHmm");
    QString fileName = baseName + ".pdf";
    for (int suffix = 2; dir.exists(fileName); ++suffix) {
        fileName = baseName + "_" + QString::number(suffix) + ".pdf";
    }
    const QString filePath = dir.filePath(fileName);

    QPrinter pdf(QPrinter::HighResolution);
    pdf.setOutputFormat(QPrinter::PdfFormat);
    pdf.setOutputFileName(filePath);
    PrescriptionPrinter::configure(pdf);

    if (!PrescriptionPrinter::render(pdf, data) || QFileInfo(filePath).size() == 0) {
        QFile::remove(filePath);
        QMessageBox::warning(this, "Ordonnance",
                              "Impossible de créer le fichier :\n" + filePath +
                                  "\n\nL'ordonnance n'a pas été enregistrée, elle reste dans cette fenêtre.");
        return false;
    }

    m_savedFilePath = QFileInfo(filePath).absoluteFilePath();
    return true;
}

void PrescriptionDialog::onSaveClicked()
{
    if (hasText() && savePdf(currentData())) {
        accept();
    }
}

void PrescriptionDialog::onSaveAndPrintClicked()
{
    if (!hasText()) {
        return;
    }

    // Le PDF est enregistré d'abord : l'ordonnance est conservée même si l'impression échoue.
    const PrescriptionData data = currentData();
    if (!savePdf(data)) {
        return;
    }

    QPrinter printer(QPrinter::HighResolution);
    PrescriptionPrinter::configure(printer);

    QPrintDialog dialog(&printer, this);
    if (dialog.exec() != QDialog::Accepted) {
        QMessageBox::information(this, "Ordonnance",
                                  "Impression annulée. L'ordonnance est enregistrée dans le dossier du patient.");
    } else if (!PrescriptionPrinter::render(printer, data)) {
        QMessageBox::warning(this, "Ordonnance",
                              "L'impression a échoué. L'ordonnance est enregistrée :\n" + m_savedFilePath);
    }

    accept();
}
