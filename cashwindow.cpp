#include "cashwindow.h"
#include "archivedialog.h"
#include "crypto.h"
#include "menueditordialog.h"
#ifdef SAGRA_CAMERA
#include "qrdecoder.h"
#endif
#include "qrorder.h"
#include "theme.h"
#include "uiwidgets.h"

#include <QAbstractItemView>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QElapsedTimer>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QFormLayout>
#include <QPixmap>
#ifdef SAGRA_CAMERA
#include <QCamera>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QPermissions>
#include <QVideoFrame>
#include <QVideoSink>
#endif
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkInterface>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QMarginsF>
#include <QPageLayout>
#include <QPageSize>
#include <QPointer>
#include <QPrinter>
#include <QPushButton>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScrollArea>
#include <QSet>
#include <QStandardPaths>
#include <QSettings>
#include <cmath>
#include <QSignalBlocker>
#include <QShortcut>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTableWidget>
#include <QTextDocument>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace {

bool writeJson(const QString &path, const QJsonDocument &doc) {
    // Scrittura sicura (file temporaneo + sostituzione) e cifrata con la chiave dell'account
    return DataStore::write(path, doc.toJson(QJsonDocument::Indented));
}

// Impostazioni legate all'archivio, salvate nella cartella nascosta .data/impostazioni.json.
// Se una voce non c'è ancora, si usa il vecchio valore salvato nelle preferenze del PC.
class ArchiveSettings {
public:
    explicit ArchiveSettings(const QString &dataDir)
        : m_path(dataDir.isEmpty() ? QString() : dataDir + "/impostazioni.json") {
        if (!m_path.isEmpty()) m_obj = QJsonDocument::fromJson(DataStore::read(m_path)).object();
    }
    QVariant value(const QString &key, const QVariant &def = QVariant()) const {
        if (m_obj.contains(key)) return m_obj.value(key).toVariant();
        return QSettings(AppInfo::Org, AppInfo::App).value(key, def);
    }
    void setValue(const QString &key, const QVariant &v) { m_obj[key] = QJsonValue::fromVariant(v); }
    void sync() {
        if (!m_path.isEmpty()) writeJson(m_path, QJsonDocument(m_obj));
    }

private:
    QString m_path;
    QJsonObject m_obj;
};

QTableWidgetItem *makeItem(const QString &text) {
    auto *item = new QTableWidgetItem(text);
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
    return item;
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
CashWindow::CashWindow(const Session &session, QWidget *parent)
    : QMainWindow(parent), m_isAdmin(true), m_session(session) {
    setWindowTitle(QString("Sagra Ordini — Cassa · %1").arg(m_session.displayName));

    resize(1280, 800);

    buildUi();
    const bool newCode = loadKitchenCode();
    startNetwork();
    if (newCode) QTimer::singleShot(600, this, &CashWindow::openKitchenCode);   // la prima volta lo mostriamo

    // Ogni account ha la sua cartella dentro la cartella archivi
    const QString base = ArchiveDialog::getBasePath(this);
    ArchiveDialog::setAccountFolder(m_session.folderName());
    baseArchivePath = ArchiveDialog::archivesRoot();
    migrateLegacyArchives(base);
    openArchiveDialog();
}

// I collegamenti si chiudono prima di distruggere la finestra: il segnale "disconnected"
// userebbe altrimenti elenchi e scritte già cancellati (crash uscendo con una cucina collegata)
CashWindow::~CashWindow() {
    server.close();
    for (auto *socket : server.findChildren<QTcpSocket *>()) {
        socket->disconnect(this);
        socket->abort();
    }
}

void CashWindow::buildUi() {
    auto *central = new QWidget;
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    root->addWidget(buildTopBar());

    pages = new QStackedWidget;
    pages->addWidget(buildCashPage());
    pages->addWidget(buildOrdersPage());
    root->addWidget(pages, 1);
    setCentralWidget(central);

    statusMsg = new QLabel;
    statusMsg->setTextFormat(Qt::PlainText);   // mostra testi arrivati da fuori (QR dei clienti, rete): mai HTML
    statusBar()->addWidget(statusMsg, 1);
    auto *ipLabel = new QLabel(QString("IP cassa: %1").arg(localAddresses().join("  ·  ")));
    ipLabel->setToolTip("Indirizzo da inserire in cucina se non trova la cassa da sola");
    statusBar()->addPermanentWidget(ipLabel);
    statusBar()->setSizeGripEnabled(false);

    statusTimer.setSingleShot(true);
    connect(&statusTimer, &QTimer::timeout, this, [this] {
        statusMsg->clear();
        statusMsg->setProperty("important", false);
        statusMsg->setProperty("warning", false);
        Theme::repolish(statusMsg);
    });

    // Scorciatoie da tastiera
    auto *confirmShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return), this);
    connect(confirmShortcut, &QShortcut::activated, this, &CashWindow::confirm);
    auto *scanShortcut = new QShortcut(QKeySequence(Qt::Key_F2), this);
    connect(scanShortcut, &QShortcut::activated, this, &CashWindow::openScanOrder);
}

QWidget *CashWindow::buildTopBar() {
    auto *bar = new QFrame;
    bar->setObjectName("TopBar");
    auto *l = new QHBoxLayout(bar);
    l->setContentsMargins(18, 10, 12, 10);
    l->setSpacing(10);

    auto *title = new QLabel("Sagra Ordini");
    title->setObjectName("AppTitle");
    l->addWidget(title);

    auto *accountLabel = new QLabel(m_session.displayName);
    accountLabel->setTextFormat(Qt::PlainText);
    accountLabel->setObjectName("TopPill");
    accountLabel->setToolTip("Profilo aperto su questo computer");
    l->addWidget(accountLabel);
    archiveLabel = new QLabel("Nessun archivio");
    archiveLabel->setTextFormat(Qt::PlainText);
    archiveLabel->setObjectName("TopPill");
    l->addWidget(archiveLabel);
    l->addSpacing(18);

    tabCassa = new QPushButton("Cassa");
    tabOrdini = new QPushButton("Ordini");
    auto *group = new QButtonGroup(this);
    group->setExclusive(true);
    int id = 0;
    for (auto *b : {tabCassa, tabOrdini}) {
        b->setProperty("variant", "seg");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        group->addButton(b, id++);
        l->addWidget(b);
    }
    tabCassa->setChecked(true);
    connect(group, &QButtonGroup::idClicked, this, &CashWindow::showPage);

    l->addStretch();

    kitchenPill = new QLabel;
    kitchenPill->setObjectName("StatusPill");
    l->addWidget(kitchenPill);

    auto *menuBtn = new QToolButton;
    menuBtn->setObjectName("MenuButton");
    menuBtn->setText("☰  Menu");
    menuBtn->setPopupMode(QToolButton::InstantPopup);
    menuBtn->setCursor(Qt::PointingHandCursor);
    auto *m = new QMenu(menuBtn);
    auto addItem = [this, m](const QString &text, void (CashWindow::*method)()) {
        QAction *action = m->addAction(text);
        connect(action, &QAction::triggered, this, [this, method] { (this->*method)(); });
    };
    auto *editAct = m->addAction(QString::fromUtf8("✎  Modifica menu (piatti e reparti)"));
    connect(editAct, &QAction::triggered, this, [this] {
        showPage(0);
        tabCassa->setChecked(true);
        setEditMode(true);
    });
    m->addSeparator();
    addItem("Cambia archivio…", &CashWindow::openArchiveDialog);
    addItem("Modifica menu in tabella (avanzato)…", &CashWindow::openMenuEditor);
    addItem("Intestazione scontrino…", &CashWindow::openPrintSettings);
    addItem("Storico giornate…", &CashWindow::openHistory);
    addItem("Collegamento cucine…", &CashWindow::showConnectionInfo);
    addItem("Codice cucina…", &CashWindow::openKitchenCode);
    addItem("QR per i clienti (ordine dal telefono)…", &CashWindow::openCustomerQr);
    addItem("Leggi QR del cliente…", &CashWindow::openScanOrder);
    // Aspetto: tema professionale o caldo
    auto *looks = m->addMenu("Aspetto");
    auto *proAct = looks->addAction("Professionale");
    auto *warmAct = looks->addAction("Sagra (colori caldi)");
    auto *looksGroup = new QActionGroup(looks);
    for (auto *a : {proAct, warmAct}) {
        a->setCheckable(true);
        looksGroup->addAction(a);
    }
    (Theme::variant() == Theme::Variant::Warm ? warmAct : proAct)->setChecked(true);
    connect(proAct, &QAction::triggered, this, [this] { changeTheme(true); });
    connect(warmAct, &QAction::triggered, this, [this] { changeTheme(false); });
    m->addSeparator();
    addItem("Chiudi cassa (fine giornata)…", &CashWindow::closeCash);
    m->addSeparator();
#ifdef SAGRA_SIM
    addItem("Prova di carico: simula 2 giorni di sagra…", &CashWindow::runSimulation);
    m->addSeparator();
#endif
    addItem("Esci (cambia utente)", &CashWindow::logout);
    menuBtn->setMenu(m);
    l->addWidget(menuBtn);

    return bar;
}

