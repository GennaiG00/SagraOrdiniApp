#include "kitchenwindow.h"
#include "theme.h"

#include <QApplication>
#include <QButtonGroup>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QTableWidget>
#include <functional>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QShortcut>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTime>
#include <QVBoxLayout>
#include <algorithm>

namespace {
constexpr int WarnAfterMin = 10;   // scheda gialla dopo 10 minuti
constexpr int LateAfterMin = 20;   // scheda rossa dopo 20 minuti
constexpr int CardMinWidth = 300;

QString cachePath() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + "/kitchen_cache.json";
}

void clearLayout(QLayout *layout) {
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }
}
} // namespace

// ===========================================================================
// Costruzione
// ===========================================================================
KitchenWindow::KitchenWindow(const QString &code, QWidget *parent) : QMainWindow(parent), accessCode(code) {
    setWindowTitle("Sagra Ordini — Cucina");
    resize(1366, 840);

    QSettings s(AppInfo::Org, AppInfo::App);
    station = s.value("kitchen/station").toString();
    autoDiscover = s.value("kitchen/auto", true).toBool();
    manualHost = s.value("kitchen/manualHost").toString();
    lastHost = s.value("kitchen/lastHost").toString();

    buildUi();

    socket = new QTcpSocket(this);
    connect(socket, &QTcpSocket::connected, this, &KitchenWindow::onConnected);
    connect(socket, &QTcpSocket::disconnected, this, [this] { updateConnectionUi(); });
    connect(socket, &QTcpSocket::readyRead, this, &KitchenWindow::readData);
    connect(socket, &QAbstractSocket::errorOccurred, this, [this] { updateConnectionUi(); });

    discovery = new QUdpSocket(this);
    discovery->bind(QHostAddress::AnyIPv4, Net::DiscoveryPort,
                    QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
    connect(discovery, &QUdpSocket::readyRead, this, &KitchenWindow::onDiscovery);

    lastRx.start();
    connectClock.start();
    retryClock.start();
    pingClock.start();

    tick = new QTimer(this);
    tick->setInterval(1000);
    connect(tick, &QTimer::timeout, this, &KitchenWindow::onTick);
    tick->start();

    loadCache();
    rebuildStations();
    rebuild();
    updateConnectionUi();
    QTimer::singleShot(300, this, &KitchenWindow::tryConnect);
}

void KitchenWindow::buildUi() {
    auto *central = new QWidget;
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---- barra superiore ----
    auto *bar = new QFrame;
    bar->setObjectName("TopBar");
    auto *top = new QHBoxLayout(bar);
    top->setContentsMargins(18, 10, 12, 10);
    top->setSpacing(10);
    auto *title = new QLabel("Cucina");
    title->setObjectName("AppTitle");
    top->addWidget(title);
    top->addSpacing(12);

    auto *stationBar = new QWidget;
    stationLayout = new QHBoxLayout(stationBar);
    stationLayout->setContentsMargins(0, 0, 0, 0);
    stationLayout->setSpacing(4);
    stationGroup = new QButtonGroup(this);
    stationGroup->setExclusive(true);
    top->addWidget(stationBar);
    top->addStretch();

    connPill = new QLabel;
    connPill->setObjectName("StatusPill");
    top->addWidget(connPill);
    clockLabel = new QLabel(QTime::currentTime().toString("HH:mm"));
    clockLabel->setObjectName("Clock");
    top->addWidget(clockLabel);

    auto *fullBtn = new QPushButton("⛶");
    fullBtn->setProperty("variant", "icon");
    fullBtn->setToolTip("Schermo intero (F11)");
    fullBtn->setCursor(Qt::PointingHandCursor);
    connect(fullBtn, &QPushButton::clicked, this, [this] { isFullScreen() ? showNormal() : showFullScreen(); });
    top->addWidget(fullBtn);

    auto *gearBtn = new QPushButton("⚙");
    gearBtn->setProperty("variant", "icon");
    gearBtn->setToolTip("Impostazioni: collegamento alla cassa e aspetto");
    gearBtn->setCursor(Qt::PointingHandCursor);
    connect(gearBtn, &QPushButton::clicked, this, &KitchenWindow::openConnectionSettings);
    top->addWidget(gearBtn);

    auto *logoutBtn = new QPushButton("Esci");
    logoutBtn->setProperty("variant", "icon");
    logoutBtn->setToolTip("Esci e torna alla schermata di accesso");
    logoutBtn->setCursor(Qt::PointingHandCursor);
    connect(logoutBtn, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, "Esci", "Vuoi uscire e tornare alla schermata di accesso?",
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
            emit logoutRequested();
    });
    top->addWidget(logoutBtn);
    root->addWidget(bar);

    // ---- avviso connessione ----
    banner = new QFrame;
    banner->setObjectName("Banner");
    auto *bl = new QHBoxLayout(banner);
    bl->setContentsMargins(18, 10, 18, 10);
    bannerLabel = new QLabel;
    bannerLabel->setWordWrap(true);
    bl->addWidget(bannerLabel, 1);
    banner->hide();
    root->addWidget(banner);

    // ---- corpo ----
    auto *body = new QHBoxLayout;
    body->setContentsMargins(18, 12, 18, 18);
    body->setSpacing(18);

    auto *left = new QVBoxLayout;
    left->setSpacing(10);
    auto *tabs = new QHBoxLayout;
    tabTodo = new QPushButton("Da fare");
    tabDone = new QPushButton("Completati");
    auto *tabGroup = new QButtonGroup(this);
    int id = 0;
    for (auto *b : {tabTodo, tabDone}) {
        b->setProperty("variant", "tab");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        tabGroup->addButton(b, id++);
        tabs->addWidget(b);
    }
    tabTodo->setChecked(true);
    connect(tabGroup, &QButtonGroup::idClicked, this, [this](int which) {
        showCompleted = (which == 1);
        scroll->verticalScrollBar()->setValue(0);
        requestRebuild();
    });
    tabs->addStretch();
    auto *hint = new QLabel("Tocca un piatto per segnarlo come pronto");
    hint->setProperty("role", "muted");
    tabs->addWidget(hint);
    tabs->addSpacing(12);
    auto *menuBtn = new QPushButton("Piatti esauriti");
    menuBtn->setCursor(Qt::PointingHandCursor);
    menuBtn->setToolTip("Segna i piatti finiti: la cassa non potrà più venderli");
    connect(menuBtn, &QPushButton::clicked, this, &KitchenWindow::openMenuDialog);
    tabs->addWidget(menuBtn);
    left->addLayout(tabs);

    scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->installEventFilter(this);
    left->addWidget(scroll, 1);

    undoBar = new QFrame;
    undoBar->setObjectName("UndoBar");
    auto *ul = new QHBoxLayout(undoBar);
    ul->setContentsMargins(18, 10, 10, 10);
    undoLabel = new QLabel;
    auto *undoBtn = new QPushButton("ANNULLA");
    undoBtn->setCursor(Qt::PointingHandCursor);
    ul->addWidget(undoLabel, 1);
    ul->addWidget(undoBtn);
    undoBar->hide();
    left->addWidget(undoBar);
    undoTimer.setSingleShot(true);
    connect(&undoTimer, &QTimer::timeout, undoBar, &QWidget::hide);
    connect(undoBtn, &QPushButton::clicked, this, [this] {
        if (lastBumped >= 0) setOrderDone(lastBumped, false);
        lastBumped = -1;
        undoBar->hide();
    });
    body->addLayout(left, 1);

    // ---- riepilogo a destra ----
    auto *side = new QFrame;
    side->setObjectName("Card");
    side->setFixedWidth(300);
    auto *sl = new QVBoxLayout(side);
    sl->setContentsMargins(18, 18, 14, 18);
    sl->setSpacing(6);
    auto *sideTitle = new QLabel("Da preparare");
    sideTitle->setProperty("role", "h1");
    summaryTitle = new QLabel;
    summaryTitle->setProperty("role", "muted");
    sl->addWidget(sideTitle);
    sl->addWidget(summaryTitle);
    auto *sumScroll = new QScrollArea;
    sumScroll->setWidgetResizable(true);
    sumScroll->setFrameShape(QFrame::NoFrame);
    sumScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *sumHost = new QWidget;
    sumHost->setObjectName("ScrollHost");
    summaryLayout = new QVBoxLayout(sumHost);
    summaryLayout->setContentsMargins(0, 8, 4, 0);
    summaryLayout->setSpacing(6);
    sumScroll->setWidget(sumHost);
    sl->addWidget(sumScroll, 1);
    body->addWidget(side);

    root->addLayout(body, 1);
    setCentralWidget(central);

    auto *fs = new QShortcut(QKeySequence(Qt::Key_F11), this);
    connect(fs, &QShortcut::activated, this, [this] { isFullScreen() ? showNormal() : showFullScreen(); });
}

