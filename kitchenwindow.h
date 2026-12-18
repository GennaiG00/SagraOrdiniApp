#ifndef KITCHENWINDOW_H
#define KITCHENWINDOW_H

#include <QElapsedTimer>
#include <QJsonObject>
#include <QList>
#include <QMainWindow>
#include <QSet>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>
#include "kitchenlink.h"
#include "product.h"

class QButtonGroup;
class QFrame;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

// Schermo cucina (Kitchen Display):
//  - riceve gli ordini dalla cassa in tempo reale e si ricollega da solo se la rete cade
//  - ogni ordine è una scheda; si tocca un piatto per spuntarlo come pronto
//  - le spunte tornano subito alla cassa (e agli altri schermi cucina)
//  - filtro per postazione (Griglia, Cucina, Bar...) e riepilogo "da preparare"
class KitchenWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit KitchenWindow(const QString &accessCode, QWidget *parent = nullptr);
    ~KitchenWindow() override;

signals:
    void logoutRequested();
    void menuUpdated();

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private slots:
    void tryConnect();
    void onConnected();
    void readData();
    void onDiscovery();
    void onTick();

private:
    // ---- stato ----
    QList<Order> orders;
    QList<Product> menu;              // copia del menu della cassa
    QString project;
    QString session;
    QList<QJsonObject> pendingOps;    // spunte fatte mentre la cassa non era raggiungibile
    QSet<int> knownNumbers;
    bool firstSnapshot = true;
    qint64 clockOffsetMs = 0;         // differenza orologio cassa - cucina
    QString station;                  // "" = tutte le postazioni
    QString accessCode;               // codice cucina scritto all'accesso (solo in memoria)
    bool denied = false;              // la cassa ha rifiutato il codice: niente riconnessioni
    QStringList stationAreas;
    bool showCompleted = false;
    int lastMinute = -1;
    int lastColumns = 0;
    bool rebuildPending = false;
    int lastBumped = -1;

    // ---- rete ----
    QTcpSocket *socket = nullptr;
    QUdpSocket *discovery = nullptr;
    QTimer *tick = nullptr;
    QByteArray linkSalt, linkMaster;       // chiave ricavata dal codice per la cassa trovata
    QString cashNonce, kitchenNonce;       // sfida in corso
    KitchenLink::Channel channel;          // valido solo dopo che la cassa ha dimostrato di conoscere il codice
    QByteArray cacheKey;                   // cifra la copia locale degli ordini
    QElapsedTimer lastRx, connectClock, retryClock, pingClock;
    bool autoDiscover = true;
    QString manualHost;
    QString discoveredHost;
    QString lastHost;
    QString currentHost;

    // ---- interfaccia ----
    QLabel *connPill = nullptr;
    QLabel *clockLabel = nullptr;
    QHBoxLayout *stationLayout = nullptr;
    QButtonGroup *stationGroup = nullptr;
    QFrame *banner = nullptr;
    QLabel *bannerLabel = nullptr;
    QPushButton *tabTodo = nullptr;
    QPushButton *tabDone = nullptr;
    QScrollArea *scroll = nullptr;
    QFrame *undoBar = nullptr;
    QLabel *undoLabel = nullptr;
    QTimer undoTimer;
    QLabel *summaryTitle = nullptr;
    QVBoxLayout *summaryLayout = nullptr;

    void buildUi();
    void openConnectionSettings();
    void openMenuDialog();
    bool handshake(const QJsonObject &message);
    void handleDenied(const QString &reason);
    void updateConnectionUi();
    QString targetHost() const;

    void send(const QJsonObject &message);
    void queueOp(const QJsonObject &opIn);
    void flushPending();
    void setLineDone(int number, int line, bool done);
    void setOrderDone(int number, bool done);

    void requestRebuild();
    void rebuild();
    void rebuildStations();
    void rebuildSummary();
    QWidget *makeCard(const Order &o, bool completedView);
    int ageMinutes(const Order &o) const;
    int columnsForWidth() const;
    bool lineVisible(const OrderLine &l) const { return station.isEmpty() || l.area == station; }

    void saveCache() const;
    void loadCache();
};

#endif // KITCHENWINDOW_H