QWidget *CashWindow::buildCashPage() {
    auto *page = new QWidget;
    auto *l = new QHBoxLayout(page);
    l->setContentsMargins(18, 16, 18, 16);
    l->setSpacing(18);

    // ---- sinistra: categorie + piatti ----
    auto *left = new QVBoxLayout;
    left->setSpacing(14);

    auto *areaRow = new QHBoxLayout;
    areaRow->setSpacing(10);
    auto *areaBar = new QWidget;
    areaBarLayout = new QHBoxLayout(areaBar);
    areaBarLayout->setContentsMargins(0, 0, 0, 0);
    areaBarLayout->setSpacing(8);
    areaGroup = new QButtonGroup(this);
    areaGroup->setExclusive(true);
    areaRow->addWidget(areaBar, 1);
    left->addLayout(areaRow);

    // Barra della modalità modifica
    editBar = new QFrame;
    editBar->setObjectName("Card");
    auto *eb = new QHBoxLayout(editBar);
    eb->setContentsMargins(14, 10, 10, 10);
    eb->setSpacing(8);
    editAreaLabel = new QLabel;
    editAreaLabel->setWordWrap(true);
    eb->addWidget(editAreaLabel, 1);
    auto addEditButton = [this, eb](const QString &text, const QString &tip, auto slot, const char *variant = nullptr) {
        auto *b = new QPushButton(text);
        b->setToolTip(tip);
        b->setCursor(Qt::PointingHandCursor);
        if (variant) b->setProperty("variant", variant);
        connect(b, &QPushButton::clicked, this, slot);
        eb->addWidget(b);
        return b;
    };
    addEditButton(QString::fromUtf8("◀"), "Sposta il reparto a sinistra", [this] { moveCurrentArea(-1); });
    addEditButton(QString::fromUtf8("▶"), "Sposta il reparto a destra", [this] { moveCurrentArea(+1); });
    addEditButton("Rinomina reparto", "Cambia il nome del reparto selezionato", [this] { renameCurrentArea(); });
    addEditButton("Elimina reparto", "Elimina il reparto e tutti i suoi piatti", [this] { deleteCurrentArea(); }, "danger");
    eb->addSpacing(10);
    editBtn = addEditButton(QString::fromUtf8("✓  Fine modifica"), "Torna alla vendita", [this] { setEditMode(false); },
                            "primary");
    editBar->hide();
    left->addWidget(editBar);

    productsScroll = new QScrollArea;
    productsScroll->setWidgetResizable(true);
    productsScroll->setFrameShape(QFrame::NoFrame);
    productsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    productsHost = new DropHost;
    productsHost->setObjectName("ScrollHost");
    productsHost->onDrop = [this](int from, const QPoint &pos) {
        // rimandato: la tessera trascinata è ancora "viva" dentro il trascinamento
        QTimer::singleShot(0, this, [this, from, pos] { dropTile(from, pos); });
    };
    grid = new QGridLayout(productsHost);
    grid->setContentsMargins(0, 0, 8, 0);
    grid->setSpacing(12);
    grid->setAlignment(Qt::AlignTop);
    productsScroll->setWidget(productsHost);
    productsScroll->installEventFilter(this);
    left->addWidget(productsScroll, 1);

    l->addLayout(left, 1);

    // ---- destra: ordine corrente ----
    cartCard = new QFrame;
    cartCard->setObjectName("Card");
    cartCard->setFixedWidth(410);
    auto *c = new QVBoxLayout(cartCard);
    c->setContentsMargins(18, 18, 18, 18);
    c->setSpacing(12);

    auto *head = new QHBoxLayout;
    cartTitle = new QLabel;
    cartTitle->setProperty("role", "h1");
    cartCount = new QLabel;
    cartCount->setProperty("role", "muted");
    head->addWidget(cartTitle);
    head->addStretch();
    head->addWidget(cartCount);
    c->addLayout(head);

    auto *cartScroll = new QScrollArea;
    cartScroll->setWidgetResizable(true);
    cartScroll->setFrameShape(QFrame::NoFrame);
    cartScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *cartHost = new QWidget;
    cartHost->setObjectName("ScrollHost");
    cartLayout = new QVBoxLayout(cartHost);
    cartLayout->setContentsMargins(0, 0, 4, 0);
    cartLayout->setSpacing(6);
    cartLayout->addStretch();
    cartScroll->setWidget(cartHost);
    c->addWidget(cartScroll, 1);

    noteEdit = new QLineEdit;
    noteEdit->setPlaceholderText("Nota o n° tavolo (facoltativo)");
    noteEdit->setClearButtonEnabled(true);
    connect(noteEdit, &QLineEdit::textChanged, this, [this] {
        clearBtn->setEnabled(!cart.isEmpty() || !noteEdit->text().isEmpty());
    });
    c->addWidget(noteEdit);

    auto *scanBtn = new QPushButton(QString::fromUtf8("📷  Leggi QR del cliente  (F2)"));
    scanBtn->setProperty("variant", "ghost");
    scanBtn->setCursor(Qt::PointingHandCursor);
    scanBtn->setToolTip("Passa sul lettore il QR che il cliente ha sul telefono: l'ordine si compila da solo");
    connect(scanBtn, &QPushButton::clicked, this, &CashWindow::openScanOrder);
    c->addWidget(scanBtn);

    // Sconto personalizzato: si imposta quanto, si spunta e viene applicato all'ordine
    auto *discountRow = new QHBoxLayout;
    discountRow->setSpacing(8);
    discountCheck = new QCheckBox("Sconto");
    discountCheck->setCursor(Qt::PointingHandCursor);
    discountCheck->setToolTip("Spunta per applicare lo sconto a questo ordine");
    discountValue = new QDoubleSpinBox;
    discountValue->setDecimals(2);
    discountValue->setMinimumWidth(90);
    discountUnit = new QComboBox;
    discountUnit->addItem("%", "pct");
    discountUnit->addItem(QString::fromUtf8("€"), "eur");
    {
        QSettings pc(AppInfo::Org, AppInfo::App);   // si ricorda l'ultimo sconto usato
        discountUnit->setCurrentIndex(pc.value("discount/unit", "pct").toString() == "eur" ? 1 : 0);
    }
    auto applyUnitRange = [this] {
        const bool pct = discountUnit->currentData().toString() == "pct";
        discountValue->setRange(0.0, pct ? 100.0 : 9999.0);
        discountValue->setSingleStep(pct ? 5.0 : 1.0);
        discountValue->setSuffix(pct ? " %" : QString::fromUtf8(" €"));
    };
    applyUnitRange();
    discountValue->setValue(QSettings(AppInfo::Org, AppInfo::App).value("discount/value", 10.0).toDouble());
    discountRow->addWidget(discountCheck);
    discountRow->addStretch();
    discountRow->addWidget(discountValue);
    discountRow->addWidget(discountUnit);
    c->addLayout(discountRow);
    discountInfo = new QLabel;
    discountInfo->setProperty("role", "muted");
    discountInfo->setAlignment(Qt::AlignRight);
    discountInfo->hide();
    c->addWidget(discountInfo);
    connect(discountUnit, &QComboBox::currentIndexChanged, this, [this, applyUnitRange] {
        applyUnitRange();
        QSettings(AppInfo::Org, AppInfo::App).setValue("discount/unit", discountUnit->currentData().toString());
        updateCart();
    });
    connect(discountValue, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        QSettings(AppInfo::Org, AppInfo::App).setValue("discount/value", v);
        if (v > 0 && !discountCheck->isChecked()) discountCheck->setChecked(true);   // cambiare il valore lo attiva
        else updateCart();
    });
    connect(discountCheck, &QCheckBox::toggled, this, [this] { updateCart(); });

    auto *totalRow = new QHBoxLayout;
    auto *totalCaption = new QLabel("Totale");
    totalCaption->setProperty("role", "h2");
    totalLabel = new QLabel;
    totalLabel->setProperty("role", "total");
    totalRow->addWidget(totalCaption);
    totalRow->addStretch();
    totalRow->addWidget(totalLabel);
    c->addLayout(totalRow);

    auto *btnRow = new QHBoxLayout;
    btnRow->setSpacing(10);
    clearBtn = new QPushButton("Svuota");
    clearBtn->setProperty("variant", "ghost");
    clearBtn->setMinimumHeight(64);
    clearBtn->setCursor(Qt::PointingHandCursor);
    confirmBtn = new QPushButton("Conferma e stampa");
    confirmBtn->setProperty("variant", "success");
    confirmBtn->setMinimumHeight(64);
    confirmBtn->setCursor(Qt::PointingHandCursor);
    confirmBtn->setToolTip("Invia l'ordine in cucina e crea il PDF dello scontrino (Ctrl+Invio)");
    btnRow->addWidget(clearBtn);
    btnRow->addWidget(confirmBtn, 1);
    c->addLayout(btnRow);

    connect(clearBtn, &QPushButton::clicked, this, &CashWindow::clearCart);
    connect(confirmBtn, &QPushButton::clicked, this, &CashWindow::confirm);

    l->addWidget(cartCard);
    return page;
}

QWidget *CashWindow::buildOrdersPage() {
    auto *page = new QWidget;
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(18, 16, 18, 16);
    l->setSpacing(12);

    auto *head = new QHBoxLayout;
    head->setSpacing(8);
    auto *title = new QLabel("Ordini");
    title->setProperty("role", "h1");
    head->addWidget(title);
    head->addSpacing(14);

    auto *filterActive = new QPushButton("In corso");
    auto *filterAll = new QPushButton("Tutti");
    auto *filters = new QButtonGroup(this);
    int id = 0;
    for (auto *b : {filterActive, filterAll}) {
        b->setProperty("variant", "chip");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        filters->addButton(b, id++);
        head->addWidget(b);
    }
    filterActive->setChecked(true);
    connect(filters, &QButtonGroup::idClicked, this, [this](int which) {
        showAllOrders = (which == 1);
        refreshOrdersTable();
    });
    head->addStretch();

    reprintBtn = new QPushButton("Ristampa scontrino");
    deliverBtn = new QPushButton("Segna consegnato");
    deliverBtn->setProperty("variant", "primary");
    cancelBtn = new QPushButton("Annulla ordine");
    cancelBtn->setProperty("variant", "danger");
    for (auto *b : {reprintBtn, cancelBtn, deliverBtn}) {
        b->setCursor(Qt::PointingHandCursor);
        b->setMinimumHeight(42);
        head->addWidget(b);
    }
    connect(reprintBtn, &QPushButton::clicked, this, &CashWindow::reprintSelected);
    connect(deliverBtn, &QPushButton::clicked, this, &CashWindow::toggleDelivered);
    connect(cancelBtn, &QPushButton::clicked, this, &CashWindow::cancelSelected);
    l->addLayout(head);

    ordersTable = new QTableWidget(0, 7);
    ordersTable->setHorizontalHeaderLabels({"N°", "Ora", "Nota / tavolo", "Piatti", "Totale", "Avanzamento cucina", "Stato"});
    ordersTable->verticalHeader()->setVisible(false);
    ordersTable->verticalHeader()->setDefaultSectionSize(54);
    ordersTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    ordersTable->setSelectionMode(QAbstractItemView::SingleSelection);
    ordersTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ordersTable->setAlternatingRowColors(true);
    ordersTable->setShowGrid(false);
    ordersTable->setWordWrap(true);
    ordersTable->setFocusPolicy(Qt::NoFocus);
    auto *h = ordersTable->horizontalHeader();
    h->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    h->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    h->setSectionResizeMode(2, QHeaderView::Interactive);
    h->setSectionResizeMode(3, QHeaderView::Stretch);
    h->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    h->setSectionResizeMode(5, QHeaderView::Interactive);
    h->setSectionResizeMode(6, QHeaderView::ResizeToContents);
    ordersTable->setColumnWidth(2, 170);
    ordersTable->setColumnWidth(5, 260);
    h->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    connect(ordersTable, &QTableWidget::itemSelectionChanged, this, &CashWindow::updateOrderButtons);
    l->addWidget(ordersTable, 1);

    auto *hint = new QLabel("Lo stato si aggiorna da solo appena la cucina spunta i piatti. "
                            "Quando un ordine è pronto compare un avviso in basso.");
    hint->setProperty("role", "muted");
    l->addWidget(hint);

    return page;
}

void CashWindow::showPage(int index) {
    pages->setCurrentIndex(index);
    if (index == 1) refreshOrdersTable();
}

bool CashWindow::eventFilter(QObject *obj, QEvent *event) {
    if (obj == productsScroll && event->type() == QEvent::Resize) {
        if (columnsForWidth() != gridColumns)
            QTimer::singleShot(0, this, [this] { rebuildProducts(); });
    }
    return QMainWindow::eventFilter(obj, event);
}

// ===========================================================================
// Cassa: piatti e ordine corrente
// ===========================================================================
QStringList CashWindow::areasInMenuOrder() const {
    QStringList areas;
    for (const auto &p : menu)
        if (!areas.contains(p.area)) areas << p.area;
    return areas;
}

void CashWindow::rebuildAreaBar() {
    for (auto *b : areaGroup->buttons()) areaGroup->removeButton(b);
    clearLayout(areaBarLayout);

    const QStringList areas = areasInMenuOrder();
    if (!areas.contains(currentArea)) currentArea = areas.value(0);

    for (const QString &area : areas) {
        auto *b = new QPushButton(area);
        b->setProperty("variant", "area");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setMinimumHeight(48);
        const QString color = Model::areaColor(area).name();
        b->setStyleSheet(QString("QPushButton:checked { background: %1; border-color: %1; color: white; }"
                                 "QPushButton { border-left: 6px solid %1; }").arg(color));
        b->setChecked(area == currentArea);
        connect(b, &QPushButton::clicked, this, [this, area] {
            currentArea = area;
            rebuildProducts();
        });
        areaGroup->addButton(b);
        areaBarLayout->addWidget(b);
    }
    if (editMode) {
        auto *add = new QPushButton("+  Nuovo reparto");
        add->setProperty("variant", "ghost");
        add->setMinimumHeight(48);
        add->setCursor(Qt::PointingHandCursor);
        add->setToolTip("Crea un reparto (es. Dolci) inserendo il suo primo piatto");
        connect(add, &QPushButton::clicked, this, &CashWindow::newArea);
        areaBarLayout->addWidget(add);
    }
    areaBarLayout->addStretch();
    updateEditBar();
}

int CashWindow::columnsForWidth() const {
    const int width = productsScroll ? productsScroll->width() - 20 : 800;
    return qBound(2, width / 190, 6);
}

void CashWindow::rebuildProducts() {
    tiles.clear();
    clearLayout(grid);
    for (int c = 0; c < 6; ++c) grid->setColumnStretch(c, 0);

    gridColumns = columnsForWidth();

    if (menu.isEmpty() && !editMode) {
        // Archivio nuovo: invito chiaro a creare il menu
        auto *box = new QWidget;
        auto *v = new QVBoxLayout(box);
        v->setContentsMargins(0, 60, 0, 0);
        v->setSpacing(14);
        auto *empty = new QLabel("Questo archivio non ha ancora un menu");
        empty->setProperty("role", "emptyBig");
        empty->setAlignment(Qt::AlignCenter);
        auto *sub = new QLabel("Crea i reparti (Griglia, Cucina, Bar…) e inserisci per ognuno i piatti con il prezzo.");
        sub->setProperty("role", "muted");
        sub->setAlignment(Qt::AlignCenter);
        auto *start = new QPushButton(QString::fromUtf8("✎  Crea il menu"));
        start->setProperty("variant", "primary");
        start->setMinimumHeight(48);
        start->setMinimumWidth(220);
        start->setCursor(Qt::PointingHandCursor);
        connect(start, &QPushButton::clicked, this, [this] { setEditMode(true); });
        v->addWidget(empty);
        v->addWidget(sub);
        v->addWidget(start, 0, Qt::AlignHCenter);
        grid->addWidget(box, 0, 0, 1, gridColumns);
        return;
    }

    int index = 0;
    for (int i = 0; i < menu.size(); ++i) {
        const Product &p = menu[i];
        if (p.area != currentArea) continue;
        auto *tile = new ProductTile(p);
        if (editMode) {
            tile->setEditMode(true, index);
            connect(tile, &QAbstractButton::clicked, this, [this, i] { editProduct(i); });
        } else {
            connect(tile, &QAbstractButton::clicked, this, [this, p] { addToCart(p); });
        }
        grid->addWidget(tile, index / gridColumns, index % gridColumns);
        tiles << tile;
        ++index;
    }
    if (editMode) {
        auto *add = new AddTile(currentArea.isEmpty() ? QString("Aggiungi piatto")
                                                      : QString("Aggiungi in %1").arg(currentArea));
        connect(add, &QAbstractButton::clicked, this, [this] { addProductInArea(currentArea); });
        grid->addWidget(add, index / gridColumns, index % gridColumns);
        ++index;
    }
    for (int c = 0; c < gridColumns; ++c) grid->setColumnStretch(c, 1);
    updateTileCounts();
}

