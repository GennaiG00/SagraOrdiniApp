#ifndef ARCHIVEDIALOG_H
#define ARCHIVEDIALOG_H

#include <QDialog>
#include <QListWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QString>

class ArchiveDialog : public QDialog {
    Q_OBJECT
public:
    explicit ArchiveDialog(QWidget *parent = nullptr);
    QString getSelectedProject() const;
    void setCurrentArchive(const QString &name) { currentArchive = name; }
    static QString getBasePath(QWidget *parent = nullptr); // Metodo statico helper

    // Sottocartella dell'account collegato: ogni account vede solo i propri archivi
    static void setAccountFolder(const QString &folder);
    static QString archivesRoot();   // getBasePath() + "/" + cartella account

private slots:
    void createProject();
    void changeBaseFolder();
    void deleteProject();

private:
    QListWidget *listWidget;
    QLineEdit *newNameEdit;
    QLabel *basePathLabel;
    QString selectedProject;
    QString baseArchivePath;
    QString currentArchive;   // aperto in cassa: non si può eliminare

    void loadProjects();
    void ensureValidBasePath();
};

#endif // ARCHIVEDIALOG_H