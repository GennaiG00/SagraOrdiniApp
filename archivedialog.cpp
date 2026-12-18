#include "archivedialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDir>
#include <QMessageBox>
#include <QFileDialog>
#include <QSettings>
#include <QDateTime>
#include <QDesktopServices>
#include <QUrl>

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

    auto *listButtons = new QHBoxLayout;
    auto *deleteBtn = new QPushButton("Elimina archivio…", this);
    deleteBtn->setProperty("variant", "danger");
    deleteBtn->setMinimumHeight(46);
    deleteBtn->setAutoDefault(false);
    auto *loadBtn = new QPushButton("Apri archivio selezionato", this);
    loadBtn->setProperty("variant", "primary");
    loadBtn->setMinimumHeight(46);
    listButtons->addWidget(deleteBtn);
    listButtons->addWidget(loadBtn, 1);
    layout->addLayout(listButtons);
    connect(deleteBtn, &QPushButton::clicked, this, &ArchiveDialog::deleteProject);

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
    // Elenco di tutte le cartelle usate: serve alla disinstallazione per cancellare i dati anche in quelle vecchie
    QStringList used = settings.value("archivePaths").toStringList();
    if (!used.contains(path)) settings.setValue("archivePaths", used << path);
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
    for (const QString &p : projects)
        if (!p.startsWith('_')) listWidget->addItem(p);   // "_Riepiloghi conservati" non è un archivio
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

void ArchiveDialog::deleteProject() {
    auto *item = listWidget->currentItem();
    if (!item) return;
    const QString name = item->text();
    if (name == currentArchive) {
        QMessageBox::information(this, "Elimina archivio",
                                 "Questo archivio è aperto in cassa. Apri prima un altro archivio, poi potrai eliminarlo.");
        return;
    }

    const QString root = archivesRoot();
    const QString path = root + "/" + name;
    const QString pdfDir = path + "/Riepiloghi";
    const bool hasPdf = !QDir(pdfDir).entryList({"*.pdf"}, QDir::Files).isEmpty();

    QMessageBox box(this);
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle("Elimina archivio");
    box.setText(QString("Eliminare l'archivio \"%1\"?").arg(name));
    box.setInformativeText("Menu, ordini e storico (cifrati) verranno cancellati definitivamente: "
                           "non si possono recuperare.");
    QPushButton *keep = hasPdf ? box.addButton("Elimina, tieni i PDF", QMessageBox::DestructiveRole) : nullptr;
    QPushButton *all = box.addButton(hasPdf ? "Elimina anche i PDF" : "Elimina", QMessageBox::DestructiveRole);
    box.addButton("Annulla", QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() != keep && box.clickedButton() != all) return;

    QString keptAt;
    if (box.clickedButton() == keep) {
        // I PDF si spostano in "_Riepiloghi conservati/<archivio>" nella cartella dell'account
        QString dest = root + "/_Riepiloghi conservati/" + name;
        if (QDir(dest).exists()) dest += " " + QDateTime::currentDateTime().toString("yyyy-MM-dd_hh-mm");
        QDir().mkpath(root + "/_Riepiloghi conservati");
        if (!QDir().rename(pdfDir, dest)) {
            QMessageBox::critical(this, "Elimina archivio", "Non è stato possibile mettere da parte i PDF: archivio non eliminato.");
            return;
        }
        keptAt = dest;
    }

    if (!QDir(path).removeRecursively()) {
        QMessageBox::warning(this, "Elimina archivio", "Alcuni file non sono stati eliminati (controlla i permessi della cartella).");
    }
    loadProjects();

    if (!keptAt.isEmpty()) {
        if (QMessageBox::information(this, "Archivio eliminato",
                                     QString("Archivio eliminato. I PDF sono in:\n%1\n\nVuoi aprire la cartella?").arg(keptAt),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
            QDesktopServices::openUrl(QUrl::fromLocalFile(keptAt));
    }
}