void CashWindow::updateTileCounts() {
    for (auto *tile : tiles) {
        int count = 0;
        for (const auto &l : cart)
            if (l.name == tile->product().name && l.area == tile->product().area) count += l.qty;
        tile->setCount(count);
    }
}

void CashWindow::addToCart(const Product &p, int qty) {
    for (auto &l : cart) {
        if (l.name == p.name && l.area == p.area && qFuzzyCompare(l.price + 1.0, p.price + 1.0)) {
            l.qty += qty;
            updateCart();
            return;
        }
    }
    cart.append(Model::lineFromProduct(p, qty));
    updateCart();
}

void CashWindow::changeQty(int index, int delta) {
    if (index < 0 || index >= cart.size()) return;
    cart[index].qty += delta;
    if (cart[index].qty <= 0) cart.removeAt(index);
    updateCart();
}

void CashWindow::clearCart() {
    cart.clear();
    noteEdit->clear();
    resetDiscount();
    updateCart();
}

// Sconto in euro dell'ordine in corso (0 se non spuntato). Non supera mai il subtotale.
double CashWindow::cartDiscount(double subtotal, QString *label) const {
    if (!discountCheck || !discountCheck->isChecked() || subtotal <= 0) return 0.0;
    const double v = discountValue->value();
    if (v <= 0) return 0.0;
    const bool pct = discountUnit->currentData().toString() == "pct";
    double d = pct ? subtotal * v / 100.0 : v;
    d = qMin(subtotal, std::round(d * 100.0) / 100.0);
    if (label) *label = pct ? QString("Sconto %1%").arg(QLocale(QLocale::Italian).toString(v, 'g', 4))
                            : QString("Sconto %1").arg(Model::euro(v));
    return d;
}

// Dopo ogni ordine lo sconto si toglie: va rispuntato di proposito (il valore resta impostato)
void CashWindow::resetDiscount() {
    if (!discountCheck) return;
    const QSignalBlocker block(discountCheck);
    discountCheck->setChecked(false);
}

void CashWindow::updateCart() {
    // Rimuove tutte le righe tranne lo "stretch" finale
    while (cartLayout->count() > 1) {
        QLayoutItem *item = cartLayout->takeAt(0);
        if (QWidget *w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }

    cartTitle->setText(QString("Ordine n° %1").arg(nextNumber));

    if (cart.isEmpty()) {
        auto *empty = new QLabel("Tocca un piatto a sinistra\nper aggiungerlo all'ordine");
        empty->setProperty("role", "empty");
        empty->setAlignment(Qt::AlignCenter);
        empty->setMinimumHeight(180);
        cartLayout->insertWidget(0, empty);
    }

    double sum = 0.0;
    int items = 0;
    for (int i = 0; i < cart.size(); ++i) {
        const auto &line = cart[i];
        sum += line.total();
        items += line.qty;

        auto *row = new QFrame;
        row->setObjectName("CartRow");
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(10, 6, 10, 6);
        h->setSpacing(8);

        auto *dot = new QLabel;
        dot->setFixedSize(10, 10);
        dot->setStyleSheet(QString("background: %1; border-radius: 5px;").arg(Model::areaColor(line.area).name()));
        auto *name = new QLabel(line.name);
        name->setTextFormat(Qt::PlainText);
        name->setProperty("role", "cartName");
        name->setWordWrap(true);
        auto *minus = new QPushButton("−");
        minus->setProperty("variant", "round");
        minus->setCursor(Qt::PointingHandCursor);
        auto *qty = new QLabel(QString::number(line.qty));
        qty->setProperty("role", "qty");
        qty->setAlignment(Qt::AlignCenter);
        qty->setMinimumWidth(28);
        auto *plus = new QPushButton("+");
        plus->setProperty("variant", "round");
        plus->setCursor(Qt::PointingHandCursor);
        auto *price = new QLabel(Model::euro(line.total()));
        price->setProperty("role", "linePrice");
        price->setMinimumWidth(80);
        price->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

        h->addWidget(dot);
        h->addWidget(name, 1);
        h->addWidget(minus);
        h->addWidget(qty);
        h->addWidget(plus);
        h->addWidget(price);

        connect(minus, &QPushButton::clicked, this, [this, i] { changeQty(i, -1); });
        connect(plus, &QPushButton::clicked, this, [this, i] { changeQty(i, +1); });

        cartLayout->insertWidget(i, row);
    }

    cartCount->setText(items == 1 ? QString("1 articolo") : QString("%1 articoli").arg(items));
    QString label;
    const double discount = cartDiscount(sum, &label);
    if (discount > 0) {
        discountInfo->setText(QString::fromUtf8("Subtotale %1  ·  %2  −%3")
                                  .arg(Model::euro(sum), label, Model::euro(discount)));
        discountInfo->show();
    } else {
        discountInfo->hide();
    }
    totalLabel->setText(Model::euro(qMax(0.0, sum - discount)));
    confirmBtn->setEnabled(!cart.isEmpty());
    clearBtn->setEnabled(!cart.isEmpty() || !noteEdit->text().isEmpty());
    updateTileCounts();
}

void CashWindow::confirm() {
    if (cart.isEmpty() || currentProject.isEmpty()) return;

    Order o;
    o.number = nextNumber++;
    o.lines = cart;
    o.note = noteEdit->text().trimmed();
    o.created = QDateTime::currentDateTime();
    o.discount = cartDiscount(o.subtotal(), &o.discountLabel);
    if (o.discount <= 0) o.discountLabel.clear();
    orders.append(o);

    // Prima salva e invia in cucina, poi crea il PDF: la cucina riceve subito l'ordine.
    saveOrders();
    broadcast();

    cart.clear();
    noteEdit->clear();
    resetDiscount();
    updateCart();
    refreshOrdersTable();

    if (kitchens.isEmpty()) {
        showMessage(QString("Ordine n° %1 salvato — ATTENZIONE: nessuno schermo cucina collegato, "
                            "lo riceverà appena si collega.").arg(o.number), "warning");
    } else {
        showMessage(QString("✓  Ordine n° %1 inviato in cucina — %2").arg(o.number).arg(Model::euro(o.total())),
                    "important");
    }

    printReceipt(o);
}

// ===========================================================================
// Pagina ordini
// ===========================================================================
Order *CashWindow::findOrder(int number) {
    for (auto &o : orders)
        if (o.number == number) return &o;
    return nullptr;
}

int CashWindow::selectedOrderNumber() const {
    const auto rows = ordersTable->selectionModel()->selectedRows();
    if (rows.isEmpty()) return -1;
    const auto *item = ordersTable->item(rows.first().row(), 0);
    return item ? item->data(Qt::UserRole).toInt() : -1;
}

void CashWindow::refreshOrdersTable() {
    const int keep = selectedOrderNumber();

    QList<const Order *> list;
    int active = 0;
    for (const auto &o : orders) {
        if (o.isOpen()) ++active;
        if (showAllOrders || o.isOpen()) list << &o;
    }
    std::sort(list.begin(), list.end(), [](const Order *a, const Order *b) { return a->number > b->number; });

    tabOrdini->setText(active ? QString("Ordini  ·  %1").arg(active) : QString("Ordini"));

    ordersTable->setRowCount(list.size());
    int reselect = -1;
    for (int row = 0; row < list.size(); ++row) {
        const Order &o = *list[row];

        auto *num = makeItem(QString::number(o.number));
        num->setData(Qt::UserRole, o.number);
        QFont big = num->font();
        big.setPixelSize(19);
        big.setBold(true);
        num->setFont(big);
        ordersTable->setItem(row, 0, num);

        ordersTable->setItem(row, 1, makeItem(o.created.isValid() ? o.created.toString("HH:mm") : QString("—")));
        ordersTable->setItem(row, 2, makeItem(o.note));
        ordersTable->setItem(row, 3, makeItem(Model::lineSummary(o)));

        auto *total = makeItem(Model::euro(o.total()));
        total->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        ordersTable->setItem(row, 4, total);

        QStringList progress;
        for (const QString &area : o.areas()) {
            int tot = 0, done = 0;
            for (const auto &l : o.lines) {
                if (l.area != area) continue;
                tot += l.qty;
                done += qMin(l.done, l.qty);
            }
            progress << (done >= tot ? QString("%1 ✓").arg(area) : QString("%1 %2/%3").arg(area).arg(done).arg(tot));
        }
        ordersTable->setItem(row, 5, makeItem(progress.join("   ")));

        auto *status = makeItem(Model::statusText(o));
        status->setForeground(Model::statusColor(o));
        QFont bold = status->font();
        bold.setBold(true);
        status->setFont(bold);
        ordersTable->setItem(row, 6, status);

        if (!o.isOpen()) {
            for (int c = 0; c < 6; ++c) {
                auto *it = ordersTable->item(row, c);
                it->setForeground(Theme::color("text3"));
                if (o.state == "cancelled") {
                    QFont f = it->font();
                    f.setStrikeOut(true);
                    it->setFont(f);
                }
            }
        }
        if (o.number == keep) reselect = row;
    }

    if (reselect >= 0) ordersTable->selectRow(reselect);
    else ordersTable->clearSelection();
    updateOrderButtons();
}

void CashWindow::updateOrderButtons() {
    const Order *o = nullptr;
    const int n = selectedOrderNumber();
    for (const auto &order : orders)
        if (order.number == n) o = &order;

    reprintBtn->setEnabled(o != nullptr);
    cancelBtn->setEnabled(o && o->isOpen());
    deliverBtn->setEnabled(o != nullptr);
    deliverBtn->setText(o && !o->isOpen() ? "Rimetti in corso" : "Segna consegnato");
}

void CashWindow::toggleDelivered() {
    Order *o = findOrder(selectedOrderNumber());
    if (!o) return;
    o->state = o->isOpen() ? "delivered" : "open";
    ordersChanged();
}

void CashWindow::cancelSelected() {
    Order *o = findOrder(selectedOrderNumber());
    if (!o || !o->isOpen()) return;
    const auto answer = QMessageBox::question(
        this, "Annulla ordine",
        QString("Vuoi annullare l'ordine n° %1 (%2)?\n\n"
                "Sparirà dagli schermi della cucina e non verrà conteggiato nella chiusura cassa.")
            .arg(o->number).arg(Model::euro(o->total())),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) return;
    o->state = "cancelled";
    ordersChanged();
    showMessage(QString("Ordine n° %1 annullato").arg(o->number), "warning");
}

void CashWindow::reprintSelected() {
    const Order *o = findOrder(selectedOrderNumber());
    if (!o) return;
    printReceipt(*o);
}

void CashWindow::ordersChanged() {
    saveOrders();
    broadcast();
    refreshOrdersTable();
}

// ===========================================================================
// Stampa
// ===========================================================================
QString CashWindow::receiptHtml(const Order &o) const {
    ArchiveSettings s(getHiddenDataPath());
    const QString header = s.value("print/header", "Sagra").toString().toHtmlEscaped();
    const QString footer = s.value("print/footer", "Grazie e buon appetito!").toString().toHtmlEscaped();

    QString h = "<html><body style='font-family: Helvetica, Arial, sans-serif;'>";
    h += QString("<p align='center' style='font-size:15pt;'><b>%1</b></p>").arg(header);
    h += "<p align='center' style='font-size:10pt; margin-bottom:0;'>ORDINE N°</p>";
    h += QString("<p align='center' style='font-size:44pt; margin-top:0;'><b>%1</b></p>").arg(o.number);
    h += QString("<p align='center' style='font-size:9pt;'>%1</p>")
             .arg((o.created.isValid() ? o.created : QDateTime::currentDateTime()).toString("dd/MM/yyyy  HH:mm"));
    if (!o.note.isEmpty())
        h += QString("<p align='center' style='font-size:12pt;'><b>%1</b></p>").arg(o.note.toHtmlEscaped());
    h += "<hr><table width='100%' cellspacing='0' cellpadding='3' style='font-size:11pt;'>";
    for (const auto &l : o.lines) {
        h += QString("<tr><td width='14%'><b>%1×</b></td><td>%2</td><td align='right'>%3</td></tr>")
                 .arg(l.qty).arg(l.name.toHtmlEscaped(), Model::euro(l.total()));
    }
    h += "</table><hr>";
    if (o.discount > 0) {
        h += QString("<table width='100%' style='font-size:11pt;'>"
                     "<tr><td>Subtotale</td><td align='right'>%1</td></tr>"
                     "<tr><td>%2</td><td align='right'>−%3</td></tr></table>")
                 .arg(Model::euro(o.subtotal()), o.discountLabel.toHtmlEscaped(), Model::euro(o.discount));
    }
    h += QString("<table width='100%'><tr><td style='font-size:15pt;'><b>TOTALE</b></td>"
                 "<td align='right' style='font-size:15pt;'><b>%1</b></td></tr></table>")
             .arg(Model::euro(o.total()));
    if (!footer.isEmpty()) h += QString("<p align='center' style='font-size:10pt;'>%1</p>").arg(footer);
    h += "</body></html>";
    return h;
}

// "Stampa" = si crea il PDF dello scontrino in <archivio>/Scontrini/<data>/ e lo si apre.
// Non c'è nessuna gestione di stampanti: se serve, si stampa dal programma che apre il PDF.
void CashWindow::printReceipt(const Order &o, bool openAfter) {
    if (getProjectPath().isEmpty()) {
        showMessage("Scegli prima un archivio: lo scontrino va salvato lì", "warning");
        return;
    }
    const QDateTime when = o.created.isValid() ? o.created : QDateTime::currentDateTime();
    const QString dir = QString("%1/Scontrini/%2").arg(getProjectPath(), when.toString("yyyy-MM-dd"));
    QDir().mkpath(dir);
    const QString file = QString("%1/Ordine_%2.pdf").arg(dir).arg(o.number, 4, 10, QChar('0'));

    QPrinter pdf(QPrinter::HighResolution);
    pdf.setOutputFormat(QPrinter::PdfFormat);
    pdf.setOutputFileName(file);
    pdf.setPageSize(QPageSize(QPageSize::A6));
    pdf.setPageMargins(QMarginsF(6, 6, 6, 6), QPageLayout::Millimeter);
    QTextDocument doc;
    doc.setHtml(receiptHtml(o));
    doc.print(&pdf);

    const bool autoOpen = ArchiveSettings(getHiddenDataPath()).value("print/openPdf", true).toBool();
    if (openAfter && autoOpen) QDesktopServices::openUrl(QUrl::fromLocalFile(file));
}

// Intestazione e piè di pagina dello scontrino (propri di ogni archivio)
void CashWindow::openPrintSettings() {
    ArchiveSettings s(getHiddenDataPath());

    QDialog d(this);
    d.setWindowTitle("Scontrino");
    d.setMinimumWidth(520);
    auto *form = new QFormLayout(&d);
    form->setContentsMargins(24, 24, 24, 24);
    form->setSpacing(14);

    auto *header = new QLineEdit(s.value("print/header", "Sagra").toString());
    header->setPlaceholderText("es. Sagra della Bistecca 2026");
    auto *footer = new QLineEdit(s.value("print/footer", "Grazie e buon appetito!").toString());
    auto *openPdf = new QCheckBox("Apri il PDF dopo ogni ordine");
    openPdf->setChecked(s.value("print/openPdf", true).toBool());
    auto *hint = new QLabel("Ogni ordine confermato crea un PDF nella cartella Scontrini dell'archivio.");
    hint->setProperty("role", "muted");
    hint->setWordWrap(true);

    form->addRow("Intestazione:", header);
    form->addRow("Piè di pagina:", footer);
    form->addRow(openPdf);
    form->addRow(hint);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    auto *test = buttons->addButton("Scontrino di prova", QDialogButtonBox::ActionRole);
    form->addRow(buttons);

    auto store = [&] {
        s.setValue("print/header", header->text().trimmed());
        s.setValue("print/footer", footer->text().trimmed());
        s.setValue("print/openPdf", openPdf->isChecked());
        s.sync();
    };
    connect(test, &QPushButton::clicked, &d, [&] {
        store();
        Order demo;
        demo.number = 9999;
        demo.created = QDateTime::currentDateTime();
        demo.note = "Prova";
        Product a{"Piatto di esempio", 7.5, "Cucina", {}};
        Product b{"Bibita", 2.0, "Bar", {}};
        demo.lines << Model::lineFromProduct(a, 2) << Model::lineFromProduct(b, 1);
        printReceipt(demo);
    });
    connect(buttons, &QDialogButtonBox::accepted, &d, [&] { store(); d.accept(); });
    connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    d.exec();
}

// ===========================================================================
// Storico delle giornate chiuse (dati cifrati in .data/storico, PDF in Riepiloghi)
// ===========================================================================
void CashWindow::openHistory() {
    if (currentProject.isEmpty()) return;
    const QString historyDir = getHiddenDataPath() + "/storico";
    const QString reportDir = getProjectPath() + "/Riepiloghi";

    QDialog d(this);
    d.setWindowTitle("Storico giornate");
    d.resize(760, 520);
    auto *v = new QVBoxLayout(&d);
    v->setContentsMargins(22, 20, 22, 18);
    v->setSpacing(10);
    auto *title = new QLabel(QString("Storico — %1").arg(currentProject));
    title->setProperty("role", "h1");
    auto *sub = new QLabel("Le giornate chiuse con \"Chiudi cassa\". Puoi eliminare i dati di una giornata "
                           "e decidere se tenere il PDF di riepilogo.");
    sub->setProperty("role", "muted");
    sub->setWordWrap(true);
    auto *table = new QTableWidget(0, 4);
    table->setHorizontalHeaderLabels({"Chiusura", "Ordini", "Incasso", "PDF"});
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setDefaultSectionSize(44);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c = 1; c < 4; ++c) table->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);

    auto *buttons = new QHBoxLayout;
    auto *openPdf = new QPushButton("Apri PDF");
    auto *openFolder = new QPushButton("Apri cartella Riepiloghi");
    auto *del = new QPushButton("Elimina giornata…");
    del->setProperty("variant", "danger");
    auto *close = new QPushButton("Chiudi");
    close->setProperty("variant", "primary");
    buttons->addWidget(openPdf);
    buttons->addWidget(openFolder);
    buttons->addStretch();
    buttons->addWidget(del);
    buttons->addWidget(close);
    v->addWidget(title);
    v->addWidget(sub);
    v->addWidget(table, 1);
    v->addLayout(buttons);

    auto stampOf = [table](int row) {
        const auto *item = row >= 0 ? table->item(row, 0) : nullptr;
        return item ? item->data(Qt::UserRole).toString() : QString();
    };
    auto refresh = [=] {
        QDir dir(historyDir);
        const QStringList files = dir.entryList({"chiusura_*.json"}, QDir::Files, QDir::Name | QDir::Reversed);
        table->setRowCount(files.size());
        for (int r = 0; r < files.size(); ++r) {
            const QString stamp = files[r].mid(9, files[r].size() - 9 - 5);   // chiusura_<stamp>.json
            const QJsonObject o = QJsonDocument::fromJson(DataStore::read(dir.filePath(files[r]))).object();
            const QDateTime when = QDateTime::fromString(stamp, "yyyy-MM-dd_hh-mm-ss");
            auto *dateItem = makeItem(when.isValid() ? QLocale(QLocale::Italian).toString(when, "dddd d MMMM yyyy, HH:mm")
                                                     : stamp);
            dateItem->setData(Qt::UserRole, stamp);
            table->setItem(r, 0, dateItem);
            table->setItem(r, 1, makeItem(QString::number(o["totale_ordini"].toInt())));
            table->setItem(r, 2, makeItem(Model::euro(o["incasso_totale"].toDouble())));
            const bool hasPdf = QFile::exists(QString("%1/chiusura_%2.pdf").arg(reportDir, stamp));
            table->setItem(r, 3, makeItem(hasPdf ? QString("sì") : QString("—")));
        }
        if (table->rowCount() > 0) table->selectRow(0);
        openPdf->setEnabled(table->rowCount() > 0);
        del->setEnabled(table->rowCount() > 0);
    };
    refresh();

    connect(openPdf, &QPushButton::clicked, &d, [=] {
        const QString pdf = QString("%1/chiusura_%2.pdf").arg(reportDir, stampOf(table->currentRow()));
        if (QFile::exists(pdf)) QDesktopServices::openUrl(QUrl::fromLocalFile(pdf));
    });
    connect(openFolder, &QPushButton::clicked, &d, [=] {
        QDir().mkpath(reportDir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(reportDir));
    });
    connect(close, &QPushButton::clicked, &d, &QDialog::accept);
    connect(del, &QPushButton::clicked, &d, [=, &d] {
        const QString stamp = stampOf(table->currentRow());
        if (stamp.isEmpty()) return;
        const QString pdf = QString("%1/chiusura_%2.pdf").arg(reportDir, stamp);
        QMessageBox box(&d);
        box.setIcon(QMessageBox::Warning);
        box.setWindowTitle("Elimina giornata");
        box.setText(QString("Eliminare i dati della giornata %1?").arg(table->item(table->currentRow(), 0)->text()));
        box.setInformativeText("Riepilogo e ordini salvati di quella giornata verranno cancellati definitivamente.");
        QPushButton *keepPdf = QFile::exists(pdf) ? box.addButton("Elimina, tieni il PDF", QMessageBox::DestructiveRole) : nullptr;
        QPushButton *all = box.addButton(QFile::exists(pdf) ? "Elimina anche il PDF" : "Elimina", QMessageBox::DestructiveRole);
        box.addButton("Annulla", QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() != keepPdf && box.clickedButton() != all) return;
        QFile::remove(QString("%1/chiusura_%2.json").arg(historyDir, stamp));
        QFile::remove(QString("%1/ordini_%2.json").arg(historyDir, stamp));
        if (box.clickedButton() == all) QFile::remove(pdf);
        refresh();
    });
    d.exec();
}

