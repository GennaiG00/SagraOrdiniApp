#include "cashwindow.h"
#include "archivedialog.h"
#include <QApplication>
#include <QAbstractItemView>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QMessageBox>
#include <QPrintDialog>
#include <QPrinter>
#include <QSet>
#include <QTextDocument>
#include <QVBoxLayout>
#include <QDir>
#include <QDateTime>
#include <QDesktopServices>
#include <QUrl>
#include <algorithm>


//TODO: Serve un bottone da cliccare per poter far poi le modifche, in questo modo possiamo aggiungere ed elimnare quando appare
//quella schermata e in più possiamo anche riorganizzare tutto.
//Dobbiamo spostare il chiudi cassa e anche quello metterlo in un menù a parte.


CashWindow::CashWindow(bool isAdmin, QWidget *parent)
    : QMainWindow(parent), m_isAdmin(isAdmin) {

    setWindowTitle(QString("Sagra Ordini — Cassa [%1]").arg(m_isAdmin ? "ADMIN" : "OPERATORE"));
    resize(950, 650);

    auto *central = new QWidget;
    auto *mainVLayout = new QVBoxLayout(central);

    // Barra Archivio in alto
    auto *topRightLayout = new QHBoxLayout;
    topRightLayout->addStretch();
    archiveBtn = new QPushButton("Seleziona Archivio...");
    archiveBtn->setCursor(Qt::PointingHandCursor);
    archiveBtn->setStyleSheet("color: #1976D2; font-weight: bold; border: none; text-decoration: underline; font-size: 14px;");
    connect(archiveBtn, &QPushButton::clicked, this, &CashWindow::openArchiveDialog);
    topRightLayout->addWidget(archiveBtn);
    mainVLayout->addLayout(topRightLayout);

    auto *layout = new QHBoxLayout;
    mainVLayout->addLayout(layout);

    auto *productsWidget = new QWidget;
    auto *productsLayout = new QVBoxLayout(productsWidget);

    auto *menuBar = new QHBoxLayout;
    menuBar->addWidget(new QLabel("<b>Area menu:</b>"));
    menuArea = new QComboBox;
    menuBar->addWidget(menuArea);

    addDishBtn = new QPushButton("+ Aggiungi piatto");
    addDishBtn->setVisible(m_isAdmin);
    menuBar->addWidget(addDishBtn);
    menuBar->addStretch();
    productsLayout->addLayout(menuBar);

    grid = new QGridLayout;
    productsLayout->addLayout(grid);

    auto *right = new QWidget;
    auto *side = new QVBoxLayout(right);
    side->addWidget(new QLabel("<h2>Ordine corrente</h2>"));

    cartView = new QListWidget;
    cartView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    side->addWidget(cartView);

    total = new QLabel;
    total->setStyleSheet("font-size:22px; font-weight:bold;");
    side->addWidget(total);

    auto *removeBtn = new QPushButton("Rimuovi elementi selezionati");
    connect(removeBtn, &QPushButton::clicked, this, &CashWindow::removeSelected);
    side->addWidget(removeBtn);

    auto *confirmBtn = new QPushButton("Conferma e stampa scontrino");
    confirmBtn->setStyleSheet("font-size:17px;padding:14px;background:#a52a2a;color:white;");
    connect(confirmBtn, &QPushButton::clicked, this, &CashWindow::confirm);
    side->addWidget(confirmBtn);

    closeCashBtn = new QPushButton("CHIUDI CASSA (Fine Giornata)");
    closeCashBtn->setStyleSheet("font-size:15px; padding:10px; background:#4A148C; color:white; font-weight:bold; margin-top:15px;");
    connect(closeCashBtn, &QPushButton::clicked, this, &CashWindow::closeCash);
    side->addWidget(closeCashBtn);

    layout->addWidget(productsWidget, 2);
    layout->addWidget(right, 1);
    setCentralWidget(central);

    connect(menuArea, &QComboBox::currentTextChanged, this, [this] { rebuildProducts(); });
    if (m_isAdmin) {
        connect(addDishBtn, &QPushButton::clicked, this, &CashWindow::addProduct);
    }

    connect(&server, &QTcpServer::newConnection, this, &CashWindow::newKitchen);
    if (!server.listen(QHostAddress::Any, 45454)) {
        QMessageBox::warning(this, "Rete", "Porta 45454 non disponibile.");
    }

    baseArchivePath = ArchiveDialog::getBasePath(this);
    openArchiveDialog();
}

