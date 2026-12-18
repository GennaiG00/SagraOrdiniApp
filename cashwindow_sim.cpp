// Prova di carico: simula due giornate di sagra (1000 ordini) per vedere come si comporta
// la cassa "a lungo andare": salvataggi cifrati, invio alla cucina, tabella ordini, PDF, chiusura di fine giornata.
// Si usa dal menu ☰ → "Prova di carico…", ma SOLO in un archivio il cui nome contiene "prova", "test" o "simulazione".
#include "cashwindow.h"
#include "crypto.h"
#include "product.h"
#include "qrorder.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageBox>
#include <QProgressDialog>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <cmath>

namespace {

struct Stat {
    double sum = 0, max = 0;
    int n = 0;
    void add(double ms) {
        sum += ms;
        max = qMax(max, ms);
        ++n;
    }
    double avg() const { return n ? sum / n : 0.0; }
    QString text() const { return QString("media %1 ms, massimo %2 ms (%3 misure)").arg(avg(), 0, 'f', 1).arg(max, 0, 'f', 1).arg(n); }
};

struct DayResult {
    QString label;
    int orders = 0, cancelled = 0, portions = 0;
    double revenue = 0;
    QMap<QString, int> sold;
};

QList<Product> sampleMenu() {
    struct Row { const char *area; const char *name; double price; };
    static const Row rows[] = {
        {"Cucina", "Pasta al ragù", 8.0},          {"Cucina", "Gnocchi al pomodoro", 7.0},
        {"Cucina", "Lasagne", 8.5},                {"Cucina", "Zuppa di farro", 6.0},
        {"Cucina", "Tagliatelle ai funghi", 9.0},  {"Cucina", "Ribollita", 7.0},
        {"Griglia", "Bistecca", 14.0},             {"Griglia", "Salsiccia", 7.0},
        {"Griglia", "Costine", 10.0},              {"Griglia", "Pollo alla griglia", 9.0},
        {"Griglia", "Rosticciana", 10.0},          {"Griglia", "Hamburger", 8.0},
        {"Contorni", "Patatine fritte", 3.5},      {"Contorni", "Insalata mista", 3.0},
        {"Contorni", "Fagioli all'uccelletto", 3.5}, {"Contorni", "Verdure grigliate", 4.0},
        {"Bar", "Acqua", 1.0},                     {"Bar", "Vino rosso (calice)", 2.5},
        {"Bar", "Birra media", 4.0},               {"Bar", "Birra piccola", 3.0},
        {"Bar", "Coca-Cola", 2.5},                 {"Bar", "Caffè", 1.2},
        {"Bar", "Amaro", 3.0},                     {"Dolci", "Tiramisù", 4.0},
        {"Dolci", "Panna cotta", 3.5},             {"Dolci", "Crostata", 3.0},
        {"Dolci", "Cantucci e vin santo", 4.5},
    };
    QList<Product> out;
    for (const auto &r : rows) {
        Product p;
        p.area = r.area;
        p.name = QString::fromUtf8(r.name);
        p.price = r.price;
        out << p;
    }
    return out;
}

double gauss(QRandomGenerator &rng) {   // Box-Muller
    const double u1 = qMax(1e-9, rng.generateDouble()), u2 = rng.generateDouble();
    return std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * M_PI * u2);
}

} // namespace