// ===========================================================================
// Menu, messaggi, info
// ===========================================================================
void CashWindow::openMenuEditor() {
    if (!ensureAdmin()) return;
    MenuEditorDialog dlg(menu, this);
    if (dlg.exec() != QDialog::Accepted) return;
    menu = dlg.products();
    menuChanged();
    showMessage(QString("Menu salvato: %1 piatti").arg(menu.size()), "important");
}

void CashWindow::menuChanged() {
    saveMenu();
    rebuildAreaBar();
    rebuildProducts();
    broadcast();
}

void CashWindow::changeTheme(bool professional) {
    Theme::setVariant(*qApp, professional ? Theme::Variant::Professional : Theme::Variant::Warm);
    // Ridisegna le parti che usano colori impostati da codice
    rebuildAreaBar();
    rebuildProducts();
    updateCart();
    refreshOrdersTable();
    updateKitchenPill();
}

void CashWindow::logout() {
    QString text = "Vuoi uscire e tornare alla schermata di accesso?";
    if (!cart.isEmpty()) text += "\n\nL'ordine in corso non ancora confermato andrà perso.";
    text += "\n\nGli schermi della cucina resteranno scollegati finché non rientri come cassa.";
    if (QMessageBox::question(this, "Esci", text, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) !=
        QMessageBox::Yes)
        return;
    emit logoutRequested();
}

void CashWindow::showMessage(const QString &text, const QString &kind) {
    statusMsg->setText(text);
    statusMsg->setProperty("important", kind == "important");
    statusMsg->setProperty("warning", kind == "warning");
    Theme::repolish(statusMsg);
    statusTimer.start(kind == "warning" ? 12000 : 8000);
}

void CashWindow::showConnectionInfo() {
    QStringList screens;
    for (auto *s : kitchens) {
        const QString station = s->property("station").toString();
        screens << QString("•  %1  (%2)").arg(QHostAddress(s->peerAddress().toIPv4Address()).toString(),
                                            station.isEmpty() ? "tutte le postazioni" : station);
    }
    QMessageBox::information(
        this, "Collegamento cucine",
        QString("Gli schermi della cucina trovano la cassa da soli se sono sulla stessa rete (Wi-Fi o cavo).\n\n"
                "Se non ci riescono, in cucina premi ⚙ e inserisci uno di questi indirizzi:\n%1\n\n"
                "Schermi collegati adesso: %2\n%3")
            .arg(localAddresses().join("\n"))
            .arg(kitchens.size())
            .arg(screens.join("\n")));
}

// ===========================================================================
// Archivio e salvataggi
// ===========================================================================
QString CashWindow::getProjectPath() const {
    if (currentProject.isEmpty()) return QString();
    return QString("%1/%2").arg(baseArchivePath, currentProject);
}

QString CashWindow::getHiddenDataPath() const {
    if (currentProject.isEmpty()) return QString();
    const QString hiddenPath = QString("%1/.data").arg(getProjectPath());
    QDir dir(hiddenPath);
    if (!dir.exists()) dir.mkpath(".");
    return hiddenPath;
}

void CashWindow::openArchiveDialog() {
    ArchiveDialog dlg(this);
    dlg.setCurrentArchive(currentProject);
    if (dlg.exec() == QDialog::Accepted && !dlg.getSelectedProject().isEmpty()) {
        baseArchivePath = ArchiveDialog::archivesRoot();
        setProject(dlg.getSelectedProject());
    } else if (currentProject.isEmpty()) {
        // Senza archivio la cassa non può lavorare: chiudiamo l'app
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
    }
}