bool KitchenWindow::eventFilter(QObject *obj, QEvent *event) {
    if (obj == scroll && event->type() == QEvent::Resize && columnsForWidth() != lastColumns)
        requestRebuild();
    return QMainWindow::eventFilter(obj, event);
}

// ===========================================================================
// Rete: connessione automatica, battito, coda offline
// ===========================================================================
QString KitchenWindow::targetHost() const {
    if (!autoDiscover) return manualHost;
    if (!discoveredHost.isEmpty()) return discoveredHost;
    return lastHost;   // ultimo indirizzo che ha funzionato
}

void KitchenWindow::handleDenied(const QString &reason) {
    if (denied) return;
    denied = true;
    socket->abort();
    const bool locked = reason == "locked";
    if (!locked) QSettings(AppInfo::Org, AppInfo::App).remove("kitchen/code");   // non ricordare un codice sbagliato
    QTimer::singleShot(0, this, [this, locked] {
        QMessageBox::warning(this, locked ? "Troppi tentativi" : "Codice errato",
                             locked ? "Troppi tentativi con un codice sbagliato. Riprova tra 10 minuti."
                                    : "Il codice cucina non è corretto.\nChiedilo a chi gestisce la cassa "
                                      "(Menu ☰ → Codice cucina).");
        emit logoutRequested();
    });
}

