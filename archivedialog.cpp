#include "archivedialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDir>
#include <QMessageBox>
#include <QFileDialog>
#include <QSettings>

ArchiveDialog::ArchiveDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Gestione Archivi");
    setFixedSize(450, 380);

    ensureValidBasePath();

    auto *layout = new QVBoxLayout(this);

    // Gestione Cartella Principale
    auto *baseFolderBox = new QHBoxLayout;
    basePathLabel = new QLabel(QString("<b>Cartella principale:</b><br><small>%1</small>").arg(baseArchivePath));
    basePathLabel->setWordWrap(true);
    auto *changeBaseBtn = new QPushButton("Cambia...", this);
    baseFolderBox->addWidget(basePathLabel, 1);
    baseFolderBox->addWidget(changeBaseBtn);
    layout->addLayout(baseFolderBox);

    layout->addSpacing(10);
    layout->addWidget(new QLabel("<b>Seleziona un archivio esistente:</b>"));

    listWidget = new QListWidget(this);
    layout->addWidget(listWidget);

    auto *loadBtn = new QPushButton("Carica Archivio Selezionato", this);
    loadBtn->setStyleSheet("background-color: #4CAF50; color: white; padding: 6px; font-weight: bold;");
    layout->addWidget(loadBtn);

    layout->addSpacing(10);
    layout->addWidget(new QLabel("<b>Oppure crea un nuovo archivio:</b>"));

    auto *newLayout = new QHBoxLayout;
    newNameEdit = new QLineEdit(this);
    newNameEdit->setPlaceholderText("Es. FESTA2026");
    auto *createBtn = new QPushButton("Crea e Carica", this);
    newLayout->addWidget(newNameEdit);
    newLayout->addWidget(createBtn);
    layout->addLayout(newLayout);

    connect(changeBaseBtn, &QPushButton::clicked, this, &ArchiveDialog::changeBaseFolder);
    connect(createBtn, &QPushButton::clicked, this, &ArchiveDialog::createProject);
    connect(loadBtn, &QPushButton::clicked, this, [this]() {
        if (listWidget->currentItem()) {
            selectedProject = listWidget->currentItem()->text();
            accept();
        }
    });

    loadProjects();
}

QString ArchiveDialog::getSelectedProject() const {
    return selectedProject;
}

QString ArchiveDialog::getBasePath(QWidget *parent) {
    QSettings settings("SagraOrdini", "App");
    QString path = settings.value("baseArchivePath").toString();

    // Se il percorso non esiste o è invalido, chiediamo all'utente di sceglierne uno
    while (path.isEmpty() || !QDir(path).exists()) {
        QMessageBox::information(parent, "Cartella Archivi",
            "Seleziona o crea una cartella completamente VUOTA sul PC destinata a contenere gli archivi.");

        QString selectedPath = QFileDialog::getExistingDirectory(
            parent,
            "Seleziona una cartella VUOTA per gli archivi",
            QDir::homePath(),
            QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks
        );

        if (!selectedPath.isEmpty()) {
            QDir dir(selectedPath);
            // CONTROLLO: verifica se la cartella scelta è vuota
            if (!dir.isEmpty()) {
                QMessageBox::warning(parent, "Cartella non vuota",
                    "La cartella selezionata contiene già dei file o sotto-cartelle.\n\n"
                    "Per favore seleziona una cartella vuota oppure creane una nuova (es. 'ArchiviSagra') tramite il pulsante nell'esplora risorse.");
                continue; // Ripete il ciclo finché non ne viene scelta una vuota
            }
            path = selectedPath;
            settings.setValue("baseArchivePath", path);
        } else {
            // Fallback se l'utente annulla: crea automaticamente una cartella dedicata vuota nella Home
            path = QDir::homePath() + "/ArchiviSagra";
            QDir().mkpath(path);
            settings.setValue("baseArchivePath", path);
            break;
        }
    }
    return path;
}

void ArchiveDialog::ensureValidBasePath() {
    baseArchivePath = getBasePath(this);
}

void ArchiveDialog::changeBaseFolder() {
    QSettings settings("SagraOrdini", "App");
    QString newPath = QFileDialog::getExistingDirectory(
        this,
        "Seleziona nuova cartella principale (deve essere vuota)",
        baseArchivePath,
        QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks
    );

    if (!newPath.isEmpty()) {
        // Verifica che la nuova cartella scelta sia vuota (se diversa da quella attuale)
        if (newPath != baseArchivePath) {
            QDir dir(newPath);
            if (!dir.isEmpty()) {
                QMessageBox::warning(this, "Cartella non vuota",
                    "La cartella selezionata non è vuota! Per evitare conflitti sceglierne una completamente vuota.");
                return;
            }
        }
        baseArchivePath = newPath;
        settings.setValue("baseArchivePath", baseArchivePath);
        basePathLabel->setText(QString("<b>Cartella principale:</b><br><small>%1</small>").arg(baseArchivePath));
        loadProjects();
    }
}

void ArchiveDialog::loadProjects() {
    listWidget->clear();
    QDir dir(baseArchivePath);
    QStringList projects = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    listWidget->addItems(projects);
}

void ArchiveDialog::createProject() {
    QString name = newNameEdit->text().trimmed();
    if (name.isEmpty()) return;

    QDir dir(baseArchivePath);
    if (!dir.exists(name)) {
        dir.mkdir(name);
        selectedProject = name;
        accept();
    } else {
        QMessageBox::warning(this, "Errore", "Un archivio con questo nome esiste già nella cartella selezionata!");
    }
}   