void CashWindow::setProject(const QString &projectName) {
    const QString name = projectName.trimmed();
    if (name.isEmpty()) return;

    const QString dataDir = QString("%1/%2/.data").arg(baseArchivePath, name);
    QDir().mkpath(dataDir);
    auto refuse = [this](const QString &why) {
        QMessageBox::critical(this, "Archivio non accessibile", why);
        if (currentProject.isEmpty()) QTimer::singleShot(0, this, &CashWindow::openArchiveDialog);
    };

    // Ogni archivio appartiene a un solo account
    QString owner;
    {
        QFile f(dataDir + "/owner");
        if (f.open(QIODevice::ReadOnly)) owner = QString::fromUtf8(f.readAll()).trimmed();
    }
    if (!owner.isEmpty() && owner != m_session.uid)
        return refuse("Questo archivio appartiene a un altro account e non può essere aperto.");

    // Se i dati sono cifrati con un'altra chiave non li apriamo (e soprattutto non li sovrascriviamo)
    bool plain = false;
    for (const char *f : {"menu.json", "orders.json", "session.txt", "impostazioni.json"}) {
        DataStore::ReadStatus st;
        DataStore::read(dataDir + "/" + f, &st);
        if (st == DataStore::ReadStatus::Locked)
            return refuse("I dati di questo archivio sono cifrati con una chiave diversa e non possono essere "
                          "aperti.\n\nI PDF nella cartella Riepiloghi restano leggibili.");
        if (st == DataStore::ReadStatus::Plain) plain = true;
    }
    if (plain && !owner.isEmpty())
        return refuse("Un file di questo archivio non è cifrato come dovrebbe: è danneggiato oppure è stato "
                      "sostituito da qualcuno. Per sicurezza l'archivio non viene aperto.\n\n"
                      "Ripristina la cartella .data da una copia di riserva.");
    if (plain) {   // archivio di una vecchia versione, senza proprietario e in chiaro
        if (QMessageBox::question(this, "Archivio in chiaro",
                                  QString("L'archivio \"%1\" è di una vecchia versione e non è protetto.\n\n"
                                          "Vuoi importarlo nel tuo profilo? I suoi dati verranno cifrati.\n"
                                          "Rispondi Sì solo se riconosci questo archivio.").arg(name),
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            if (currentProject.isEmpty()) QTimer::singleShot(0, this, &CashWindow::openArchiveDialog);
            return;
        }
        for (const QString &folder : {dataDir, dataDir + "/storico"}) {
            QDir dir(folder);
            for (const QString &f : dir.entryList({"*.json", "session.txt"}, QDir::Files))
                if (!DataStore::importPlain(dir.filePath(f)))
                    return refuse("Non è stato possibile cifrare i dati dell'archivio (disco pieno o cartella protetta?).");
        }
    }
    if (owner.isEmpty()) {
        QSaveFile f(dataDir + "/owner");
        if (f.open(QIODevice::WriteOnly)) {
            f.write(m_session.uid.toUtf8());
            f.commit();
        }
    }

    currentProject = name;
    archiveLabel->setText(QString("Archivio: %1").arg(currentProject));

    // Identificativo della giornata: resta uguale se la cassa viene riavviata,
    // cambia solo con la chiusura cassa.
    sessionId = QString::fromUtf8(DataStore::read(dataDir + "/session.txt")).trimmed();
    if (sessionId.isEmpty()) newSession();

    // Riordina gli archivi creati con la versione precedente:
    // PDF in "Riepiloghi" (visibile), file tecnici in ".data/storico" (nascosto)
    {
        const QString reportDir = getProjectPath() + "/Riepiloghi";
        const QString historyDir = getHiddenDataPath() + "/storico";
        QDir project(getProjectPath());
        for (const QString &f : project.entryList({"chiusura_*.pdf"}, QDir::Files)) {
            QDir().mkpath(reportDir);
            QFile::rename(project.filePath(f), reportDir + "/" + f);
        }
        QDir data(getHiddenDataPath());
        for (const QString &f : data.entryList({"chiusura_*.json", "ordini_*.json"}, QDir::Files)) {
            QDir().mkpath(historyDir);
            QFile::rename(data.filePath(f), historyDir + "/" + f);
        }
    }

    menu.clear();
    orders.clear();
    cart.clear();
    nextNumber = 1;

    loadMenu();
    loadOrders();

    rebuildAreaBar();
    rebuildProducts();
    updateCart();
    refreshOrdersTable();
    broadcast();
}

void CashWindow::newSession() {
    sessionId = QString::number(QDateTime::currentMSecsSinceEpoch());
    DataStore::write(QString("%1/session.txt").arg(getHiddenDataPath()), sessionId.toUtf8());
}

void CashWindow::loadMenu() {
    const auto saved = QJsonDocument::fromJson(DataStore::read(QString("%1/menu.json").arg(getHiddenDataPath()))).array();
    for (const auto &value : saved) menu.append(Model::productFromJson(value.toObject()));
}

void CashWindow::saveMenu() {
    QJsonArray saved;
    for (const auto &p : menu) saved.append(Model::productToJson(p));
    if (!writeJson(QString("%1/menu.json").arg(getHiddenDataPath()), QJsonDocument(saved)))
        showMessage("Errore: impossibile salvare il menu nell'archivio!", "warning");
}

void CashWindow::loadOrders() {
    const auto saved = QJsonDocument::fromJson(DataStore::read(QString("%1/orders.json").arg(getHiddenDataPath()))).array();
    for (const auto &val : saved) {
        Order o = Model::orderFromJson(val.toObject());
        // I vecchi file non salvavano il prezzo: lo recuperiamo dal menu
        for (auto &l : o.lines) {
            if (l.price > 0) continue;
            for (const auto &p : menu)
                if (p.name == l.name) { l.price = p.price; break; }
        }
        orders.append(o);
        nextNumber = qMax(nextNumber, o.number + 1);
    }
}

void CashWindow::saveOrders() {
    QJsonArray saved;
    for (const auto &o : orders) saved.append(Model::orderToJson(o));
    if (!writeJson(QString("%1/orders.json").arg(getHiddenDataPath()), QJsonDocument(saved)))
        showMessage("Errore: impossibile salvare gli ordini nell'archivio!", "warning");
}

// ===========================================================================
// Chiusura cassa
// ===========================================================================
void CashWindow::closeCash() {
    if (currentProject.isEmpty()) return;

    int waiting = 0;
    for (const auto &o : orders)
        if (o.isOpen() && !o.isAllDone()) ++waiting;

    QString question = "Vuoi fare la CHIUSURA DI FINE GIORNATA?\n\n"
                       "Verrà creato il riepilogo (PDF e JSON), gli ordini di oggi verranno archiviati "
                       "e la numerazione ripartirà da 1.";
    if (waiting > 0)
        question += QString("\n\nAttenzione: ci sono ancora %1 ordini non completati in cucina.").arg(waiting);

    if (!simSilent) {
        if (QMessageBox::question(this, "Chiusura cassa", question, QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No) != QMessageBox::Yes)
            return;
        if (QMessageBox::warning(this, "Conferma definitiva", "Confermi la chiusura definitiva della giornata?",
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
    }

    QDir projectDir(getProjectPath());
    if (!projectDir.exists()) projectDir.mkpath(".");

    double grandTotal = 0.0;
    int totalOrders = 0;
    int cancelled = 0;
    QMap<QString, int> itemQuantities;
    QMap<QString, double> itemTotals;
    double totalDiscounts = 0.0;
    int discountedOrders = 0;
    for (const auto &o : orders) {
        if (o.state == "cancelled") { ++cancelled; continue; }
        ++totalOrders;
        const double d = o.subtotal() - o.total();   // sconto effettivo (mai oltre il subtotale)
        if (d > 0) {
            totalDiscounts += d;
            grandTotal -= d;
            ++discountedOrders;
        }
        for (const auto &l : o.lines) {
            itemQuantities[l.name] += l.qty;
            itemTotals[l.name] += l.total();
            grandTotal += l.total();
        }
    }

    const QDateTime now = simNow.isValid() ? simNow : QDateTime::currentDateTime();
    const QString timestamp = now.toString("yyyy-MM-dd_hh-mm-ss");
    const QString dateFormatted = now.toString("dd/MM/yyyy hh:mm");
    // PDF visibili in "Riepiloghi", dati tecnici nella cartella nascosta .data/storico
    const QString reportDir = getProjectPath() + "/Riepiloghi";
    const QString historyDir = getHiddenDataPath() + "/storico";
    QDir().mkpath(reportDir);
    QDir().mkpath(historyDir);
    const QString jsonPath = QFileInfo(QString("%1/chiusura_%2.json").arg(historyDir, timestamp)).absoluteFilePath();
    const QString pdfPath = QFileInfo(QString("%1/chiusura_%2.pdf").arg(reportDir, timestamp)).absoluteFilePath();

    // ---- JSON di riepilogo ----
    QJsonObject root;
    root["archivio"] = currentProject;
    root["timestamp"] = now.toString(Qt::ISODate);
    root["totale_ordini"] = totalOrders;
    root["ordini_annullati"] = cancelled;
    root["incasso_totale"] = grandTotal;
    root["sconti_totali"] = totalDiscounts;
    root["ordini_scontati"] = discountedOrders;
    QJsonArray itemsArray;
    for (auto it = itemQuantities.cbegin(); it != itemQuantities.cend(); ++it) {
        itemsArray.append(QJsonObject{{"nome", it.key()},
                                      {"quantita_venduta", it.value()},
                                      {"totale_incassato", itemTotals[it.key()]}});
    }
    root["prodotti_venduti"] = itemsArray;
    writeJson(jsonPath, QJsonDocument(root));

    // ---- PDF ----
    QString html = QString(
        "<html><head><style>"
        "body { font-family: Helvetica, Arial, sans-serif; }"
        "h1 { color: #B23A2B; text-align: center; margin-bottom: 4px; }"
        "h3 { text-align: center; color: #555; margin-top: 0; }"
        "table { width: 100%; border-collapse: collapse; margin-top: 16px; }"
        "th, td { border: 1px solid #ddd; padding: 8px; text-align: left; }"
        "th { background-color: #F3EDE5; color: #333; }"
        ".total-row { font-weight: bold; background-color: #e8f5e9; }"
        "</style></head><body>"
        "<h1>CHIUSURA CASSA</h1>"
        "<h3>Archivio: %1 &nbsp;|&nbsp; %2</h3>"
        "<p><b>Ordini:</b> %3 &nbsp;&nbsp; <b>Annullati:</b> %4</p>"
        "<p><b>Incasso totale:</b> <span style='color:#2E7D4F; font-size:18px;'><b>%5</b></span>"
        " &nbsp;&nbsp; <b>Sconti:</b> %6 (%7 ordini)</p>"
        "<h2>Prodotti venduti</h2>"
        "<table><tr><th>Prodotto</th><th>Quantità</th><th>Prezzo medio</th><th>Totale</th></tr>")
        .arg(currentProject.toHtmlEscaped(), dateFormatted)
        .arg(totalOrders)
        .arg(cancelled)
        .arg(Model::euro(grandTotal), Model::euro(totalDiscounts))
        .arg(discountedOrders);

    for (auto it = itemQuantities.cbegin(); it != itemQuantities.cend(); ++it) {
        const double tot = itemTotals[it.key()];
        html += QString("<tr><td>%1</td><td align='center'><b>%2</b></td><td>%3</td><td>%4</td></tr>")
                    .arg(it.key().toHtmlEscaped())
                    .arg(it.value())
                    .arg(Model::euro(it.value() ? tot / it.value() : 0.0), Model::euro(tot));
    }
    if (totalDiscounts > 0)
        html += QString("<tr><td colspan='3'>Sconti applicati</td><td>−%1</td></tr>").arg(Model::euro(totalDiscounts));
    html += QString("<tr class='total-row'><td colspan='3'>TOTALE INCASSATO</td><td>%1</td></tr></table></body></html>")
                .arg(Model::euro(grandTotal));

    QPrinter printer(QPrinter::HighResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(pdfPath);
    printer.setPageSize(QPageSize(QPageSize::A4));
    QTextDocument doc;
    doc.setHtml(html);
    doc.print(&printer);

    // ---- archivia gli ordini della giornata e riparte da zero ----
    QJsonArray dayOrders;
    for (const auto &o : orders) dayOrders.append(Model::orderToJson(o));
    writeJson(QString("%1/ordini_%2.json").arg(historyDir, timestamp), QJsonDocument(dayOrders));
    orders.clear();
    nextNumber = 1;
    newSession();
    saveOrders();
    broadcast();
    refreshOrdersTable();
    updateCart();

    if (simSilent) return;
    if (QFile::exists(pdfPath)) {
        const auto open = QMessageBox::information(
            this, "Chiusura effettuata",
            QString("Chiusura completata.\n\n•  Incasso: %1\n•  Ordini: %2 (annullati: %3)\n\n"
                    "Il riepilogo PDF è in:\n%4\n\nVuoi aprire la cartella?")
                .arg(Model::euro(grandTotal))
                .arg(totalOrders)
                .arg(cancelled)
                .arg(pdfPath),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (open == QMessageBox::Yes) QDesktopServices::openUrl(QUrl::fromLocalFile(reportDir));
    } else {
        QMessageBox::critical(this, "Errore salvataggio",
                              QString("Non è stato possibile salvare il PDF in:\n%1\nVerifica i permessi della cartella.")
                                  .arg(pdfPath));
    }
}

// ===========================================================================
// Ordini dai clienti con il QR
// ===========================================================================
// 1) openCustomerQr: QR del menu → apre la pagina web sul telefono del cliente (dati mobili)
// 2) il cliente compila nome, numero e piatti; la pagina mostra il QR dell'ordine
// 3) openScanOrder: il lettore USB legge quel QR e il carrello si riempie
void CashWindow::openCustomerQr() {
    if (menu.isEmpty()) {
        QMessageBox::information(this, "QR per i clienti", "Il menu è vuoto: aggiungi prima i piatti.");
        return;
    }
    QSettings pc(AppInfo::Org, AppInfo::App);
    const QString placeholder = "https://TUOUTENTE.github.io/sagra-ordina/";

    QDialog d(this);
    d.setWindowTitle("QR per i clienti");
    d.setMinimumWidth(520);
    auto *v = new QVBoxLayout(&d);
    v->setContentsMargins(24, 22, 24, 20);
    v->setSpacing(10);
    auto *title = new QLabel("Il cliente ordina dal telefono");
    title->setProperty("role", "h1");
    auto *sub = new QLabel("Mostra questo QR a chi è in coda (a schermo o stampato). Dal telefono apre il menu: "
                           "il cliente scrive nome e numero, sceglie i piatti e ottiene un QR da farti leggere. "
                           "Funziona anche con i dati mobili.");
    sub->setProperty("role", "muted");
    sub->setWordWrap(true);

    auto *urlEdit = new QLineEdit(pc.value("order/pageUrl", placeholder).toString());
    urlEdit->setPlaceholderText(placeholder);
    auto *urlHint = new QLabel("Indirizzo della pagina web (vedi webapp/LEGGIMI.md)");
    urlHint->setProperty("role", "muted");

    auto *image = new QLabel;
    image->setAlignment(Qt::AlignCenter);
    image->setMinimumSize(480, 480);
    auto *info = new QLabel;
    info->setProperty("role", "muted");
    info->setWordWrap(true);
    info->setAlignment(Qt::AlignCenter);

    auto *save = new QPushButton("Salva come immagine…");
    auto *close = new QPushButton("Chiudi");
    close->setProperty("variant", "primary");
    auto *row = new QHBoxLayout;
    row->addWidget(save);
    row->addStretch();
    row->addWidget(close);

    v->addWidget(title);
    v->addWidget(sub);
    v->addWidget(urlHint);
    v->addWidget(urlEdit);
    auto *pageState = new QLabel;   // la pagina risponde davvero?
    pageState->setWordWrap(true);
    v->addWidget(pageState);
    v->addWidget(image, 1);
    v->addWidget(info);
    v->addLayout(row);

    // Indirizzo scritto a mano: si aggiunge https:// se manca e si toglie l'eventuale parte dopo #
    auto pageUrl = [&] {
        QString base = urlEdit->text().trimmed().section('#', 0, 0);
        if (base.isEmpty()) base = placeholder;
        if (!base.contains("://")) base.prepend("https://");
        return base;
    };

    QString qrText;
    auto refresh = [&] {
        const QString header = ArchiveSettings(getHiddenDataPath()).value("print/header", "Sagra").toString();
        qrText = pageUrl() + "#" + QrOrder::menuPayload(menu, header);
        const int modules = QrOrder::qrImage(qrText, 1, 4).width();   // 0 = testo troppo lungo
        save->setEnabled(modules > 0);
        if (modules == 0) {
            image->setPixmap(QPixmap());
            image->setText("Il menu è troppo lungo per un solo QR.\nAccorcia i nomi o togli qualche piatto.");
            info->clear();
            return;
        }
        // Ogni quadratino occupa un numero intero di pixel: ridimensionare l'immagine la renderebbe illeggibile
        const qreal dpr = d.devicePixelRatioF();
        QPixmap pixmap = QPixmap::fromImage(QrOrder::qrImage(qrText, qMax(3, int(480 * dpr) / modules), 4));
        pixmap.setDevicePixelRatio(dpr);
        image->setPixmap(pixmap);
        info->setText(QString("%1 piatti nel menu. Se cambi il menu, rigenera e ristampa il QR.").arg(menu.size()));
    };

    // Un QR che apre una pagina inesistente sembra giusto ma non serve a niente: si controlla subito
    QNetworkAccessManager net;
    QPointer<QNetworkReply> pending;
    auto showState = [&](const QString &text, const char *color) {
        pageState->setStyleSheet(QString("color: %1;").arg(color));
        pageState->setText(text);
    };
    auto checkPage = [&] {
        if (pending) {
            pending->disconnect(&d);
            pending->abort();
            pending->deleteLater();
        }
        if (pageUrl().contains("TUOUTENTE")) {
            showState("⚠ L'indirizzo è ancora quello di esempio: il QR non funzionerà. Scrivi quello della tua pagina.", "#B42318");
            return;
        }
        showState("Controllo che la pagina risponda…", "#667085");
        QNetworkRequest request{QUrl(pageUrl())};
        request.setTransferTimeout(8000);
        QNetworkReply *reply = net.get(request);
        pending = reply;
        connect(reply, &QNetworkReply::finished, &d, [&, reply] {
            reply->deleteLater();
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status == 200 && reply->readAll().contains("SGR1"))
                showState("✓ La pagina risponde: il QR è pronto.", "#067647");
            else if (status == 200)
                showState("⚠ A questo indirizzo c'è un'altra pagina, non quella degli ordini (webapp/index.html).", "#B42318");
            else if (status > 0)
                showState(QString("⚠ La pagina non esiste (errore %1): ai clienti il QR non funzionerà. Va pubblicata, "
                                  "vedi webapp/LEGGIMI.md.").arg(status), "#B42318");
            else
                showState("⚠ Non riesco a controllare la pagina: indirizzo sbagliato, oppure questo computer non è su internet.", "#B54708");
        });
    };
    QTimer checkDelay;   // si controlla quando si smette di scrivere
    checkDelay.setSingleShot(true);
    checkDelay.setInterval(700);
    connect(&checkDelay, &QTimer::timeout, &d, checkPage);
    connect(urlEdit, &QLineEdit::textChanged, &d, [&] {
        refresh();
        checkDelay.start();
    });
    refresh();
    checkPage();

    connect(save, &QPushButton::clicked, &d, [&] {
        const QString path = QFileDialog::getSaveFileName(&d, "Salva il QR", "QR_ordina.png", "Immagine PNG (*.png)");
        if (path.isEmpty()) return;
        const int modules = QrOrder::qrImage(qrText, 1, 4).width();
        if (modules == 0 || !QrOrder::qrImage(qrText, qMax(8, 1600 / modules), 4).save(path, "PNG"))
            QMessageBox::warning(&d, "Salva il QR", "Non è stato possibile salvare l'immagine.");
    });
    connect(close, &QPushButton::clicked, &d, &QDialog::accept);
    d.exec();
    if (pending) pending->disconnect(&d);
    pc.setValue("order/pageUrl", urlEdit->text().trimmed());
}

void CashWindow::openScanOrder() {
    QDialog d(this);
    d.setWindowTitle("QR del cliente");
    d.setMinimumWidth(500);
    auto *v = new QVBoxLayout(&d);
    v->setContentsMargins(24, 22, 24, 20);
    v->setSpacing(10);
    auto *title = new QLabel(QString::fromUtf8("📷  Leggi il QR del cliente"));
    title->setProperty("role", "h1");
#ifdef SAGRA_CAMERA
    auto *sub = new QLabel("Fai inquadrare alla telecamera il QR sul telefono del cliente, oppure passalo sul "
                           "lettore USB. L'ordine si compila da solo e puoi ancora modificarlo prima di confermare.");
#else
    auto *sub = new QLabel("Passa il QR del telefono sul lettore USB. L'ordine si compila da solo e puoi "
                           "ancora modificarlo prima di confermare.");
#endif
    sub->setProperty("role", "muted");
    sub->setWordWrap(true);
    auto *preview = new QLabel;
    preview->setAlignment(Qt::AlignCenter);
    preview->setMinimumSize(440, 300);
    preview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);   // l'immagine non deve far crescere la finestra
    preview->setStyleSheet("background: #0B0F1A; border-radius: 12px; color: #9AA4BA;");
    preview->setText("Avvio della telecamera…");
    auto *edit = new QLineEdit;
    edit->setPlaceholderText("Lettore USB: il codice compare qui");
    auto *status = new QLabel;
    status->setWordWrap(true);
    auto *cancel = new QPushButton("Annulla");
    v->addWidget(title);
    v->addWidget(sub);
    v->addWidget(preview);
    v->addWidget(edit);
    v->addWidget(status);
    v->addWidget(cancel, 0, Qt::AlignRight);
    connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);

    // Alcuni lettori non premono Invio alla fine: si elabora anche dopo mezzo secondo di pausa
    QTimer idle;
    idle.setSingleShot(true);
    idle.setInterval(600);

    auto process = [&] {
        const QString text = edit->text().trimmed();
        if (text.isEmpty()) return;
        QrOrder::Scanned s;
        QString error;
        if (!QrOrder::parseOrder(text, menu, &s, &error)) {
            if (QrOrder::looksLikeOrder(text) || text.size() > 12) {
                status->setStyleSheet("color: #B42318;");
                status->setText(error);
                edit->clear();
            }
            return;
        }
        QStringList skipped;
        int added = 0;
        for (const auto &it : s.items) {
            const Product &p = menu[it.first];
            if (!p.available) {
                skipped << p.name;
                continue;
            }
            addToCart(p, it.second);
            added += it.second;
        }
        QString who = s.name;
        if (!s.number.isEmpty()) who += (who.isEmpty() ? "" : " · ") + QString("n. %1").arg(s.number);
        if (!who.isEmpty()) noteEdit->setText(noteEdit->text().isEmpty() ? who : noteEdit->text() + " · " + who);
        showMessage(QString("Ordine di %1 caricato: %2 porzioni").arg(s.name.isEmpty() ? "un cliente" : s.name).arg(added),
                    "important");
        if (!skipped.isEmpty())
            QMessageBox::warning(this, "Piatti esauriti",
                                 "Questi piatti sono esauriti e non sono stati aggiunti:\n• " + skipped.join("\n• "));
        d.accept();
    };
    connect(edit, &QLineEdit::returnPressed, &d, process);
    connect(edit, &QLineEdit::textChanged, &d, [&] { idle.start(); });
    connect(&idle, &QTimer::timeout, &d, process);

#ifdef SAGRA_CAMERA
    // ---- telecamera del computer ----
    QMediaCaptureSession session;
    QVideoSink sink;
    QCamera *camera = nullptr;
    QrDecoder decoder;
    QElapsedTimer sinceDecode, sinceBad;
    sinceDecode.start();
    QString lastBad;

    session.setVideoSink(&sink);
    connect(&sink, &QVideoSink::videoFrameChanged, &d, [&](const QVideoFrame &frame) {
        if (!frame.isValid()) return;
        const QImage img = frame.toImage();
        if (img.isNull()) return;
        preview->setPixmap(QPixmap::fromImage(img).scaled(preview->size(), Qt::KeepAspectRatio, Qt::FastTransformation));
        if (sinceDecode.elapsed() < 180) return;   // si legge circa 5 volte al secondo
        sinceDecode.restart();
        const QString text = decoder.decode(img);
        if (text.isEmpty()) return;
        if (text == lastBad && sinceBad.isValid() && sinceBad.elapsed() < 3000) return;   // stesso QR sbagliato
        edit->setText(text);
        process();
        lastBad = text;      // se è arrivato qui il dialogo è ancora aperto: il QR non è stato accettato
        sinceBad.restart();
    });

    auto startCamera = [&] {
        const auto devices = QMediaDevices::videoInputs();
        if (devices.isEmpty()) {
            preview->setText("Nessuna telecamera trovata.\nUsa il lettore USB.");
            return;
        }
        camera = new QCamera(QMediaDevices::defaultVideoInput(), &d);
        session.setCamera(camera);
        connect(camera, &QCamera::errorOccurred, &d, [&](QCamera::Error, const QString &message) {
            preview->setText("Telecamera non disponibile:\n" + message + "\nUsa il lettore USB.");
        });
        camera->start();
    };

    QCameraPermission permission;
    switch (qApp->checkPermission(permission)) {
    case Qt::PermissionStatus::Granted:
        startCamera();
        break;
    case Qt::PermissionStatus::Undetermined:
        qApp->requestPermission(permission, &d, [&](const QPermission &result) {
            if (result.status() == Qt::PermissionStatus::Granted) startCamera();
            else preview->setText("Permesso negato per la telecamera.\nConcedilo in Impostazioni di Sistema →\n"
                                  "Privacy e sicurezza → Fotocamera, oppure usa il lettore USB.");
        });
        break;
    default:
        preview->setText("Permesso negato per la telecamera.\nConcedilo in Impostazioni di Sistema →\n"
                         "Privacy e sicurezza → Fotocamera, oppure usa il lettore USB.");
        break;
    }
#else
    preview->setText("Telecamera non disponibile in questa versione.\nUsa il lettore USB.");
#endif

    edit->setFocus();
    d.exec();
#ifdef SAGRA_CAMERA
    if (camera) camera->stop();
    session.setCamera(nullptr);
#endif
}

// ===========================================================================
// Rete
// ===========================================================================
void CashWindow::startNetwork() {
    connect(&server, &QTcpServer::newConnection, this, &CashWindow::newKitchen);
    if (!server.listen(QHostAddress::Any, Net::TcpPort)) {
        QMessageBox::warning(this, "Rete",
                             QString("La porta %1 è occupata: forse la cassa è già aperta?\n"
                                     "Gli schermi cucina non potranno collegarsi.").arg(Net::TcpPort));
    }
    connect(&heartbeat, &QTimer::timeout, this, &CashWindow::sendHeartbeat);
    heartbeat.start(Net::PingIntervalMs);
    updateKitchenPill();
}

void CashWindow::newKitchen() {
    while (server.hasPendingConnections()) {
        QTcpSocket *socket = server.nextPendingConnection();
        if (guests.size() >= 20) {   // troppi collegamenti senza codice: qualcuno sta disturbando
            socket->abort();
            socket->deleteLater();
            continue;
        }
        socket->setSocketOption(QAbstractSocket::KeepAliveOption, 1);
        socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        socket->setReadBufferSize(KitchenLink::MaxKitchenLine + 1024);   // mai più di così in memoria
        socket->setProperty("lastRx", QDateTime::currentMSecsSinceEpoch());
        guests.insert(socket);

        connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
            kitchens.removeAll(socket);
            guests.remove(socket);
            channels.remove(socket);
            socket->deleteLater();
            updateKitchenPill();
        });
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
            socket->setProperty("lastRx", QDateTime::currentMSecsSinceEpoch());
            while (socket->canReadLine()) {
                const QByteArray line = socket->readLine();
                if (channels.contains(socket)) {
                    QJsonObject message;
                    if (!channels[socket].unwrap(line, &message)) {   // riga alterata: si ricomincia da capo
                        socket->abort();
                        return;
                    }
                    handleKitchenMessage(socket, message);
                } else if (guests.contains(socket)) {   // prima del codice si accetta solo "hello" con la prova
                    if (line.size() > KitchenLink::MaxHandshakeLine) {
                        socket->abort();
                        return;
                    }
                    const QJsonObject hello = QJsonDocument::fromJson(line).object();
                    if (hello["type"].toString() == "hello") authenticateKitchen(socket, hello);
                } else {
                    return;   // rifiutato o già scollegato
                }
            }
            const int limit = channels.contains(socket) ? KitchenLink::MaxKitchenLine : KitchenLink::MaxHandshakeLine;
            if (socket->bytesAvailable() > limit) socket->abort();   // riga senza fine
        });

        // Nessun dato finché la cucina non dimostra di conoscere il codice
        const QString nonce = QString::fromLatin1(Crypto::randomBytes(16).toHex());
        socket->setProperty("nonce", nonce);
        socket->write(QJsonDocument(QJsonObject{{"type", "challenge"},
                                                {"salt", QString::fromLatin1(kitchenSalt.toBase64())},
                                                {"nonce", nonce}})
                          .toJson(QJsonDocument::Compact) + '\n');
        QTimer::singleShot(10000, socket, [this, socket] {   // chi non si presenta entro 10 s viene scollegato
            if (!channels.contains(socket)) socket->abort();
        });
    }
    updateKitchenPill();
}