QString CashWindow::getProjectPath() const {
    if (currentProject.isEmpty()) return QString();
    return QString("%1/%2").arg(baseArchivePath, currentProject);
}

QString CashWindow::getHiddenDataPath() const {
    if (currentProject.isEmpty()) return QString();
    QString hiddenPath = QString("%1/.data").arg(getProjectPath());
    QDir dir(hiddenPath);
    if (!dir.exists()) {
        dir.mkpath(".");
    }
    return hiddenPath;
}

void CashWindow::openArchiveDialog() {
    ArchiveDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        baseArchivePath = ArchiveDialog::getBasePath(this);
        setProject(dlg.getSelectedProject());
    } else if (currentProject.isEmpty()) {
        openArchiveDialog();
    }
}

void CashWindow::setProject(const QString &projectName) {
    if (projectName.trimmed().isEmpty()) return;

    currentProject = projectName.trimmed();
    archiveBtn->setText(QString("Archivio attivo: %1 (Cambia)").arg(currentProject));

    QDir().mkpath(getProjectPath());
    getHiddenDataPath();

    menu.clear();
    orders.clear();
    cart.clear();
    nextNumber = 1;

    loadMenu();
    loadOrders();

    rebuildAreaFilter();
    rebuildProducts();
    updateCart();
    broadcast();
}

void CashWindow::confirm() {
    if (cart.isEmpty()) {
        QMessageBox::information(this, "Ordine", "Il carrello è vuoto!");
        return;
    }

    Order o;
    o.number = nextNumber++;
    o.products = cart;
    orders.append(o);

    QPrinter printer(QPrinter::HighResolution);
    QPrintDialog dialog(&printer, this);
    if (dialog.exec() == QDialog::Accepted) {
        QString html = QString("<h1>Sagra - Ordine #%1</h1><hr><ul>").arg(o.number);
        double amount = 0;
        for (const auto &p : o.products) {
            html += QString("<li>%1 — € %2 [%3]</li>").arg(p.name).arg(p.price, 0, 'f', 2).arg(p.area);
            amount += p.price;
        }
        html += QString("</ul><hr><h3>Totale: € %1</h3>").arg(amount, 0, 'f', 2);
        QTextDocument doc;
        doc.setHtml(html);
        doc.print(&printer);
    }

    saveOrders();

    cart.clear();
    updateCart();
    broadcast();
}

void CashWindow::updateCart() {
    cartView->clear();
    double amount = 0;
    for (const auto &p : cart) {
        cartView->addItem(QString("%1 — € %2").arg(p.name).arg(p.price, 0, 'f', 2));
        amount += p.price;
    }
    total->setText(QString("Totale: € %1").arg(amount, 0, 'f', 2));
}

void CashWindow::removeSelected() {
    QList<int> rows;
    for (const auto *item : cartView->selectedItems()) {
        rows << cartView->row(item);
    }
    std::sort(rows.rbegin(), rows.rend());
    for (int row : rows) {
        cart.removeAt(row);
    }
    updateCart();
}

void CashWindow::rebuildAreaFilter() {
    const QString selected = menuArea->currentText();
    QSet<QString> areas;
    for (const auto &p : menu) areas.insert(p.area);

    menuArea->blockSignals(true);
    menuArea->clear();
    menuArea->addItems(areas.values());
    menuArea->model()->sort(0);
    const int index = menuArea->findText(selected);
    menuArea->setCurrentIndex(index >= 0 ? index : 0);
    menuArea->blockSignals(false);
}

