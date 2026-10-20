#include "archivedialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDir>
#include <QMessageBox>
#include <QFileDialog>
#include <QSettings>

namespace {
QString g_accountFolder;
}

void ArchiveDialog::setAccountFolder(const QString &folder) { g_accountFolder = folder; }

QString ArchiveDialog::archivesRoot() {
    QString root = getBasePath(nullptr);
    if (!g_accountFolder.isEmpty()) root += "/" + g_accountFolder;
    QDir().mkpath(root);
    return root;
}

ArchiveDialog::ArchiveDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Gestione Archivi");
    setMinimumSize(520, 520);

    ensureValidBasePath();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 22, 24, 22);
    layout->setSpacing(8);

    auto *title = new QLabel("Scegli l'archivio della sagra");
    title->setProperty("role", "h1");
    layout->addWidget(title);
    auto *subtitle = new QLabel("Ogni archivio contiene menu, ordini e chiusure di una manifestazione.");
    subtitle->setProperty("role", "muted");
    subtitle->setWordWrap(true);
    layout->addWidget(subtitle);
    layout->addSpacing(8);

    // Gestione Cartella Principale
    auto *baseFolderBox = new QHBoxLayout;
    basePathLabel = new QLabel(QString("<b>Cartella dei tuoi archivi:</b><br><small>%1</small>").arg(archivesRoot()));
    basePathLabel->setWordWrap(true);
    auto *changeBaseBtn = new QPushButton("Cambia...", this);
    baseFolderBox->addWidget(basePathLabel, 1);
    baseFolderBox->addWidget(changeBaseBtn);
    layout->addLayout(baseFolderBox);

    layout->addSpacing(10);
    layout->addWidget(new QLabel("<b>Seleziona un archivio esistente:</b>"));

    listWidget = new QListWidget(this);
    layout->addWidget(listWidget);

    auto *loadBtn = new QPushButton("Apri archivio selezionato", this);
    loadBtn->setProperty("variant", "primary");
    loadBtn->setMinimumHeight(46);
    layout->addWidget(loadBtn);

    layout->addSpacing(10);
    layout->addWidget(new QLabel("<b>Oppure crea un nuovo archivio:</b>"));

    auto *newLayout = new QHBoxLayout;
    newNameEdit = new QLineEdit(this);
    newNameEdit->setPlaceholderText("Es. FESTA2026");
    auto *createBtn = new QPushButton("Crea e apri", this);
    createBtn->setMinimumHeight(40);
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
    // Doppio clic su un archivio = apri
    connect(listWidget, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        selectedProject = item->text();
        accept();
    });
    connect(newNameEdit, &QLineEdit::returnPressed, this, &ArchiveDialog::createProject);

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
        basePathLabel->setText(QString("<b>Cartella dei tuoi archivi:</b><br><small>%1</small>").arg(archivesRoot()));
        loadProjects();
    }
}

void ArchiveDialog::loadProjects() {
    listWidget->clear();
    QDir dir(archivesRoot());
    QStringList projects = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    listWidget->addItems(projects);
    if (listWidget->count() > 0) listWidget->setCurrentRow(0);
}

void ArchiveDialog::createProject() {
    QString name = newNameEdit->text().trimmed();
    if (name.isEmpty()) return;

    QDir dir(archivesRoot());
    if (!dir.exists(name)) {
        dir.mkdir(name);
        selectedProject = name;
        accept();
    } else {
        QMessageBox::warning(this, "Errore", "Un archivio con questo nome esiste già nella cartella selezionata!");
    }
}   