void CashWindow::sendTo(QTcpSocket *socket, const QByteArray &json) {
    const auto it = channels.find(socket);
    if (it != channels.end()) socket->write(it->wrap(json));
}

QString CashWindow::kitchenCodePath() const {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/accounts";
    QDir().mkpath(dir);
    return dir + "/" + m_session.uid + ".kitchen";
}

bool CashWindow::loadKitchenCode() {
    kitchenCode = KitchenLink::normalizeCode(QString::fromUtf8(DataStore::read(kitchenCodePath())));
    if (kitchenCode.size() == KitchenLink::CodeLength) {
        deriveKitchenKey();
        return false;
    }
    createKitchenCode();   // primo avvio, oppure codice corto di una versione precedente
    return true;
}

void CashWindow::createKitchenCode() {
    kitchenCode = KitchenLink::newCode();
    deriveKitchenKey();
    if (!DataStore::write(kitchenCodePath(), kitchenCode.toUtf8()))
        QMessageBox::warning(this, "Codice cucina", "Non è stato possibile salvare il codice: al prossimo avvio sarà diverso.");
}

void CashWindow::deriveKitchenKey() {
    kitchenSalt = Crypto::randomBytes(16);
    kitchenMaster = KitchenLink::masterKey(kitchenCode, kitchenSalt);
}