void CashWindow::rebuildProducts() {
    while (auto *item = grid->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const QString area = menuArea->currentText();
    int index = 0;
    for (const auto &p : menu) {
        if (p.area != area) continue;
        auto *button = new QPushButton(QString("%1\n€ %2").arg(p.name).arg(p.price, 0, 'f', 2));
        button->setMinimumSize(160, 90);
        button->setStyleSheet("font-size:16px; font-weight:bold;");
        connect(button, &QPushButton::clicked, this, [this, p] {
            cart.append(p);
            updateCart();
        });
        grid->addWidget(button, index / 3, index % 3);
        ++index;
    }
}

QMap<QString, int> CashWindow::parseMeat(const QString &input) {
    QMap<QString, int> meat;
    for (const QString &part : input.split(',', Qt::SkipEmptyParts)) {
        const auto pair = part.split('=', Qt::SkipEmptyParts);
        if (pair.size() == 2 && pair[1].trimmed().toInt() > 0) {
            meat[pair[0].trimmed()] = pair[1].trimmed().toInt();
        }
    }
    return meat;
}

void CashWindow::addProduct() {
    QDialog dialog(this);
    dialog.setWindowTitle("Aggiungi piatto al menu");
    auto *form = new QFormLayout(&dialog);

    QLineEdit name;
    QDoubleSpinBox price;
    price.setRange(0, 999);
    price.setDecimals(2);
    price.setSuffix(" €");

    QComboBox area;
    area.setEditable(true);
    for (int i = 0; i < menuArea->count(); ++i) {
        area.addItem(menuArea->itemText(i));
    }

    area.setCurrentText(menuArea->currentText());

    QLineEdit meat;
    meat.setPlaceholderText("es. Salsicce=1, Arrosticini=2");

    form->addRow("Nome piatto:", &name);
    form->addRow("Prezzo:", &price);
    form->addRow("Area:", &area);
    form->addRow("Carne (opzionale):", &meat);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Save);
    form->addRow(buttons);

    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted || name.text().trimmed().isEmpty() || area.currentText().trimmed().isEmpty()) {
        return;
    }

    QString selectedArea = area.currentText().trimmed();

    menu.append({name.text().trimmed(), price.value(), selectedArea, parseMeat(meat.text())});
    saveMenu();
    rebuildAreaFilter();

    menuArea->setCurrentText(selectedArea);
    rebuildProducts();
}

void CashWindow::loadMenu() {
    QFile file(QString("%1/menu.json").arg(getHiddenDataPath()));
    if (!file.open(QIODevice::ReadOnly)) return;

    const auto saved = QJsonDocument::fromJson(file.readAll()).array();
    QList<Product> loaded;
    for (const auto &value : saved) {
        const auto object = value.toObject();
        QMap<QString, int> meat;
        const auto savedMeat = object["meat"].toObject();
        for (auto it = savedMeat.begin(); it != savedMeat.end(); ++it) {
            meat[it.key()] = it.value().toInt();
        }
        loaded.append({object["name"].toString(), object["price"].toDouble(), object["area"].toString(), meat});
    }
    if (!loaded.isEmpty()) menu = loaded;
}

void CashWindow::saveMenu() {
    QJsonArray saved;
    for (const auto &p : menu) {
        QJsonObject meat;
        for (auto it = p.meat.begin(); it != p.meat.end(); ++it) meat[it.key()] = it.value();
        saved.append(QJsonObject{{"name", p.name}, {"price", p.price}, {"area", p.area}, {"meat", meat}});
    }
    QFile file(QString("%1/menu.json").arg(getHiddenDataPath()));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(saved).toJson());
    }
}

QJsonObject CashWindow::jsonOrder(const Order &o) const {
    QJsonArray items;
    for (const auto &p : o.products) {
        QJsonObject product{{"name", p.name}, {"area", p.area}};
        QJsonObject meat;
        for (auto it = p.meat.begin(); it != p.meat.end(); ++it) meat[it.key()] = it.value();
        product["meat"] = meat;
        items.append(product);
    }
    return {{"number", o.number}, {"state", o.state}, {"items", items}};
}

