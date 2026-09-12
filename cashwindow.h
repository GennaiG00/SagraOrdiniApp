#ifndef CASHWINDOW_H
#define CASHWINDOW_H

#include <QMainWindow>
#include <QListWidget>
#include <QLabel>
#include <QComboBox>
#include <QPushButton>
#include <QGridLayout>
#include <QTcpServer>
#include <QTcpSocket>
#include <QJsonObject>
#include <QString>
#include "product.h"

class CashWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit CashWindow(bool isAdmin, QWidget *parent = nullptr);

private slots:
    void confirm();
    void openArchiveDialog();
    void closeCash(); // Slot per la chiusura cassa di fine giornata

private:
    QString getHiddenDataPath() const;
    bool m_isAdmin;
    QList<Product> cart;
    QList<Order> orders;
    QList<Product> menu;

    QListWidget *cartView;
    QLabel *total;
    QComboBox *menuArea;
    QPushButton *addDishBtn;
    QPushButton *closeCashBtn;
    QPushButton *archiveBtn;
    QGridLayout *grid;
    QTcpServer server;
    QList<QTcpSocket*> kitchens;
    int nextNumber = 1;

    QString currentProject = "default";
    QString baseArchivePath;

    void updateCart();
    void removeSelected();
    void rebuildAreaFilter();
    void rebuildProducts();
    QMap<QString, int> parseMeat(const QString &input);
    void addProduct();
    void loadMenu();
    void saveMenu();
    QJsonObject jsonOrder(const Order &o) const;
    void broadcast();
    void newKitchen();

    void loadOrders();
    void saveOrders();
    void setProject(const QString &projectName);
    QString getProjectPath() const;
};

#endif // CASHWINDOW_H