void KitchenWindow::tryConnect() {
    if (denied) return;
    if (socket->state() != QAbstractSocket::UnconnectedState) return;
    const QString host = targetHost();
    if (host.isEmpty()) {
        updateConnectionUi();
        return;
    }
    currentHost = host;
    connectClock.restart();
    socket->connectToHost(host, Net::TcpPort);
    updateConnectionUi();
}

void KitchenWindow::onConnected() {
    socket->setSocketOption(QAbstractSocket::KeepAliveOption, 1);
    socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    lastRx.restart();
    pingClock.restart();

    lastHost = currentHost;
    QSettings(AppInfo::Org, AppInfo::App).setValue("kitchen/lastHost", lastHost);

    // Il "hello" con la prova del codice parte quando la cassa manda la sua sfida (vedi readData)
    updateConnectionUi();
}

void KitchenWindow::onDiscovery() {
    while (discovery->hasPendingDatagrams()) {
        QByteArray data;
        data.resize(int(discovery->pendingDatagramSize()));
        QHostAddress sender;
        discovery->readDatagram(data.data(), data.size(), &sender);
        const QJsonObject j = QJsonDocument::fromJson(data).object();
        if (j["app"].toString() != "SagraOrdini") continue;

        bool isV4 = false;
        const quint32 v4 = sender.toIPv4Address(&isV4);
        const QString host = isV4 ? QHostAddress(v4).toString() : sender.toString();
        if (host == discoveredHost) continue;
        // Preferiamo l'indirizzo di rete a 127.0.0.1 (stesso PC) solo se non ne abbiamo già uno
        if (!discoveredHost.isEmpty() && host == "127.0.0.1") continue;
        discoveredHost = host;
        if (autoDiscover && socket->state() == QAbstractSocket::UnconnectedState) tryConnect();
    }
}

void KitchenWindow::onTick() {
    const auto st = socket->state();
    if (st == QAbstractSocket::ConnectedState) {
        if (lastRx.elapsed() > Net::DeadAfterMs) {
            socket->abort();   // la cassa non risponde più: si riparte
            retryClock.restart();
        } else if (pingClock.elapsed() >= Net::PingIntervalMs) {
            send({{"type", "ping"}});
            pingClock.restart();
        }
    } else if (st == QAbstractSocket::ConnectingState || st == QAbstractSocket::HostLookupState) {
        if (connectClock.elapsed() > 4000) {
            socket->abort();
            if (autoDiscover) discoveredHost.clear();   // forse la cassa ha cambiato indirizzo
        }
    } else if (st == QAbstractSocket::UnconnectedState && retryClock.elapsed() > 2000) {
        retryClock.restart();
        tryConnect();
    }

    const QTime now = QTime::currentTime();
    clockLabel->setText(now.toString("HH:mm"));
    if (now.minute() != lastMinute) {   // aggiorna i minuti di attesa sulle schede
        lastMinute = now.minute();
        requestRebuild();
    }
    updateConnectionUi();
}

void KitchenWindow::updateConnectionUi() {
    const auto st = socket ? socket->state() : QAbstractSocket::UnconnectedState;
    QString text, state, bannerText;
    if (st == QAbstractSocket::ConnectedState) {
        text = "●  Collegato alla cassa";
        state = "ok";
    } else {
        const bool connecting = (st == QAbstractSocket::ConnectingState || st == QAbstractSocket::HostLookupState);
        text = connecting ? "●  Collegamento…" : "●  Non collegato";
        state = connecting ? "warn" : "bad";
        if (targetHost().isEmpty())
            bannerText = "Cerco la cassa sulla rete…  Controlla che la cassa sia accesa e sulla stessa rete Wi-Fi, "
                         "oppure inserisci il suo indirizzo con ⚙.";
        else
            bannerText = QString("Collegamento con la cassa (%1) assente — riprovo da solo ogni pochi secondi. "
                                 "Gli ordini mostrati potrebbero non essere aggiornati.").arg(targetHost());
        if (!pendingOps.isEmpty())
            bannerText += QString("  %1 spunte verranno inviate appena torna il collegamento.").arg(pendingOps.size());
    }

    if (connPill->text() != text || connPill->property("state").toString() != state) {
        connPill->setText(text);
        connPill->setProperty("state", state);
        Theme::repolish(connPill);
    }
    connPill->setToolTip(currentHost.isEmpty() ? QString("Nessuna cassa trovata") : QString("Cassa: %1").arg(currentHost));
    if (bannerLabel->text() != bannerText) bannerLabel->setText(bannerText);
    banner->setVisible(!bannerText.isEmpty());
}