void CashWindow::denyKitchen(QTcpSocket *socket, const QString &reason) {
    guests.remove(socket);
    socket->write(QJsonDocument(QJsonObject{{"type", "denied"}, {"reason", reason}})
                      .toJson(QJsonDocument::Compact) + '\n');
    socket->flush();
    socket->disconnectFromHost();
}

void CashWindow::authenticateKitchen(QTcpSocket *socket, const QJsonObject &hello) {
    const QString ip = socket->peerAddress().toString();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    auto &fails = authFailures[ip];
    fails.removeIf([now](qint64 t) { return now - t > 10 * 60 * 1000; });
    if (fails.size() >= 5) {   // troppi tentativi: pausa di 10 minuti per questo indirizzo
        denyKitchen(socket, "locked");
        return;
    }
    const QString nonce = socket->property("nonce").toString();
    const QString kitchenNonce = hello["nonce"].toString();
    if (kitchenNonce.size() < 32) {   // schermo cucina di una versione precedente alla 0.9
        showMessage(QString("Lo schermo cucina %1 ha una versione vecchia: va aggiornato").arg(ip), "warning");
        denyKitchen(socket, "version");
        return;
    }
    const QString expected = KitchenLink::proof(kitchenMaster, "cucina", nonce, kitchenNonce);
    if (!Crypto::equal(hello["proof"].toString().toLatin1(), expected.toLatin1())) {
        fails << now;
        showMessage(QString("Tentativo di collegamento alla cucina con codice errato da %1").arg(ip), "warning");
        denyKitchen(socket, "wrong");
        return;
    }
    fails.clear();
    guests.remove(socket);
    // Anche la cassa dimostra di conoscere il codice; da qui in poi è tutto cifrato
    socket->write(QJsonDocument(QJsonObject{{"type", "welcome"},
                                            {"proof", KitchenLink::proof(kitchenMaster, "cassa", nonce, kitchenNonce)}})
                      .toJson(QJsonDocument::Compact) + '\n');
    channels.insert(socket, KitchenLink::Channel(kitchenMaster, nonce, kitchenNonce, true));
    kitchens.append(socket);
    sendTo(socket, snapshotMessage());
    updateKitchenPill();
}

void CashWindow::openKitchenCode() {
    QDialog d(this);
    d.setWindowTitle("Codice cucina");
    d.setMinimumWidth(460);
    auto *v = new QVBoxLayout(&d);
    v->setContentsMargins(24, 22, 24, 20);
    v->setSpacing(10);
    auto *title = new QLabel("Codice di accesso alla cucina");
    title->setProperty("role", "h1");
    auto *sub = new QLabel("Chi apre lo schermo cucina deve scrivere questo codice. Senza, la cassa non invia "
                           "nessun ordine, anche se il computer è sulla stessa rete. Comunicalo solo a chi "
                           "lavora in cucina.");
    sub->setProperty("role", "muted");
    sub->setWordWrap(true);
    auto *codeLabel = new QLabel(KitchenLink::displayCode(kitchenCode));
    codeLabel->setAlignment(Qt::AlignCenter);
    codeLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    codeLabel->setStyleSheet("font-size: 32px; font-weight: 700; letter-spacing: 4px; padding: 10px;");
    auto *change = new QPushButton("Genera un nuovo codice…");
    auto *close = new QPushButton("Chiudi");
    close->setProperty("variant", "primary");
    auto *row = new QHBoxLayout;
    row->addWidget(change);
    row->addStretch();
    row->addWidget(close);
    v->addWidget(title);
    v->addWidget(sub);
    v->addWidget(codeLabel);
    v->addLayout(row);
    connect(close, &QPushButton::clicked, &d, &QDialog::accept);
    connect(change, &QPushButton::clicked, &d, [&] {
        if (QMessageBox::question(&d, "Nuovo codice",
                                  "Vuoi generare un nuovo codice?\n\nGli schermi cucina già collegati dovranno "
                                  "rientrare con il nuovo codice.",
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
        createKitchenCode();
        codeLabel->setText(KitchenLink::displayCode(kitchenCode));
        const auto current = kitchens;
        for (auto *s : current) s->abort();   // il vecchio codice non vale più
    });
    d.exec();
}

void CashWindow::handleKitchenMessage(QTcpSocket *socket, const QJsonObject &message) {
    const QString type = message["type"].toString();
    if (type == "ping") return;
    if (type == "hello") {   // postazione scelta sullo schermo cucina
        QString station = message["station"].toString().left(40);
        station.remove('<');   // finisce in suggerimenti e finestre che interpretano l'HTML
        socket->setProperty("station", station);
        updateKitchenPill();
        return;
    }

    // Il menu si modifica solo dalla cassa: eventuali richieste "addProduct" vengono ignorate.
    // Dalla cucina: piatto esaurito / di nuovo disponibile
    if (type == "setAvailable") {
        const QString name = message["name"].toString();
        const QString area = message["area"].toString();
        const bool available = message["available"].toBool(true);
        for (auto &p : menu) {
            if (p.name != name || p.area != area) continue;
            if (p.available == available) return;
            p.available = available;
            menuChanged();
            showMessage(available ? QString("\"%1\" è di nuovo disponibile").arg(name)
                                  : QString("La cucina segnala: \"%1\" ESAURITO").arg(name),
                        available ? "important" : "warning");
            return;
        }
        return;
    }

    // Spunte fatte offline su una giornata ormai chiusa: le ignoriamo
    if (message.contains("session") && message["session"].toString() != sessionId) return;

    Order *o = findOrder(message["number"].toInt());
    if (!o) return;
    const bool wasReady = o->isAllDone();
    if (!Model::applyKitchenOp(orders, message)) return;

    if (!wasReady && o->isAllDone() && o->isOpen()) {
        showMessage(QString("Ordine n° %1 PRONTO").arg(o->number), "important");
        QApplication::beep();
    }
    ordersChanged();
}

QByteArray CashWindow::snapshotMessage() const {
    // Inviamo tutti gli ordini ancora da preparare + gli ultimi 150 conclusi
    // (per la scheda "Completati" in cucina): il messaggio resta leggero anche a fine serata.
    QJsonArray arr;
    QList<const Order *> rest;
    for (const auto &o : orders) {
        if (o.isOpen() && !o.isAllDone()) arr.append(Model::orderToJson(o));
        else rest << &o;
    }
    for (int i = qMax(0, int(rest.size()) - 150); i < rest.size(); ++i) arr.append(Model::orderToJson(*rest[i]));

    // Anche il menu: la cucina lo usa per i reparti e per aggiungere piatti
    QJsonArray menuJson;
    for (const auto &p : menu) menuJson.append(Model::productToJson(p));

    const QJsonObject message{{"type", "orders"},
                              {"project", currentProject},
                              {"session", sessionId},
                              {"serverTime", QDateTime::currentDateTime().toString(Qt::ISODateWithMs)},
                              {"menu", menuJson},
                              {"orders", arr}};
    return QJsonDocument(message).toJson(QJsonDocument::Compact);
}

void CashWindow::broadcast() {
    const QByteArray message = snapshotMessage();
    for (auto *socket : kitchens) sendTo(socket, message);
}

void CashWindow::sendHeartbeat() {
    const QByteArray ping("{\"type\":\"ping\"}");
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const auto current = kitchens;  // copia: abort() può modificare la lista
    for (auto *socket : current) {
        if (now - socket->property("lastRx").toLongLong() > 12000) {
            socket->abort();   // schermo spento o rete caduta: lo togliamo dalla lista
            continue;
        }
        sendTo(socket, ping);
    }

    // Annuncio UDP: permette alla cucina di trovare la cassa senza scrivere l'IP
    const QByteArray announce = QJsonDocument(QJsonObject{{"app", "SagraOrdini"},
                                                          {"port", int(Net::TcpPort)},
                                                          {"project", currentProject}})
                                    .toJson(QJsonDocument::Compact);
    QSet<QString> sent;
    auto announceTo = [&](const QHostAddress &address) {
        if (address.isNull() || sent.contains(address.toString())) return;
        sent.insert(address.toString());
        beacon.writeDatagram(announce, address, Net::DiscoveryPort);
    };
    announceTo(QHostAddress(QHostAddress::LocalHost));
    announceTo(QHostAddress(QHostAddress::Broadcast));
    for (const auto &iface : QNetworkInterface::allInterfaces()) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning) ||
            !(flags & QNetworkInterface::CanBroadcast) || (flags & QNetworkInterface::IsLoopBack))
            continue;
        for (const auto &entry : iface.addressEntries())
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol) announceTo(entry.broadcast());
    }
}

