#ifndef KITCHENWINDOW_H
#define KITCHENWINDOW_H

#include <QMainWindow>
#include <QTcpSocket>
#include <QTableWidget>
#include <QTextEdit>
#include <QLineEdit>
#include <QComboBox>
#include <QPushButton>
#include <QMap>
#include <QSet>
#include "product.h"

class KitchenWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit KitchenWindow(QWidget *parent = nullptr);

private slots:
    void connectToCash();
    void readData();
    void refreshTable();

private:
    QTcpSocket *socket;
    QLineEdit *ipInput;
    QPushButton *connectBtn;
    QComboBox *areaCombo;
    QTableWidget *table;
    QTextEdit *history;

    QList<Order> allOrders;
    QSet<int> processedOrders;
    QMap<QString, int> cookedCounts; 

    void processOrder(const Order &o);
    void addCooked(const QString &product, int amount);

    // Gestione salvataggio e caricamento locale
    void saveCache();
    void loadCache();
};

#endif // KITCHENWINDOW_H