void KitchenWindow::openConnectionSettings() {
    QDialog d(this);
    d.setWindowTitle("Impostazioni cucina");
    d.setMinimumWidth(480);
    auto *v = new QVBoxLayout(&d);
    v->setContentsMargins(24, 24, 24, 24);
    v->setSpacing(12);

    auto *title = new QLabel("Come trovare la cassa");
    title->setProperty("role", "h1");
    v->addWidget(title);

    auto *autoRb = new QRadioButton("Automaticamente sulla rete (consigliato)");
    auto *manualRb = new QRadioButton("Usa questo indirizzo IP:");
    auto *ip = new QLineEdit(manualHost);
    ip->setPlaceholderText("es. 192.168.1.20  (lo trovi in basso a destra nella cassa)");
    autoRb->setChecked(autoDiscover);
    manualRb->setChecked(!autoDiscover);
    ip->setEnabled(!autoDiscover);
    connect(manualRb, &QRadioButton::toggled, ip, &QWidget::setEnabled);
    v->addWidget(autoRb);
    v->addWidget(manualRb);
    v->addWidget(ip);

    auto *info = new QLabel(
        QString("Stato: %1\nCassa trovata in automatico: %2")
            .arg(socket->state() == QAbstractSocket::ConnectedState ? QString("collegato a %1").arg(currentHost)
                                                                    : QString("non collegato"),
                 discoveredHost.isEmpty() ? QString("nessuna") : discoveredHost));
    info->setProperty("role", "muted");
    v->addWidget(info);

    v->addSpacing(8);
    auto *looksTitle = new QLabel("Aspetto");
    looksTitle->setProperty("role", "h1");
    v->addWidget(looksTitle);
    auto *looks = new QComboBox;
    looks->addItem("Professionale");
    looks->addItem("Sagra (colori caldi)");
    looks->setCurrentIndex(Theme::variant() == Theme::Variant::Warm ? 1 : 0);
    v->addWidget(looks);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    v->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    if (d.exec() != QDialog::Accepted) return;

    const auto wanted = looks->currentIndex() == 1 ? Theme::Variant::Warm : Theme::Variant::Professional;
    if (wanted != Theme::variant()) {
        Theme::setVariant(*qApp, wanted);
        stationAreas.clear();   // forza la ricostruzione dei bottoni colorati
        rebuildStations();
        requestRebuild();
    }

    const bool newAuto = autoRb->isChecked();
    const QString newHost = ip->text().trimmed();
    if (newAuto == autoDiscover && newHost == manualHost) return;   // collegamento invariato
    autoDiscover = newAuto;
    manualHost = newHost;
    QSettings s(AppInfo::Org, AppInfo::App);
    s.setValue("kitchen/auto", autoDiscover);
    s.setValue("kitchen/manualHost", manualHost);

    socket->abort();
    retryClock.restart();
    tryConnect();
}

void KitchenWindow::send(const QJsonObject &message) {
    if (socket->state() == QAbstractSocket::ConnectedState)
        socket->write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
}

void KitchenWindow::queueOp(const QJsonObject &opIn) {
    QJsonObject op = opIn;
    op["session"] = session;   // la cassa scarta spunte riferite a una giornata già chiusa
    Model::applyKitchenOp(orders, op);   // aggiornamento immediato a schermo
    if (socket->state() == QAbstractSocket::ConnectedState) send(op);
    else pendingOps.append(op);
    saveCache();
    requestRebuild();
    updateConnectionUi();
}

void KitchenWindow::flushPending() {
    for (const auto &op : pendingOps) send(op);
    pendingOps.clear();
    saveCache();
}

void KitchenWindow::setLineDone(int number, int line, bool done) {
    queueOp({{"type", "line"}, {"number", number}, {"line", line}, {"done", done}});
}

void KitchenWindow::setOrderDone(int number, bool done) {
    queueOp({{"type", "area"}, {"number", number}, {"area", station}, {"done", done}});
    if (done) {
        lastBumped = number;
        undoLabel->setText(QString("Ordine n° %1 segnato come pronto").arg(number));
        undoBar->show();
        undoTimer.start(7000);
    }
}

void KitchenWindow::readData() {
    lastRx.restart();
    bool changed = false;
    int fresh = 0;

    while (socket->canReadLine()) {
        const auto doc = QJsonDocument::fromJson(socket->readLine());
        if (!doc.isObject()) continue;
        const QJsonObject j = doc.object();
        const QString type = j["type"].toString();
        if (type == "challenge") {
            send({{"type", "hello"}, {"role", "kitchen"}, {"station", station},
                  {"host", QSysInfo::machineHostName()},
                  {"proof", Net::proof(accessCode, j["nonce"].toString())}});
            flushPending();
            continue;
        }
        if (type == "denied") {
            handleDenied(j["reason"].toString());
            return;
        }
        if (type != "orders") continue;   // ping e altro: basta aver aggiornato lastRx

        if (j.contains("menu")) {
            QList<Product> newMenu;
            for (const auto &v : j["menu"].toArray()) newMenu << Model::productFromJson(v.toObject());
            menu = newMenu;
            emit menuUpdated();
        }

        const QString newProject = j["project"].toString();
        const QString newSession = j["session"].toString();
        if (newProject != project || newSession != session) {
            // Nuovo archivio o nuova giornata: niente suoni per gli ordini già presenti
            project = newProject;
            session = newSession;
            knownNumbers.clear();
            firstSnapshot = true;
        }

        const QDateTime serverTime = QDateTime::fromString(j["serverTime"].toString(), Qt::ISODateWithMs);
        if (serverTime.isValid()) clockOffsetMs = QDateTime::currentDateTime().msecsTo(serverTime);

        QList<Order> incoming;
        for (const auto &v : j["orders"].toArray()) incoming << Model::orderFromJson(v.toObject());
        for (const auto &o : incoming) {
            if (knownNumbers.contains(o.number)) continue;
            knownNumbers.insert(o.number);
            if (!firstSnapshot && o.isOpen() && o.hasArea(station) && !o.isAreaDone(station)) ++fresh;
        }
        firstSnapshot = false;
        orders = incoming;
        changed = true;
    }

    if (changed) {
        if (fresh > 0) QApplication::beep();   // nuovo ordine per questa postazione
        rebuildStations();
        requestRebuild();
        saveCache();
    }
}