void CashWindow::broadcast() {
    QJsonArray array;
    for (const auto &o : orders) array.append(jsonOrder(o));
    const QByteArray message = QJsonDocument(QJsonObject{{"type", "orders"}, {"orders", array}}).toJson(QJsonDocument::Compact) + '\n';
    for (auto *socket : kitchens) socket->write(message);
}

void CashWindow::newKitchen() {
    auto *socket = server.nextPendingConnection();
    kitchens.append(socket);
    connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
        kitchens.removeAll(socket);
        socket->deleteLater();
    });
    connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
        while (socket->canReadLine()) {
            const auto json = QJsonDocument::fromJson(socket->readLine()).object();
            if (json["type"] == "state") {
                const int n = json["number"].toInt();
                for (auto &o : orders) if (o.number == n) o.state = json["state"].toString();
                saveOrders();
                broadcast();
            }
        }
    });
    broadcast();
}

void CashWindow::loadOrders() {
    QFile file(QString("%1/orders.json").arg(getHiddenDataPath()));
    if (!file.open(QIODevice::ReadOnly)) return;

    const auto saved = QJsonDocument::fromJson(file.readAll()).array();
    for (const auto &val : saved) {
        auto obj = val.toObject();
        Order o;
        o.number = obj["number"].toInt();
        o.state = obj["state"].toString();
        auto items = obj["items"].toArray();
        for (const auto &itemVal : items) {
            auto itemObj = itemVal.toObject();
            Product p;
            p.name = itemObj["name"].toString();
            p.area = itemObj["area"].toString();
            o.products.append(p);
        }
        orders.append(o);
        if (o.number >= nextNumber) {
            nextNumber = o.number + 1;
        }
    }
}

void CashWindow::saveOrders() {
    QJsonArray saved;
    for (const auto &o : orders) {
        saved.append(jsonOrder(o));
    }

    QFile file(QString("%1/orders.json").arg(getHiddenDataPath()));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(saved).toJson());
    }
}

