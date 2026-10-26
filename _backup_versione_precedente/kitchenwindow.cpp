#include "kitchenwindow.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QMessageBox>
#include <QFile>

//TODO: Controllare la cconnessione, quando invio un nuovo ordine questo deve arrivare.
//Ci vuole uno storico migliore per gli ordini, qualcosa che si comprime o comunque che sia in una pagina a parte e che psosiamo controllare via via oltre che quello che abbiamo adesso.

KitchenWindow::KitchenWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("Sagra Ordini — Schermo Cucina");
    resize(1000, 700);

    auto *central = new QWidget;
    auto *mainLayout = new QHBoxLayout(central);

    auto *leftPanel = new QWidget;
    auto *leftLayout = new QVBoxLayout(leftPanel);

    auto *topBar = new QHBoxLayout;
    topBar->addWidget(new QLabel("<b>IP Cassa:</b>"));
    ipInput = new QLineEdit("127.0.0.1");
    topBar->addWidget(ipInput);
    connectBtn = new QPushButton("Connetti");
    topBar->addWidget(connectBtn);
    topBar->addSpacing(20);
    topBar->addWidget(new QLabel("<b>Filtro Postazione:</b>"));
    areaCombo = new QComboBox;
    areaCombo->addItems({"Cucina", "BAR", "GRIGLIA"});
    areaCombo->setEditable(true);
    topBar->addWidget(areaCombo);
    leftLayout->addLayout(topBar);

    table = new QTableWidget(0, 4);
    table->setHorizontalHeaderLabels({"Prodotto", "Da Preparare", "Fatti", "Azioni"});
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    leftLayout->addWidget(table);

    auto *rightPanel = new QWidget;
    auto *rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->addWidget(new QLabel("<h2>Storico Arrivi</h2>"));
    history = new QTextEdit;
    history->setReadOnly(true);
    history->setStyleSheet("font-size:14px; background:#f5f5f5;");
    rightLayout->addWidget(history);

    mainLayout->addWidget(leftPanel, 2);
    mainLayout->addWidget(rightPanel, 1);
    setCentralWidget(central);

    socket = new QTcpSocket(this);
    connect(connectBtn, &QPushButton::clicked, this, &KitchenWindow::connectToCash);
    connect(socket, &QTcpSocket::readyRead, this, &KitchenWindow::readData);
    connect(areaCombo, &QComboBox::currentTextChanged, this, &KitchenWindow::refreshTable);

    // Carica l'ultimo stato salvato
    loadCache();
}

void KitchenWindow::connectToCash() {
    socket->connectToHost(ipInput->text().trimmed(), 45454);
    if (socket->waitForConnected(2000)) {
        connectBtn->setText("Connesso!");
        connectBtn->setStyleSheet("background-color: green; color: white;");
        connectBtn->setEnabled(false);
    } else {
        QMessageBox::warning(this, "Avviso", "Impossibile connettersi alla Cassa. Verranno mostrati gli ultimi dati salvati.");
    }
}

void KitchenWindow::readData() {
    bool hasNewData = false;
    while (socket->canReadLine()) {
        QByteArray line = socket->readLine();
        QJsonDocument doc = QJsonDocument::fromJson(line);
        QJsonObject root = doc.object();

        if (root["type"] == "orders") {
            QJsonArray arr = root["orders"].toArray();
            for (auto val : arr) {
                QJsonObject obj = val.toObject();
                int number = obj["number"].toInt();

                if (!processedOrders.contains(number)) {
                    Order o; o.number = number;
                    QJsonArray items = obj["items"].toArray();
                    QString orderText = QString("<b>Ordine #%1</b><br>").arg(number);
                    for (auto itemVal : items) {
                        QJsonObject itemObj = itemVal.toObject();
                        Product p;
                        p.name = itemObj["name"].toString();
                        p.area = itemObj["area"].toString();
                        o.products.append(p);
                        orderText += QString("- %1 [%2]<br>").arg(p.name, p.area);
                    }
                    orderText += "<hr>";
                    allOrders.append(o);
                    processedOrders.insert(number);
                    history->append(orderText);
                    hasNewData = true;
                }
            }
        }
    }
    if (hasNewData) {
        saveCache();
        refreshTable();
    }
}