// ===========================================================================
// Interfaccia: schede ordine e riepilogo
// ===========================================================================
void KitchenWindow::rebuildStations() {
    QStringList areas;
    for (const auto &p : menu)   // i reparti nascono dal menu...
        if (!p.area.isEmpty() && !areas.contains(p.area)) areas << p.area;
    for (const auto &o : orders) // ...e dagli ordini (anche vecchi piatti tolti dal menu)
        for (const auto &l : o.lines)
            if (!l.area.isEmpty() && !areas.contains(l.area)) areas << l.area;
    if (!station.isEmpty() && !areas.contains(station)) areas << station;
    std::sort(areas.begin(), areas.end(), [](const QString &a, const QString &b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    if (areas == stationAreas && !stationGroup->buttons().isEmpty()) return;
    stationAreas = areas;

    for (auto *b : stationGroup->buttons()) stationGroup->removeButton(b);
    clearLayout(stationLayout);

    QStringList all{QString()};
    all << areas;
    for (const QString &area : all) {
        auto *b = new QPushButton(area.isEmpty() ? QString("Tutte") : area);
        b->setProperty("variant", "seg");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        if (!area.isEmpty()) {
            const QString c = Model::areaColor(area).name();
            b->setStyleSheet(QString("QPushButton:checked { background: %1; }").arg(c));
        }
        b->setChecked(area == station);
        connect(b, &QPushButton::clicked, this, [this, area] {
            station = area;
            QSettings(AppInfo::Org, AppInfo::App).setValue("kitchen/station", station);
            send({{"type", "hello"}, {"role", "kitchen"}, {"station", station}, {"host", QSysInfo::machineHostName()}});
            scroll->verticalScrollBar()->setValue(0);
            requestRebuild();
        });
        stationGroup->addButton(b);
        stationLayout->addWidget(b);
    }
}

void KitchenWindow::requestRebuild() {
    // Ricostruzione rimandata al prossimo giro del ciclo eventi: evita di distruggere
    // il bottone appena toccato mentre sta ancora gestendo il clic.
    if (rebuildPending) return;
    rebuildPending = true;
    QTimer::singleShot(0, this, [this] {
        rebuildPending = false;
        rebuild();
    });
}

int KitchenWindow::columnsForWidth() const {
    return qMax(1, (scroll->width() - 12) / CardMinWidth);
}

int KitchenWindow::ageMinutes(const Order &o) const {
    if (!o.created.isValid()) return 0;
    const QDateTime nowAtCash = QDateTime::currentDateTime().addMSecs(clockOffsetMs);
    return qMax<qint64>(0, o.created.secsTo(nowAtCash) / 60);
}

void KitchenWindow::rebuild() {
    QList<const Order *> todo, done;
    for (const auto &o : orders) {
        if (o.state == "cancelled" || !o.hasArea(station)) continue;
        const bool finished = (o.state == "delivered") || o.isAreaDone(station);
        (finished ? done : todo) << &o;
    }
    std::sort(todo.begin(), todo.end(), [](const Order *a, const Order *b) { return a->number < b->number; });
    std::sort(done.begin(), done.end(), [](const Order *a, const Order *b) { return a->number > b->number; });
    if (done.size() > 60) done = done.mid(0, 60);

    tabTodo->setText(QString("Da fare  ·  %1").arg(todo.size()));
    tabDone->setText(QString("Completati  ·  %1").arg(done.size()));

    const int scrollPos = scroll->verticalScrollBar()->value();
    const auto &list = showCompleted ? done : todo;

    auto *host = new QWidget;
    host->setObjectName("ScrollHost");
    auto *columnsLayout = new QHBoxLayout(host);
    columnsLayout->setContentsMargins(0, 0, 8, 0);
    columnsLayout->setSpacing(14);

    if (list.isEmpty()) {
        auto *empty = new QLabel(showCompleted ? "Nessun ordine completato"
                                               : "Nessun ordine da preparare\n\nI nuovi ordini compaiono qui da soli.");
        empty->setProperty("role", "emptyBig");
        empty->setAlignment(Qt::AlignCenter);
        columnsLayout->addWidget(empty);
    } else {
        // Griglia regolare: si legge riga per riga da sinistra a destra (dal più vecchio),
        // tutte le schede hanno la stessa larghezza e quelle sulla stessa riga la stessa altezza.
        lastColumns = columnsForWidth();
        auto *grid = new QGridLayout;
        grid->setHorizontalSpacing(14);
        grid->setVerticalSpacing(14);
        for (int c = 0; c < lastColumns; ++c) {
            grid->setColumnStretch(c, 1);
            grid->setColumnMinimumWidth(c, CardMinWidth - 40);
        }
        int index = 0;
        for (const Order *o : list) {
            grid->addWidget(makeCard(*o, showCompleted), index / lastColumns, index % lastColumns);
            ++index;
        }
        grid->setRowStretch((index + lastColumns - 1) / lastColumns, 1);   // spinge le righe in alto
        columnsLayout->addLayout(grid, 1);
    }

    QWidget *old = scroll->takeWidget();
    scroll->setWidget(host);
    if (old) old->deleteLater();
    QTimer::singleShot(0, this, [this, scrollPos] { scroll->verticalScrollBar()->setValue(scrollPos); });

    rebuildSummary();
}

QWidget *KitchenWindow::makeCard(const Order &o, bool completedView) {
    auto *card = new QFrame;
    card->setObjectName("OrderCard");
    auto *v = new QVBoxLayout(card);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // Intestazione: numero + minuti di attesa, colorata in base al ritardo
    const int minutes = ageMinutes(o);
    QString age = "fresh";
    if (completedView) age = "done";
    else if (minutes >= LateAfterMin) age = "late";
    else if (minutes >= WarnAfterMin) age = "warn";

    auto *header = new QFrame;
    header->setObjectName("CardHeader");
    header->setProperty("age", age);
    auto *h = new QHBoxLayout(header);
    h->setContentsMargins(16, 8, 16, 8);
    auto *num = new QLabel(QString("#%1").arg(o.number));
    num->setObjectName("CardNumber");
    QString timeText;
    if (completedView) timeText = o.created.isValid() ? o.created.toString("HH:mm") : QString();
    else timeText = minutes < 1 ? QString("adesso") : QString("%1 min").arg(minutes);
    auto *time = new QLabel(timeText);
    time->setObjectName("CardTime");
    h->addWidget(num);
    h->addStretch();
    h->addWidget(time);
    v->addWidget(header);

    if (!o.note.isEmpty()) {
        auto *note = new QLabel(QString("✎  %1").arg(o.note));
        note->setObjectName("CardNote");
        note->setWordWrap(true);
        v->addWidget(note);
    }

    // Righe: ogni piatto è un bottone grande da toccare
    for (int i = 0; i < o.lines.size(); ++i) {
        const OrderLine &l = o.lines[i];
        if (!lineVisible(l)) continue;
        const bool isDone = l.isDone();
        const QString areaColor = Model::areaColor(l.area).name();

        auto *b = new QPushButton;
        b->setProperty("variant", "line");
        b->setCheckable(true);
        b->setChecked(isDone);
        b->setCursor(Qt::PointingHandCursor);
        b->setMinimumHeight(58);
        b->setStyleSheet(QString("QPushButton { border-left: 6px solid %1; }").arg(isDone ? Theme::hex("border2") : areaColor));

        auto *row = new QHBoxLayout(b);
        row->setContentsMargins(14, 8, 14, 8);
        row->setSpacing(12);

        auto *check = new QLabel(isDone ? "✓" : "");
        check->setFixedSize(30, 30);
        check->setAlignment(Qt::AlignCenter);
        check->setStyleSheet(isDone
            ? QString("background: %1; color: white; border-radius: 15px; font-size: 16px; font-weight: 700;").arg(Theme::hex("ok"))
            : QString("background: %1; border: 2px solid %2; border-radius: 15px;").arg(Theme::hex("surface"), areaColor));

        auto *qty = new QLabel(QString("%1×").arg(l.qty));
        qty->setObjectName("LineQty");
        qty->setProperty("done", isDone);
        qty->setMinimumWidth(40);

        auto *name = new QLabel(l.name);
        name->setObjectName("LineName");
        name->setProperty("done", isDone);
        name->setWordWrap(true);
        if (isDone) {
            QFont f = name->font();
            f.setStrikeOut(true);
            name->setFont(f);
        }

        row->addWidget(check);
        row->addWidget(qty);
        row->addWidget(name, 1);

        if (station.isEmpty()) {   // vista "Tutte": mostra a quale postazione tocca
            auto *tag = new QLabel(l.area);
            tag->setObjectName("LineArea");
            tag->setStyleSheet(QString("background: %1;").arg(isDone ? Theme::hex("text3") : areaColor));
            row->addWidget(tag);
        }
        for (auto *w : {static_cast<QWidget *>(check), static_cast<QWidget *>(qty), static_cast<QWidget *>(name)})
            w->setAttribute(Qt::WA_TransparentForMouseEvents);

        const int number = o.number;
        connect(b, &QPushButton::clicked, this, [this, number, i](bool checked) { setLineDone(number, i, checked); });
        v->addWidget(b);
    }

    // Stato delle altre postazioni (utile per coordinarsi: "il bar ha già fatto?")
    if (!station.isEmpty()) {
        QStringList others;
        for (const QString &area : o.areas()) {
            if (area == station) continue;
            others << QString("%1 %2").arg(area, o.isAreaDone(area) ? QString("✓") : QString("…"));
        }
        if (!others.isEmpty()) {
            auto *other = new QLabel(QString("Altre postazioni:  %1").arg(others.join("   ")));
            other->setObjectName("CardOther");
            other->setWordWrap(true);
            v->addWidget(other);
        }
    }

    v->addStretch(1);   // il bottone resta in fondo: schede della stessa riga allineate

    auto *foot = new QWidget;
    auto *fl = new QHBoxLayout(foot);
    fl->setContentsMargins(12, 10, 12, 12);
    const int number = o.number;
    if (!completedView) {
        auto *ready = new QPushButton(station.isEmpty() ? QString("✓  Tutto pronto")
                                                        : QString("✓  %1 pronto").arg(station));
        ready->setProperty("variant", "bump");
        ready->setMinimumHeight(50);
        ready->setCursor(Qt::PointingHandCursor);
        connect(ready, &QPushButton::clicked, this, [this, number] { setOrderDone(number, true); });
        fl->addWidget(ready);
    } else {
        auto *reopen = new QPushButton("↺  Riapri ordine");
        reopen->setMinimumHeight(44);
        reopen->setCursor(Qt::PointingHandCursor);
        connect(reopen, &QPushButton::clicked, this, [this, number] { setOrderDone(number, false); });
        fl->addWidget(reopen);
    }
    v->addWidget(foot);
    return card;
}

void KitchenWindow::rebuildSummary() {
    clearLayout(summaryLayout);
    summaryTitle->setText(station.isEmpty() ? QString("Tutte le postazioni") : QString("Postazione: %1").arg(station));

    // Conta quante porzioni mancano per ogni piatto (e quanta carne va messa sul fuoco)
    QMap<QString, int> counts;
    QMap<QString, QString> areaOf;
    QMap<QString, int> meat;
    for (const auto &o : orders) {
        if (!o.isOpen()) continue;
        for (const auto &l : o.lines) {
            if (!lineVisible(l) || l.isDone()) continue;
            counts[l.name] += l.remaining();
            areaOf[l.name] = l.area;
            for (auto it = l.meat.cbegin(); it != l.meat.cend(); ++it) meat[it.key()] += it.value() * l.remaining();
        }
    }

    auto addRow = [this](int count, const QString &name, const QColor &color) {
        auto *row = new QFrame;
        row->setObjectName("SumRow");
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(12, 6, 12, 6);
        h->setSpacing(12);
        auto *c = new QLabel(QString::number(count));
        c->setProperty("role", "sumCount");
        c->setStyleSheet(QString("color: %1;").arg(color.name()));
        c->setMinimumWidth(44);
        c->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        auto *n = new QLabel(name);
        n->setProperty("role", "sumName");
        n->setWordWrap(true);
        h->addWidget(c);
        h->addWidget(n, 1);
        summaryLayout->addWidget(row);
    };

    if (counts.isEmpty()) {
        auto *empty = new QLabel("Niente in coda");
        empty->setProperty("role", "empty");
        empty->setAlignment(Qt::AlignCenter);
        empty->setMinimumHeight(120);
        summaryLayout->addWidget(empty);
    } else {
        QList<QPair<int, QString>> sorted;
        for (auto it = counts.cbegin(); it != counts.cend(); ++it) sorted << qMakePair(it.value(), it.key());
        std::sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) {
            return a.first != b.first ? a.first > b.first : a.second < b.second;
        });
        for (const auto &pair : sorted) addRow(pair.first, pair.second, Model::areaColor(areaOf.value(pair.second)));
    }

    if (!meat.isEmpty()) {
        auto *section = new QLabel("CARNE DA METTERE SUL FUOCO");
        section->setProperty("role", "section");
        summaryLayout->addWidget(section);
        for (auto it = meat.cbegin(); it != meat.cend(); ++it) addRow(it.value(), it.key(), Theme::color("danger"));
    }
    summaryLayout->addStretch();
}