void CashWindow::runSimulation() {
    if (currentProject.isEmpty()) return;

    static const QRegularExpression allowed("prova|test|simulaz", QRegularExpression::CaseInsensitiveOption);
    if (!allowed.match(currentProject).hasMatch()) {
        QMessageBox::information(this, "Prova di carico",
                                 "Per non sporcare i dati veri, la prova si fa solo in un archivio il cui nome contiene "
                                 "«prova», «test» o «simulazione».\n\nCrea un nuovo archivio (Menu ☰ → Cambia archivio), "
                                 "per esempio «Prova simulazione», e rilancia da lì.");
        return;
    }
    if (!orders.isEmpty()) {
        QMessageBox::information(this, "Prova di carico",
                                 "L'archivio ha già ordini di oggi. Fai la chiusura di cassa (o usa un archivio vuoto) e riprova.");
        return;
    }
    if (QMessageBox::question(this, "Prova di carico",
                              QString("Verranno creati 1000 ordini finti in due giornate (500 + 500) nell'archivio «%1».\n\n"
                                      "• La prima giornata viene chiusa come a fine serata (PDF di riepilogo e storico).\n"
                                      "• La seconda resta aperta, con gli ultimi ordini ancora in preparazione.\n\n"
                                      "Se una cucina è collegata, vedrà passare gli ordini. Può richiedere qualche minuto. Procedo?")
                                  .arg(currentProject),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;

    // ---- menu: se è vuoto se ne crea uno di esempio, altrimenti si usa quello dell'archivio ----
    if (menu.isEmpty()) {
        menu = sampleMenu();
        menuChanged();
    }
    QStringList areas;
    for (const auto &p : menu)
        if (!areas.contains(p.area)) areas << p.area;

    QRandomGenerator rng(20261118);   // sempre gli stessi ordini: i risultati sono confrontabili tra una prova e l'altra

    // Popolarità dei piatti: pochi molto richiesti, molti meno (come nelle sagre vere)
    QHash<QString, QList<int>> byArea;
    for (int i = 0; i < menu.size(); ++i) byArea[menu[i].area] << i;
    QVector<double> weight(menu.size(), 1.0);
    for (auto it = byArea.begin(); it != byArea.end(); ++it) {
        QList<int> idx = it.value();
        for (int i = idx.size() - 1; i > 0; --i) std::swap(idx[i], idx[int(rng.bounded(i + 1))]);
        for (int rank = 0; rank < idx.size(); ++rank) weight[idx[rank]] = 1.0 / std::pow(rank + 1.0, 0.8);
    }
    auto areaProbability = [](const QString &area, int position) {
        const QString a = area.toLower();
        if (a.contains("bar")) return 0.8;
        if (a.contains("dolc")) return 0.28;
        if (a.contains("contorn")) return 0.45;
        return qMax(0.35, 0.8 - 0.1 * position);
    };
    auto pickFrom = [&](const QString &area, QSet<int> &used) -> int {
        const QList<int> idx = byArea.value(area);
        double total = 0;
        for (int i : idx) if (!used.contains(i)) total += weight[i];
        if (total <= 0) return -1;
        double r = rng.generateDouble() * total;
        for (int i : idx) {
            if (used.contains(i)) continue;
            r -= weight[i];
            if (r <= 0) return i;
        }
        return idx.last();
    };

    // ---- una giornata: genera e inserisce N ordini passo passo, come farebbe la cassa ----
    Stat saveStat, sendStat, tableStat, pdfStat;
    qint64 maxSnapshot = 0;
    int qrOk = 0, qrFail = 0;
    QProgressDialog progress("Simulazione in corso…", "Interrompi", 0, 1000, this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    bool aborted = false;
    int done = 0;

    auto runDay = [&](const QDate &date, bool twoPeaks, const QString &label, bool keepOpenTail) -> DayResult {
        const int N = 500;
        DayResult res;
        res.label = label;

        // orari di arrivo: picchi a pranzo e/o a cena
        QList<qint64> times;
        for (int i = 0; i < N; ++i) {
            double minute;
            if (twoPeaks && rng.generateDouble() < 0.55) minute = 13 * 60 + gauss(rng) * 32;
            else minute = 20 * 60 + 10 + gauss(rng) * (twoPeaks ? 45 : 55);
            minute = qBound(twoPeaks ? 12.0 * 60 : 18.5 * 60, minute, 23.0 * 60);
            times << qint64(minute * 60);
        }
        std::sort(times.begin(), times.end());

        for (int i = 0; i < N && !aborted; ++i) {
            Order o;
            o.number = i + 1;
            o.created = QDateTime(date, QTime(0, 0)).addSecs(times[i]);

            // righe: per ogni reparto, con una certa probabilità, 1-3 piatti diversi
            QSet<int> used;
            for (int a = 0; a < areas.size(); ++a) {
                if (rng.generateDouble() > areaProbability(areas[a], a)) continue;
                const int k = 1 + (rng.generateDouble() < 0.25) + (rng.generateDouble() < 0.08);
                for (int j = 0; j < k; ++j) {
                    const int idx = pickFrom(areas[a], used);
                    if (idx < 0) break;
                    used << idx;
                    OrderLine l = Model::lineFromProduct(menu[idx], 1 + (rng.generateDouble() < 0.30) + 2 * (rng.generateDouble() < 0.10));
                    o.lines << l;
                }
            }
            if (o.lines.isEmpty()) {
                const int idx = int(rng.bounded(menu.size()));
                o.lines << Model::lineFromProduct(menu[idx], 1);
            }
            if (rng.generateDouble() < 0.08) {   // tavolata: più porzioni, più piatti
                for (auto &l : o.lines) l.qty = qMin(12, l.qty * (2 + int(rng.bounded(3))));
            }
            const double r = rng.generateDouble();
            if (r < 0.30) o.note = QString("Tavolo %1").arg(1 + int(rng.bounded(40)));
            else if (r < 0.38) o.note = QString("Mario n. %1").arg(1 + int(rng.bounded(99)));
            else if (r < 0.42) o.note = "senza cipolla";

            // stato: quasi tutti consegnati; ~3% annullati; in coda alla giornata aperta restano ordini in preparazione
            const bool tail = keepOpenTail && i >= N - 30;
            if (!tail && rng.generateDouble() < 0.03) {
                o.state = "cancelled";
            } else if (!tail) {
                o.state = "delivered";
                for (auto &l : o.lines) l.done = l.qty;
            } else if (i >= N - 12) {   // ultimi: in cucina adesso
                o.state = "open";
                if (i < N - 4)
                    for (auto &l : o.lines) l.done = (rng.generateDouble() < 0.5) ? l.qty : int(rng.bounded(l.qty + 1));
            } else {                    // pronti ma non ancora consegnati
                o.state = "open";
                for (auto &l : o.lines) l.done = l.qty;
            }

            orders.append(o);
            nextNumber = o.number + 1;

            // lo stesso lavoro di confirm(): salva (cifrato), invia alla cucina
            QElapsedTimer t;
            t.start();
            saveOrders();
            saveStat.add(t.nsecsElapsed() / 1e6);
            t.restart();
            broadcast();
            sendStat.add(t.nsecsElapsed() / 1e6);

            if (i % 25 == 0) {
                maxSnapshot = qMax<qint64>(maxSnapshot, snapshotMessage().size());
                t.restart();
                refreshOrdersTable();
                tableStat.add(t.nsecsElapsed() / 1e6);
            }
            if (i % 10 == 0) {   // un PDF scontrino ogni 10 ordini (senza aprirlo)
                t.restart();
                printReceipt(o, false);
                pdfStat.add(t.nsecsElapsed() / 1e6);
            }
            if (i % 10 == 3) {   // ordini arrivati dal QR del cliente: andata e ritorno del formato
                QStringList parts;
                QStringList items;
                for (const auto &l : o.lines)
                    for (int m = 0; m < menu.size(); ++m)
                        if (menu[m].name == l.name && menu[m].area == l.area) {
                            items << QString("%1x%2").arg(m).arg(l.qty);
                            break;
                        }
                const QString payload = "SGR1" + QrOrder::menuHash(menu) +
                                        QString::fromLatin1(QString("Cliente %1\n%2\n%3").arg(i).arg(i % 40 + 1).arg(items.join(","))
                                                                .toUtf8().toHex());
                QrOrder::Scanned s;
                QString err;
                if (QrOrder::parseOrder(payload, menu, &s, &err) && s.items.size() == o.lines.size()) ++qrOk;
                else ++qrFail;
            }

            if (o.state != "cancelled") {
                ++res.orders;
                for (const auto &l : o.lines) {
                    res.revenue += l.total();
                    res.portions += l.qty;
                    res.sold[l.name] += l.qty;
                }
            } else {
                ++res.cancelled;
            }

            ++done;
            if (i % 5 == 0) {
                progress.setValue(done);
                progress.setLabelText(QString("%1: ordine %2 di %3…").arg(label).arg(i + 1).arg(N));
                QApplication::processEvents();
                if (progress.wasCanceled()) aborted = true;
            }
        }
        return res;
    };

    QElapsedTimer total;
    total.start();
    const QDate today = QDate::currentDate();

    // Giornata 1 (sera) → chiusura vera di fine giornata, senza finestre
    DayResult d1 = runDay(today.addDays(-1), false, "Giornata 1", false);
    qint64 closeMs = 0;
    if (!aborted) {
        QElapsedTimer t;
        t.start();
        simNow = QDateTime(today.addDays(-1), QTime(23, 20));
        simSilent = true;
        closeCash();
        simSilent = false;
        simNow = QDateTime();
        closeMs = t.elapsed();
    }
    // Giornata 2 (pranzo e cena) → resta aperta
    DayResult d2;
    if (!aborted) d2 = runDay(today, true, "Giornata 2", true);
    progress.setValue(1000);

    // ---- controlli finali ----
    const qint64 totalMs = total.elapsed();
    const QByteArray raw = DataStore::read(QString("%1/orders.json").arg(getHiddenDataPath()));
    const QJsonArray saved = QJsonDocument::fromJson(raw).array();
    double savedRevenue = 0, memRevenue = 0;
    int savedCancelled = 0;
    QSet<int> numbers;
    bool duplicates = false;
    for (const auto &v : saved) {
        const Order o = Model::orderFromJson(v.toObject());
        if (numbers.contains(o.number)) duplicates = true;
        numbers << o.number;
        if (o.state == "cancelled") ++savedCancelled;
        else savedRevenue += o.total();
    }
    int memCancelled = 0;
    for (const auto &o : orders) {
        if (o.state == "cancelled") ++memCancelled;
        else memRevenue += o.total();
    }
    const bool persistedOk = saved.size() == orders.size() && qAbs(savedRevenue - memRevenue) < 0.005 &&
                             savedCancelled == memCancelled && !duplicates;

    const QDir hist(getHiddenDataPath() + "/storico");
    qint64 histBytes = 0;
    for (const auto &f : hist.entryInfoList(QDir::Files)) histBytes += f.size();
    const int pdfReports = QDir(getProjectPath() + "/Riepiloghi").entryList({"*.pdf"}, QDir::Files).size();
    int receipts = 0;
    const QDir rc(getProjectPath() + "/Scontrini");
    for (const auto &sub : rc.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        receipts += QDir(rc.filePath(sub)).entryList({"*.pdf"}, QDir::Files).size();

    auto day = [](const DayResult &d) {
        return QString("%1: %2 ordini (+%3 annullati), %4 porzioni, incasso %5, %6 piatti diversi venduti")
            .arg(d.label).arg(d.orders).arg(d.cancelled).arg(d.portions).arg(Model::euro(d.revenue)).arg(d.sold.size());
    };
    auto top = [](const DayResult &d) {
        QList<QPair<int, QString>> v;
        for (auto it = d.sold.cbegin(); it != d.sold.cend(); ++it) v << qMakePair(it.value(), it.key());
        std::sort(v.begin(), v.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        QStringList out;
        for (int i = 0; i < qMin(3, int(v.size())); ++i) out << QString("%1 (%2)").arg(v[i].second).arg(v[i].first);
        return out.join(", ");
    };

    QString report;
    report += aborted ? "PROVA INTERROTTA — risultati parziali\n\n" : "PROVA DI CARICO — 1000 ordini in 2 giornate\n\n";
    report += day(d1) + "\n  più venduti: " + top(d1) + "\n";
    report += day(d2) + "\n  più venduti: " + top(d2) + "\n\n";
    report += "TEMPI (più sono bassi, meglio è)\n";
    report += "• Salvataggio cifrato degli ordini: " + saveStat.text() + "\n";
    report += "• Invio alla cucina (messaggio + rete): " + sendStat.text() + "\n";
    report += "• Aggiornamento tabella ordini: " + tableStat.text() + "\n";
    report += "• PDF scontrino: " + pdfStat.text() + "\n";
    report += QString("• Chiusura di fine giornata (500 ordini + PDF): %1 ms\n").arg(closeMs);
    report += QString("• Durata totale della prova: %1 s\n\n").arg(totalMs / 1000.0, 0, 'f', 1);
    report += "DIMENSIONI\n";
    report += QString("• Messaggio più grande inviato alla cucina: %1 KB\n").arg(maxSnapshot / 1024.0, 0, 'f', 1);
    report += QString("• orders.json cifrato (giornata aperta): %1 KB\n")
                  .arg(QFileInfo(getHiddenDataPath() + "/orders.json").size() / 1024.0, 0, 'f', 1);
    report += QString("• Storico archiviato: %1 KB — PDF di chiusura: %2 — scontrini PDF: %3\n\n")
                  .arg(histBytes / 1024.0, 0, 'f', 1).arg(pdfReports).arg(receipts);
    report += "CONTROLLI\n";
    report += QString("• Dati salvati su disco = dati in memoria (ordini, incasso, annullati, numeri unici): %1\n")
                  .arg(persistedOk ? "OK" : "ERRORE");
    report += QString("• Ordini dal QR del cliente letti correttamente: %1 su %2\n").arg(qrOk).arg(qrOk + qrFail);
    const bool slow = saveStat.max > 250 || tableStat.max > 400;
    report += slow ? "\n⚠ Qualche operazione supera i tempi comodi (salvataggio > 250 ms o tabella > 400 ms): dimmelo.\n"
                   : "\nNessuna operazione lenta: la cassa regge il carico.\n";

    QFile f(getProjectPath() + "/Simulazione_report.txt");
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) f.write(report.toUtf8());

    refreshOrdersTable();
    updateCart();
    QMessageBox box(QMessageBox::Information, "Prova di carico", report, QMessageBox::Ok, this);
    box.setTextInteractionFlags(Qt::TextSelectableByMouse);
    box.exec();
}