void CashWindow::updateKitchenPill() {
    const int n = int(kitchens.size());
    QStringList who;
    for (auto *s : kitchens) {
        const QString station = s->property("station").toString();
        who << QString("%1 — %2").arg(QHostAddress(s->peerAddress().toIPv4Address()).toString(),
                                     station.isEmpty() ? "tutte le postazioni" : station);
    }
    kitchenPill->setText(n == 0 ? QString("●  Nessuna cucina collegata")
                                : n == 1 ? QString("●  1 schermo cucina")
                                         : QString("●  %1 schermi cucina").arg(n));
    kitchenPill->setToolTip(n == 0 ? QString("Avvia l'app in modalità cucina sugli altri PC della stessa rete")
                                   : who.join("\n"));
    kitchenPill->setProperty("state", n == 0 ? "bad" : "ok");
    Theme::repolish(kitchenPill);
}

QStringList CashWindow::localAddresses() const {
    QStringList list;
    for (const auto &address : QNetworkInterface::allAddresses())
        if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback())
            list << address.toString();
    if (list.isEmpty()) list << "127.0.0.1";
    return list;
}

// ===========================================================================
// Modalità modifica del menu (direttamente sulla pagina della cassa)
// ===========================================================================
bool CashWindow::ensureAdmin() {
    // Chi ha fatto l'accesso con l'account della sagra può modificare il menu
    return m_isAdmin;
}

void CashWindow::setEditMode(bool on) {
    if (on && !ensureAdmin()) return;
    editMode = on;
    editBar->setVisible(on);
    cartCard->setEnabled(!on);   // durante la modifica non si vende
    tabOrdini->setEnabled(!on);
    rebuildAreaBar();
    rebuildProducts();
    if (on && menu.isEmpty()) QTimer::singleShot(0, this, [this] { newArea(); });
}

void CashWindow::updateEditBar() {
    if (!editAreaLabel) return;
    if (currentArea.isEmpty()) {
        editAreaLabel->setText("<b>Modalità modifica</b> — crea il primo reparto con «+ Nuovo reparto».");
    } else {
        editAreaLabel->setText(QString("<b>Modalità modifica</b> — reparto <b>%1</b>: tocca un piatto per cambiarlo, "
                                       "trascinalo per spostarlo, usa «+ Aggiungi» per inserirne uno nuovo.")
                                   .arg(currentArea.toHtmlEscaped()));
    }
}

bool CashWindow::productDialog(Product &p, bool isNew, bool *removeRequested) {
    if (removeRequested) *removeRequested = false;

    QDialog d(this);
    d.setWindowTitle(isNew ? "Nuovo piatto" : "Modifica piatto");
    d.setMinimumWidth(460);
    auto *v = new QVBoxLayout(&d);
    v->setContentsMargins(24, 22, 24, 22);
    v->setSpacing(10);
    auto *title = new QLabel(isNew ? "Nuovo piatto" : "Modifica piatto");
    title->setProperty("role", "h1");
    v->addWidget(title);

    auto *form = new QFormLayout;
    form->setSpacing(12);
    auto *area = new QComboBox;
    area->setEditable(true);
    QStringList areas = areasInMenuOrder();
    for (const QString &def : {QString("Griglia"), QString("Cucina"), QString("Bar")})
        if (!areas.contains(def, Qt::CaseInsensitive)) areas << def;
    area->addItems(areas);
    area->setCurrentText(p.area);
    area->lineEdit()->setPlaceholderText("es. Griglia, Bar, Dolci…");
    auto *name = new QLineEdit(p.name);
    name->setPlaceholderText("es. Bistecca, Birra media…");
    auto *price = new QDoubleSpinBox;
    price->setRange(0, 999.99);
    price->setDecimals(2);
    price->setSuffix(" €");
    price->setSingleStep(0.5);
    price->setValue(p.price);
    auto *meat = new QLineEdit(Model::meatToText(p.meat));
    meat->setPlaceholderText("facoltativo, es. Salsicce=2");
    auto *available = new QCheckBox("Disponibile (togli la spunta se è esaurito)");
    available->setChecked(p.available);
    form->addRow("Reparto:", area);
    form->addRow("Nome:", name);
    form->addRow("Prezzo:", price);
    form->addRow("Carne:", meat);
    form->addRow("", available);
    v->addLayout(form);

    auto *error = new QLabel;
    error->setObjectName("ErrorText");
    error->hide();
    v->addWidget(error);

    auto *buttons = new QHBoxLayout;
    if (!isNew) {
        auto *del = new QPushButton("Elimina piatto");
        del->setProperty("variant", "danger");
        del->setAutoDefault(false);
        connect(del, &QPushButton::clicked, &d, [&] {
            if (QMessageBox::question(&d, "Elimina", QString("Eliminare \"%1\" dal menu?").arg(p.name),
                                      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
                if (removeRequested) *removeRequested = true;
                d.accept();
            }
        });
        buttons->addWidget(del);
    }
    buttons->addStretch();
    auto *cancel = new QPushButton("Annulla");
    cancel->setProperty("variant", "ghost");
    cancel->setAutoDefault(false);
    auto *save = new QPushButton(isNew ? "Aggiungi" : "Salva");
    save->setProperty("variant", "primary");
    save->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    v->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
    connect(save, &QPushButton::clicked, &d, [&] {
        const QString a = area->currentText().trimmed();
        const QString n = name->text().trimmed();
        if (a.isEmpty() || n.isEmpty()) {
            error->setText(a.isEmpty() ? "Scegli o scrivi il reparto." : "Scrivi il nome del piatto.");
            error->show();
            return;
        }
        for (const auto &m : menu) {
            if (m.area == a && m.name.compare(n, Qt::CaseInsensitive) == 0 &&
                (isNew || m.name != p.name || m.area != p.area)) {
                error->setText(QString("\"%1\" esiste già nel reparto %2.").arg(n, a));
                error->show();
                return;
            }
        }
        d.accept();
    });

    (p.area.isEmpty() ? static_cast<QWidget *>(area) : static_cast<QWidget *>(name))->setFocus();
    if (d.exec() != QDialog::Accepted) return false;
    if (removeRequested && *removeRequested) return true;

    p.area = area->currentText().trimmed();
    p.name = name->text().trimmed();
    p.price = price->value();
    p.meat = Model::meatFromText(meat->text());
    p.available = available->isChecked();
    return true;
}

void CashWindow::addProductInArea(const QString &area) {
    Product p;
    p.area = area;
    if (!productDialog(p, true, nullptr)) return;
    // Il nuovo piatto va in fondo al suo reparto (o in fondo al menu se il reparto è nuovo)
    int insertAt = int(menu.size());
    for (int i = 0; i < menu.size(); ++i)
        if (menu[i].area == p.area) insertAt = i + 1;
    menu.insert(insertAt, p);
    currentArea = p.area;
    menuChanged();
}

void CashWindow::editProduct(int menuIndex) {
    if (menuIndex < 0 || menuIndex >= menu.size()) return;
    Product p = menu[menuIndex];
    const QString oldArea = p.area;
    bool remove = false;
    if (!productDialog(p, false, &remove)) return;
    if (remove) {
        menu.removeAt(menuIndex);
    } else if (p.area != oldArea) {
        // cambiato reparto: lo spostiamo in fondo al nuovo reparto
        menu.removeAt(menuIndex);
        int insertAt = int(menu.size());
        for (int i = 0; i < menu.size(); ++i)
            if (menu[i].area == p.area) insertAt = i + 1;
        menu.insert(insertAt, p);
        currentArea = p.area;
    } else {
        menu[menuIndex] = p;
    }
    menuChanged();
}

void CashWindow::dropTile(int from, const QPoint &pos) {
    // posizioni nel menu dei piatti del reparto visibile
    QList<int> positions;
    for (int i = 0; i < menu.size(); ++i)
        if (menu[i].area == currentArea) positions << i;
    if (from < 0 || from >= positions.size()) return;

    // dove è stata rilasciata la tessera?
    int to = int(positions.size());
    for (auto *tile : tiles) {
        const QRect g = tile->geometry();
        if (g.contains(pos)) {
            to = tile->areaIndex() + (pos.x() > g.center().x() ? 1 : 0);
            break;
        }
    }
    if (to > from) --to;   // l'elemento tolto sposta in su quelli dopo
    to = qBound(0, to, int(positions.size()) - 1);
    if (to == from) return;

    QList<Product> items;
    for (int i : positions) items << menu[i];
    items.move(from, to);
    for (int k = 0; k < positions.size(); ++k) menu[positions[k]] = items[k];
    menuChanged();
}

void CashWindow::newArea() {
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Nuovo reparto",
                                               "Nome del reparto (es. Griglia, Bar, Dolci).\n"
                                               "Subito dopo inserisci il suo primo piatto:",
                                               QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty()) return;
    addProductInArea(name);
}

void CashWindow::moveCurrentArea(int delta) {
    QStringList areas = areasInMenuOrder();
    const int i = int(areas.indexOf(currentArea));
    const int j = i + delta;
    if (i < 0 || j < 0 || j >= areas.size()) return;
    areas.swapItemsAt(i, j);
    QList<Product> reordered;
    for (const QString &a : areas)
        for (const auto &p : menu)
            if (p.area == a) reordered << p;
    menu = reordered;
    menuChanged();
}

void CashWindow::renameCurrentArea() {
    if (currentArea.isEmpty()) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Rinomina reparto", "Nuovo nome del reparto:",
                                               QLineEdit::Normal, currentArea, &ok).trimmed();
    if (!ok || name.isEmpty() || name == currentArea) return;
    for (auto &p : menu)
        if (p.area == currentArea) p.area = name;
    currentArea = name;
    menuChanged();
}

void CashWindow::deleteCurrentArea() {
    if (currentArea.isEmpty()) return;
    int count = 0;
    for (const auto &p : menu)
        if (p.area == currentArea) ++count;
    if (QMessageBox::warning(this, "Elimina reparto",
                             QString("Eliminare il reparto \"%1\" e i suoi %2 piatti dal menu?\n\n"
                                     "Gli ordini già fatti non vengono toccati.").arg(currentArea).arg(count),
                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    QList<Product> kept;
    for (const auto &p : menu)
        if (p.area != currentArea) kept << p;
    menu = kept;
    currentArea.clear();
    menuChanged();
}

// ===========================================================================
// Archivi creati prima degli account: si spostano nella cartella dell'account
// ===========================================================================
void CashWindow::migrateLegacyArchives(const QString &base) {
    QDir root(base);
    QStringList legacy;
    for (const QString &d : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!QDir(root.filePath(d) + "/.data").exists()) continue;   // non è un archivio
        QFile owner(root.filePath(d) + "/.data/owner");
        if (owner.exists()) continue;                                  // già di qualcuno
        legacy << d;
    }
    if (legacy.isEmpty()) return;

    if (QMessageBox::question(this, "Archivi esistenti",
                              QString("Ho trovato %1 archivi creati prima degli account:\n\n%2\n\n"
                                      "Vuoi spostarli nel tuo account? Da quel momento i loro dati saranno "
                                      "cifrati e visibili solo a te.")
                                  .arg(legacy.size())
                                  .arg(legacy.join(", ")),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) != QMessageBox::Yes)
        return;

    QStringList failed;
    for (const QString &d : legacy) {
        const QString target = baseArchivePath + "/" + d;
        if (QDir(target).exists() || !QDir().rename(root.filePath(d), target)) failed << d;
    }
    if (!failed.isEmpty())
        QMessageBox::warning(this, "Archivi esistenti",
                             QString("Non è stato possibile spostare: %1").arg(failed.join(", ")));
}
