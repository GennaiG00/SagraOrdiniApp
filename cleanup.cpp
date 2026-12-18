#include "cleanup.h"
#include "product.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>

namespace {

bool isLink(const QString &path) {
    const QFileInfo info(path);
    return info.isSymLink() || info.isJunction();
}

// Solo i file scritti dal programma: se in .data c'è altro (per esempio un PDF), resta dov'è
bool removeKnownFiles(const QString &folder) {
    bool ok = true;
    QDir dir(folder);
    const auto files = dir.entryList({"*.json", "*.json.*", "session.txt", "session.txt.*", "owner", "owner.*"},
                                     QDir::Files | QDir::Hidden);
    for (const QString &f : files)
        if (!f.endsWith(".pdf", Qt::CaseInsensitive)) ok = QFile::remove(dir.filePath(f)) && ok;
    return ok;
}

bool cleanArchive(const QString &archive) {
    const QString data = archive + "/.data";
    if (!QFileInfo(data).isDir() || isLink(data)) return true;
    if (!QFile::exists(data + "/owner") && !QFile::exists(data + "/menu.json") && !QFile::exists(data + "/session.txt"))
        return true;   // non è un archivio di Sagra Ordini
    bool ok = true;
    const QString history = data + "/storico";
    if (QFileInfo(history).isDir() && !isLink(history)) {
        ok = removeKnownFiles(history) && ok;
        QDir().rmdir(history);   // rmdir elimina solo cartelle vuote
    }
    ok = removeKnownFiles(data) && ok;
    QDir().rmdir(data);
    QDir().rmdir(archive);   // senza PDF non resta nulla da tenere
    return ok;
}

} // namespace

bool Cleanup::removeUserData() {
    bool ok = true;
    QStringList roots;
    {
        QSettings settings(AppInfo::Org, AppInfo::App);
        roots = settings.value("archivePaths").toStringList();
        roots << settings.value("baseArchivePath").toString();
    }
    roots.removeDuplicates();
    for (const QString &root : roots) {
        if (root.isEmpty() || !QDir(root).exists()) continue;
        const QDir base(root);
        const auto filter = QDir::Dirs | QDir::NoDotAndDotDot;
        for (const QString &first : base.entryList(filter)) {
            const QString level1 = base.filePath(first);
            if (isLink(level1)) continue;
            ok = cleanArchive(level1) && ok;   // archivi delle vecchie versioni: <base>/<archivio>
            for (const QString &second : QDir(level1).entryList(filter))   // <base>/<profilo>/<archivio>
                if (!isLink(level1 + "/" + second)) ok = cleanArchive(level1 + "/" + second) && ok;
            QDir().rmdir(level1);
        }
        QDir().rmdir(root);
    }

    // Profili, codice cucina e copia locale della cucina
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!appData.isEmpty() && QDir(appData).exists()) {
        ok = QDir(appData).removeRecursively() && ok;
        QDir().rmdir(QFileInfo(appData).path());
    }

    QSettings settings(AppInfo::Org, AppInfo::App);
    settings.clear();
    settings.sync();
    return ok && settings.status() == QSettings::NoError;
}