// ===========================================================================
// Copia locale: se la cucina viene riavviata senza rete mostra l'ultimo stato
// ===========================================================================
void KitchenWindow::saveCache() const {
    QJsonArray ordersArray;
    for (const auto &o : orders) ordersArray.append(Model::orderToJson(o));
    QJsonArray pending;
    for (const auto &op : pendingOps) pending.append(op);
    QJsonArray menuArray;
    for (const auto &p : menu) menuArray.append(Model::productToJson(p));
    const QJsonObject root{{"project", project}, {"session", session}, {"orders", ordersArray},
                           {"pending", pending}, {"menu", menuArray}};

    QSaveFile file(cachePath());
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        file.commit();
    }
}

void KitchenWindow::loadCache() {
    QFile file(cachePath());
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    project = root["project"].toString();
    session = root["session"].toString();
    for (const auto &v : root["orders"].toArray()) {
        const Order o = Model::orderFromJson(v.toObject());
        orders << o;
        knownNumbers.insert(o.number);
    }
    for (const auto &v : root["pending"].toArray()) pendingOps << v.toObject();
    for (const auto &v : root["menu"].toArray()) menu << Model::productFromJson(v.toObject());
    firstSnapshot = orders.isEmpty();
}

// ===========================================================================
// Dalla cucina si possono solo segnare i piatti esauriti (il menu lo gestisce la cassa)
// ===========================================================================
void KitchenWindow::openMenuDialog() {
    QDialog d(this);
    d.setWindowTitle("Menu");
    d.resize(820, 680);
    auto *v = new QVBoxLayout(&d);
    v->setContentsMargins(24, 22, 24, 22);
    v->setSpacing(12);

    auto *title = new QLabel("Piatti esauriti");
    title->setProperty("role", "h1");
    auto *sub = new QLabel("Quando un piatto finisce segnalo come esaurito: la cassa non potrà più venderlo finché "
                           "non torna disponibile. Il menu (piatti, prezzi, reparti) si modifica solo dalla cassa.");
    sub->setProperty("role", "muted");
    sub->setWordWrap(true);
    v->addWidget(title);
    v->addWidget(sub);

    // ---- elenco piatti ----
    auto *table = new QTableWidget(0, 4);
    table->setHorizontalHeaderLabels({"Reparto", "Piatto", "Prezzo", "Stato"});
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setDefaultSectionSize(48);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->setFocusPolicy(Qt::NoFocus);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    auto *h = table->horizontalHeader();
    h->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    h->setSectionResizeMode(1, QHeaderView::Stretch);
    h->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    h->setSectionResizeMode(3, QHeaderView::Fixed);
    table->setColumnWidth(3, 170);
    h->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    v->addWidget(table, 1);

    auto *offline = new QLabel("Non collegato alla cassa: gli esauriti si possono segnare solo con il collegamento attivo.");
    offline->setObjectName("ErrorText");
    offline->setWordWrap(true);
    v->addWidget(offline);

    auto *close = new QDialogButtonBox(QDialogButtonBox::Close);
    close->button(QDialogButtonBox::Close)->setText("Chiudi");
    connect(close, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    v->addWidget(close);

    auto areasInOrder = [this] {
        QStringList list;
        for (const auto &p : menu)
            if (!list.contains(p.area)) list << p.area;
        return list;
    };

    std::function<void()> refresh;
    refresh = [&, this] {
        const bool online = socket->state() == QAbstractSocket::ConnectedState;
        offline->setVisible(!online);

        // righe ordinate per reparto (ordine del menu), la postazione attuale per prima
        QList<Product> rows;
        QStringList order = areasInOrder();
        if (!station.isEmpty() && order.removeAll(station) > 0) order.prepend(station);
        for (const QString &a : order)
            for (const auto &p : menu)
                if (p.area == a) rows << p;

        table->setRowCount(rows.size());
        for (int r = 0; r < rows.size(); ++r) {
            const Product p = rows[r];
            auto *areaItem = new QTableWidgetItem(p.area);
            areaItem->setForeground(Model::areaColor(p.area));
            QFont bold = areaItem->font();
            bold.setBold(true);
            areaItem->setFont(bold);
            table->setItem(r, 0, areaItem);
            auto *nameItem = new QTableWidgetItem(p.name);
            if (!p.available) {
                QFont f = nameItem->font();
                f.setStrikeOut(true);
                nameItem->setFont(f);
                nameItem->setForeground(Theme::color("text3"));
            }
            table->setItem(r, 1, nameItem);
            table->setItem(r, 2, new QTableWidgetItem(Model::euro(p.price)));

            auto *toggle = new QPushButton(p.available ? "Disponibile" : "ESAURITO");
            toggle->setProperty("variant", p.available ? "ghost" : "danger");
            toggle->setToolTip(p.available ? "Tocca quando il piatto finisce" : "Tocca quando torna disponibile");
            toggle->setCursor(Qt::PointingHandCursor);
            toggle->setEnabled(online);
            connect(toggle, &QPushButton::clicked, &d, [&, this, p] {
                send({{"type", "setAvailable"}, {"name", p.name}, {"area", p.area}, {"available", !p.available}});
                for (auto &m : menu)
                    if (m.name == p.name && m.area == p.area) m.available = !p.available;
                QTimer::singleShot(0, &d, [&] { refresh(); });   // il bottone non va distrutto mentre è premuto
            });
            auto *cell = new QWidget;
            auto *cl = new QHBoxLayout(cell);
            cl->setContentsMargins(6, 4, 6, 4);
            cl->addWidget(toggle);
            table->setCellWidget(r, 3, cell);
        }
    };

    connect(this, &KitchenWindow::menuUpdated, &d, [&] { refresh(); });

    refresh();
    d.exec();
}