void CashWindow::closeCash() {
    auto firstCheck = QMessageBox::question(
        this,
        "Chiusura Cassa",
        "Sei sicuro di voler effettuare la CHIUSURA DI FINE GIORNATA?",
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No
    );

    if (firstCheck != QMessageBox::Yes) return;

    auto secondCheck = QMessageBox::warning(
        this,
        "CONFERMA DEFINITIVA",
        "ATTENZIONE: L'operazione genererà i report PDF e JSON di riepilogo per l'archivio corrente.\n\nConfermi la chiusura definitiva?",
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No
    );

    if (secondCheck != QMessageBox::Yes) return;

    QString projectDirStr = getProjectPath();
    QDir projectDir(projectDirStr);
    if (!projectDir.exists()) {
        projectDir.mkpath(".");
    }

    double grandTotal = 0.0;
    int totalOrders = orders.size();
    QMap<QString, int> itemQuantities;
    QMap<QString, double> itemTotals;

    for (const auto &o : orders) {
        for (const auto &p : o.products) {
            itemQuantities[p.name]++;
            itemTotals[p.name] += p.price;
            grandTotal += p.price;
        }
    }

    QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd_hh-mm-ss");
    QString dateFormatted = QDateTime::currentDateTime().toString("dd/MM/yyyy hh:mm");

    QString rawJsonPath = QString("%1/chiusura_%2.json").arg(getHiddenDataPath(), timestamp);
    QString rawPdfPath  = QString("%1/chiusura_%2.pdf").arg(getProjectPath(), timestamp);

    QString jsonAbsPath = QFileInfo(rawJsonPath).absoluteFilePath();
    QString pdfAbsPath  = QFileInfo(rawPdfPath).absoluteFilePath();

    QJsonObject root;
    root["archivio"] = currentProject;
    root["timestamp"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    root["totale_ordini"] = totalOrders;
    root["incasso_totale"] = grandTotal;

    QJsonArray itemsArray;
    for (auto it = itemQuantities.begin(); it != itemQuantities.end(); ++it) {
        QJsonObject itemObj;
        itemObj["nome"] = it.key();
        itemObj["quantita_venduta"] = it.value();
        itemObj["totale_incassato"] = itemTotals[it.key()];
        itemsArray.append(itemObj);
    }
    root["prodotti_venduti"] = itemsArray;

    QFile jsonFile(jsonAbsPath);
    if (jsonFile.open(QIODevice::WriteOnly)) {
        jsonFile.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        jsonFile.close();
    }

    QString html = QString(
        "<html><head><style>"
        "body { font-family: Helvetica, Arial, sans-serif; margin: 20px; }"
        "h1 { color: #1a237e; text-align: center; margin-bottom: 5px; }"
        "h3 { text-align: center; color: #555; margin-top: 0; }"
        "table { width: 100%; border-collapse: collapse; margin-top: 20px; }"
        "th, td { border: 1px solid #ddd; padding: 10px; text-align: left; }"
        "th { background-color: #f2f2f2; color: #333; }"
        ".total-row { font-weight: bold; background-color: #e8f5e9; font-size: 16px; }"
        ".summary-box { background: #f9f9f9; padding: 15px; border-radius: 5px; border: 1px solid #e0e0e0; margin-top: 20px; }"
        "</style></head><body>"
        "<h1>RAPPORTO CHIUSURA CASSA</h1>"
        "<h3>Archivio: %1 | Data: %2</h3>"
        "<div class='summary-box'>"
        "<p><b>Totale Ordini Evasi:</b> %3</p>"
        "<p><b>Incasso Totale Giornata:</b> <span style='color:green; font-size:18px;'><b>€ %4</b></span></p>"
        "</div>"
        "<h2>Dettaglio Prodotti Venduti</h2>"
        "<table>"
        "<tr><th>Prodotto</th><th>Qtà Venduta</th><th>Prezzo Singolo</th><th>Totale Incassato</th></tr>"
    ).arg(currentProject, dateFormatted).arg(totalOrders).arg(grandTotal, 0, 'f', 2);

    for (auto it = itemQuantities.begin(); it != itemQuantities.end(); ++it) {
        QString prodName = it.key();
        int qta = it.value();
        double totalItemPrice = itemTotals[prodName];
        double unitPrice = totalItemPrice / qta;

        html += QString(
            "<tr>"
            "<td>%1</td>"
            "<td style='text-align:center;'><b>%2</b></td>"
            "<td>€ %3</td>"
            "<td>€ %4</td>"
            "</tr>"
        ).arg(prodName).arg(qta).arg(unitPrice, 0, 'f', 2).arg(totalItemPrice, 0, 'f', 2);
    }

    html += QString(
        "<tr class='total-row'>"
        "<td colspan='3'>TOTALE COMPLESSIVO INCASSATO</td>"
        "<td>€ %1</td>"
        "</tr>"
        "</table>"
        "</body></html>"
    ).arg(grandTotal, 0, 'f', 2);

    QPrinter printer(QPrinter::HighResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(pdfAbsPath);
    printer.setPageSize(QPageSize(QPageSize::A4));

    QTextDocument doc;
    doc.setHtml(html);
    doc.print(&printer);

    if (QFile::exists(pdfAbsPath)) {
        auto msgBox = QMessageBox::information(
            this,
            "Chiusura Effettuata",
            QString("Chiusura completata con successo!\n\n"
                    "• Incasso Totale: € %1\n"
                    "• Ordini Evasi: %2\n\n"
                    "I report (PDF e JSON) sono stati salvati in:\n%3\n\n"
                    "Vuoi aprire la cartella del report?")
                .arg(grandTotal, 0, 'f', 2)
                .arg(totalOrders)
                .arg(pdfAbsPath),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::Yes
        );

        if (msgBox == QMessageBox::Yes) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(projectDir.absolutePath()));
        }
    } else {
        QMessageBox::critical(this, "Errore Salvataggio",
            QString("Non è stato possibile salvare il file PDF in:\n%1\nVerifica i permessi della cartella.").arg(pdfAbsPath));
    }
}