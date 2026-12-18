#ifndef CASHWINDOW_H
#define CASHWINDOW_H

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMainWindow>
#include <QSet>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>
#include "account.h"
#include "kitchenlink.h"
#include "product.h"

class QAction;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QButtonGroup;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QTableWidget;
class QVBoxLayout;
class ProductTile;
class DropHost;
class QFrame;

class CashWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit CashWindow(const Session &session, QWidget *parent = nullptr);
    ~CashWindow() override;

signals:
    void logoutRequested();

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private slots:
    void confirm();
    void openArchiveDialog();
    void closeCash();

private:
    // ---- dati ----
    bool m_isAdmin;
    Session m_session;
    QList<Product> menu;
    QList<OrderLine> cart;
    QList<Order> orders;
    int nextNumber = 1;
    QString currentProject;
    QString baseArchivePath;
    QString sessionId;
    QDateTime simNow;          // solo per la simulazione: data "finta" della chiusura
    bool simSilent = false;    // solo per la simulazione: nessuna finestra di conferma
    QString currentArea;
    bool showAllOrders = false;
    bool editMode = false;
    bool adminUnlocked = false;

    // ---- interfaccia ----
    QLabel *archiveLabel = nullptr;
    QLabel *kitchenPill = nullptr;
    QPushButton *tabCassa = nullptr;
    QPushButton *tabOrdini = nullptr;
    QStackedWidget *pages = nullptr;

    QHBoxLayout *areaBarLayout = nullptr;
    QButtonGroup *areaGroup = nullptr;
    QScrollArea *productsScroll = nullptr;
    DropHost *productsHost = nullptr;
    QPushButton *editBtn = nullptr;
    QFrame *editBar = nullptr;
    QLabel *editAreaLabel = nullptr;
    QFrame *cartCard = nullptr;
    QGridLayout *grid = nullptr;
    int gridColumns = 0;
    QList<ProductTile *> tiles;

    QLabel *cartTitle = nullptr;
    QLabel *cartCount = nullptr;
    QVBoxLayout *cartLayout = nullptr;
    QLabel *totalLabel = nullptr;
    QCheckBox *discountCheck = nullptr;       // sconto personalizzato sull'ordine in corso
    QDoubleSpinBox *discountValue = nullptr;
    QComboBox *discountUnit = nullptr;        // "%" oppure "€"
    QLabel *discountInfo = nullptr;           // "Subtotale … · Sconto −…"
    QLineEdit *noteEdit = nullptr;
    QPushButton *confirmBtn = nullptr;
    QPushButton *clearBtn = nullptr;

    QTableWidget *ordersTable = nullptr;
    QPushButton *deliverBtn = nullptr;
    QPushButton *reprintBtn = nullptr;
    QPushButton *cancelBtn = nullptr;

    QLabel *statusMsg = nullptr;
    QTimer statusTimer;

    // ---- rete ----
    QTcpServer server;
    QList<QTcpSocket *> kitchens;                 // solo schermi cucina che hanno dato il codice giusto
    QSet<QTcpSocket *> guests;                    // collegati ma senza aver ancora dato il codice
    QHash<QTcpSocket *, KitchenLink::Channel> channels;   // cifratura, una per schermo cucina
    QString kitchenCode;                          // codice di accesso alla cucina (cifrato su disco)
    QByteArray kitchenSalt;                       // cambia a ogni avvio e a ogni nuovo codice
    QByteArray kitchenMaster;                     // chiave ricavata dal codice
    QHash<QString, QList<qint64>> authFailures;   // tentativi sbagliati per indirizzo
    QUdpSocket beacon;
    QTimer heartbeat;

    // costruzione UI
    void buildUi();
    QWidget *buildTopBar();
    QWidget *buildCashPage();
    QWidget *buildOrdersPage();
    void showPage(int index);

    // cassa
    QStringList areasInMenuOrder() const;
    void rebuildAreaBar();
    void rebuildProducts();
    int columnsForWidth() const;
    void updateTileCounts();
    void updateCart();
    void addToCart(const Product &p, int qty = 1);
    double cartDiscount(double subtotal, QString *label = nullptr) const;
    void resetDiscount();
    void changeQty(int index, int delta);
    void clearCart();

    // modalità modifica del menu
    bool ensureAdmin();
    void setEditMode(bool on);
    void updateEditBar();
    bool productDialog(Product &p, bool isNew, bool *removeRequested);
    void addProductInArea(const QString &area);
    void editProduct(int menuIndex);
    void dropTile(int from, const QPoint &pos);
    void newArea();
    void moveCurrentArea(int delta);
    void renameCurrentArea();
    void deleteCurrentArea();

    // pagina ordini
    void refreshOrdersTable();
    void updateOrderButtons();
    int selectedOrderNumber() const;
    Order *findOrder(int number);
    void toggleDelivered();
    void cancelSelected();
    void reprintSelected();

    // stampa e impostazioni
    void printReceipt(const Order &o, bool openAfter = true);
    QString receiptHtml(const Order &o) const;
    void openMenuEditor();
    void menuChanged();      // salva, aggiorna la cassa e avvisa le cucine
    void changeTheme(bool professional);
    void logout();
    void openPrintSettings();
    void openHistory();
    void showConnectionInfo();
    void openKitchenCode();
    void runSimulation();      // prova di carico: 2 giorni di sagra (cashwindow_sim.cpp)
    void openCustomerQr();     // QR del menu da mostrare ai clienti
    void openScanOrder();      // lettura del QR dell'ordine con il lettore USB
    void showMessage(const QString &text, const QString &kind = QString());

    // archivio
    void setProject(const QString &projectName);
    void newSession();
    void migrateLegacyArchives(const QString &base);
    QString getProjectPath() const;
    QString getHiddenDataPath() const;
    QString kitchenCodePath() const;
    bool loadKitchenCode();                 // true = ne è stato creato uno nuovo
    void createKitchenCode();
    void deriveKitchenKey();
    void sendTo(QTcpSocket *socket, const QByteArray &json);
    void authenticateKitchen(QTcpSocket *socket, const QJsonObject &hello);
    void denyKitchen(QTcpSocket *socket, const QString &reason);
    void loadMenu();
    void saveMenu();
    void loadOrders();
    void saveOrders();
    void ordersChanged();

    // rete
    void startNetwork();
    void newKitchen();
    void handleKitchenMessage(QTcpSocket *socket, const QJsonObject &message);
    QByteArray snapshotMessage() const;
    void broadcast();
    void sendHeartbeat();
    void updateKitchenPill();
    QStringList localAddresses() const;
};

#endif // CASHWINDOW_H