void KitchenWindow::refreshTable() {
    QString filterArea = areaCombo->currentText();
    QMap<QString, int> orderedCounts;

    for (const auto &o : allOrders) {
        for (const auto &p : o.products) {
            if (p.area == filterArea || filterArea.isEmpty()) {
                orderedCounts[p.name]++;
            }
        }
    }

    table->setRowCount(0);
    for (auto it = orderedCounts.begin(); it != orderedCounts.end(); ++it) {
        QString name = it.key();
        int totalOrdered = it.value();
        int totalCooked = cookedCounts.value(name, 0);
        int toPrepare = totalOrdered - totalCooked;

        int row = table->rowCount();
        table->insertRow(row);

        table->setItem(row, 0, new QTableWidgetItem(name));

        auto *itemToPrep = new QTableWidgetItem(QString::number(toPrepare));
        itemToPrep->setTextAlignment(Qt::AlignCenter);
        if (toPrepare > 0) itemToPrep->setForeground(QBrush(Qt::red));
        table->setItem(row, 1, itemToPrep);

        auto *itemDone = new QTableWidgetItem(QString::number(totalCooked));
        itemDone->setTextAlignment(Qt::AlignCenter);
        table->setItem(row, 2, itemDone);

        auto *btnWidget = new QWidget;
        auto *btnLayout = new QHBoxLayout(btnWidget);
        btnLayout->setContentsMargins(0, 0, 0, 0);

        auto *btnPlus = new QPushButton("+1 Fatto");
        auto *btnMinus = new QPushButton("-1 Errore");
        btnLayout->addWidget(btnPlus);
        btnLayout->addWidget(btnMinus);
        table->setCellWidget(row, 3, btnWidget);

        connect(btnPlus, &QPushButton::clicked, this, [this, name]() { addCooked(name, 1); });
        connect(btnMinus, &QPushButton::clicked, this, [this, name]() { addCooked(name, -1); });
    }
}

void KitchenWindow::addCooked(const QString &product, int amount) {
    int current = cookedCounts.value(product, 0);
    if (current + amount >= 0) {
        cookedCounts[product] = current + amount;
        saveCache();
        refreshTable();
    }
}

void KitchenWindow::saveCache() {
    QJsonObject root;
    QJsonArray ordersArray;

    for (const auto &o : allOrders) {
        QJsonObject orderObj;
        orderObj["number"] = o.number;
        QJsonArray itemsArray;
        for (const auto &p : o.products) {
            QJsonObject itemObj;
            itemObj["name"] = p.name;
            itemObj["area"] = p.area;
            itemsArray.append(itemObj);
        }
        orderObj["items"] = itemsArray;
        ordersArray.append(orderObj);
    }
    root["orders"] = ordersArray;

    QJsonObject cookedObj;
    for (auto it = cookedCounts.begin(); it != cookedCounts.end(); ++it) {
        cookedObj[it.key()] = it.value();
    }
    root["cooked"] = cookedObj;

    QFile file("kitchen_cache.json");
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson());
    }
}

void KitchenWindow::loadCache() {
    QFile file("kitchen_cache.json");
    if (!file.open(QIODevice::ReadOnly)) return;

    QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();

    // Ripristina ordini
    QJsonArray ordersArray = root["orders"].toArray();
    for (auto val : ordersArray) {
        QJsonObject obj = val.toObject();
        int number = obj["number"].toInt();
        Order o; o.number = number;

        QString orderText = QString("<b>Ordine #%1</b><br>").arg(number);
        QJsonArray items = obj["items"].toArray();
        for (auto itemVal : items) {
            QJsonObject itemObj = itemVal.toObject();
            Product p;
            p.name = itemObj["name"].toString();
            p.area = itemObj["area"].toString();
            o.products.append(p);
            orderText += QString("- %1 [%2]<br>").arg(p.name, p.area);
        }
        orderText += "<hr>";
        allOrders.append(o);
        processedOrders.insert(number);
        history->append(orderText);
    }

    // Ripristina conteggio piatti fatti
    QJsonObject cookedObj = root["cooked"].toObject();
    for (auto it = cookedObj.begin(); it != cookedObj.end(); ++it) {
        cookedCounts[it.key()] = it.value().toInt();
    }

    refreshTable();
}