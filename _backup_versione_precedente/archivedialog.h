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
    static QString getBasePath(QWidget *parent = nullptr); // Metodo statico helper

private slots:
    void createProject();
    void changeBaseFolder();

private:
    QListWidget *listWidget;
    QLineEdit *newNameEdit;
    QLabel *basePathLabel;
    QString selectedProject;
    QString baseArchivePath;

    void loadProjects();
    void ensureValidBasePath();
};

#endif // ARCHIVEDIALOG_H