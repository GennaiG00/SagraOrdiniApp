#include "menueditordialog.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QVBoxLayout>
#include <functional>

namespace {

enum Column { ColName = 0, ColPrice, ColArea, ColMeat, ColAvail };

// Editor a tendina (modificabile) per la colonna "Area": propone le aree già usate
class AreaDelegate : public QStyledItemDelegate {
public:
    using Provider = std::function<QStringList()>;
    AreaDelegate(Provider provider, QObject *parent) : QStyledItemDelegate(parent), m_provider(std::move(provider)) {}

    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &) const override {
        auto *combo = new QComboBox(parent);
        combo->setEditable(true);
        combo->addItems(m_provider());
        return combo;
    }
    void setEditorData(QWidget *editor, const QModelIndex &index) const override {
        static_cast<QComboBox *>(editor)->setCurrentText(index.data().toString());
    }
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override {
        model->setData(index, static_cast<QComboBox *>(editor)->currentText().trimmed());
    }

private:
    Provider m_provider;
};

double parsePrice(const QString &text, bool *ok) {
    QString t = text.trimmed();
    t.remove("€").remove(' ');
    t.replace(',', '.');
    if (t.isEmpty()) { *ok = true; return 0.0; }
    return t.toDouble(ok);
}

} // namespace

MenuEditorDialog::MenuEditorDialog(const QList<Product> &menu, QWidget *parent) : QDialog(parent) {
    setWindowTitle("Modifica menu");
    resize(920, 640);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(22, 22, 22, 22);
    v->setSpacing(12);

    auto *title = new QLabel("Menu dei piatti");
    title->setProperty("role", "h1");
    auto *sub = new QLabel("Doppio clic su una cella per modificarla.  L'ordine delle righe è l'ordine dei bottoni in cassa; "
                           "l'area decide la scheda in cassa e la postazione in cucina.  "
                           "Carne (facoltativo): es. Salsicce=2, Rosticciana=1");
    sub->setProperty("role", "muted");
    sub->setWordWrap(true);
    v->addWidget(title);
    v->addWidget(sub);

    auto *tools = new QHBoxLayout;
    tools->setSpacing(8);
    auto *addBtn = new QPushButton("+  Nuovo piatto");
    addBtn->setProperty("variant", "primary");
    auto *dupBtn = new QPushButton("Duplica");
    auto *delBtn = new QPushButton("Elimina");
    delBtn->setProperty("variant", "danger");
    auto *upBtn = new QPushButton("↑  Su");
    auto *downBtn = new QPushButton("↓  Giù");
    tools->addWidget(addBtn);
    tools->addWidget(dupBtn);
    tools->addWidget(delBtn);
    tools->addStretch();
    tools->addWidget(upBtn);
    tools->addWidget(downBtn);
    v->addLayout(tools);

    table = new QTableWidget(0, 5);
    table->setHorizontalHeaderLabels({"Piatto", "Prezzo (€)", "Reparto", "Carne (facoltativo)", "Disponibile"});
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setDefaultSectionSize(44);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed |
                           QAbstractItemView::AnyKeyPressed);
    auto *h = table->horizontalHeader();
    h->setSectionResizeMode(ColName, QHeaderView::Stretch);
    h->setSectionResizeMode(ColPrice, QHeaderView::Interactive);
    h->setSectionResizeMode(ColArea, QHeaderView::Interactive);
    h->setSectionResizeMode(ColMeat, QHeaderView::Interactive);
    h->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    table->setColumnWidth(ColPrice, 120);
    table->setColumnWidth(ColArea, 200);
    table->setColumnWidth(ColMeat, 230);
    h->setSectionResizeMode(ColAvail, QHeaderView::ResizeToContents);
    table->setItemDelegateForColumn(ColArea, new AreaDelegate([this] { return knownAreas(); }, table));
    v->addWidget(table, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setText("Salva menu");
    buttons->button(QDialogButtonBox::Save)->setProperty("variant", "primary");
    buttons->button(QDialogButtonBox::Cancel)->setText("Annulla");
    v->addWidget(buttons);

    for (const auto &p : menu) addRow(p);

    connect(addBtn, &QPushButton::clicked, this, [this] {
        const int current = table->currentRow();
        Product p;
        p.area = current >= 0 ? rowProduct(current).area : knownAreas().value(0, "Cucina");
        const int row = current >= 0 ? current + 1 : table->rowCount();
        addRow(p, row);
        table->setCurrentCell(row, ColName);
        table->editItem(table->item(row, ColName));
    });
    connect(dupBtn, &QPushButton::clicked, this, [this] {
        const int row = table->currentRow();
        if (row < 0) return;
        Product p = rowProduct(row);
        p.name += " (copia)";
        addRow(p, row + 1);
        table->setCurrentCell(row + 1, ColName);
    });
    connect(delBtn, &QPushButton::clicked, this, [this] {
        const int row = table->currentRow();
        if (row < 0) return;
        table->removeRow(row);
        if (table->rowCount() > 0) table->setCurrentCell(qMin(row, table->rowCount() - 1), ColName);
    });
    connect(upBtn, &QPushButton::clicked, this, [this] { moveSelected(-1); });
    connect(downBtn, &QPushButton::clicked, this, [this] { moveSelected(+1); });

    connect(buttons, &QDialogButtonBox::accepted, this, [this, buttons] {
        // Su macOS i bottoni non prendono il focus: lo forziamo per chiudere
        // e salvare un'eventuale cella ancora in modifica.
        auto *save = buttons->button(QDialogButtonBox::Save);
        save->setFocusPolicy(Qt::StrongFocus);
        save->setFocus();
        if (collect()) accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void MenuEditorDialog::addRow(const Product &p, int at) {
    const int row = at < 0 ? table->rowCount() : at;
    table->insertRow(row);
    table->setItem(row, ColName, new QTableWidgetItem(p.name));
    auto *price = new QTableWidgetItem(QLocale(QLocale::Italian).toString(p.price, 'f', 2));
    price->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    table->setItem(row, ColPrice, price);
    table->setItem(row, ColArea, new QTableWidgetItem(p.area));
    table->setItem(row, ColMeat, new QTableWidgetItem(Model::meatToText(p.meat)));
    auto *avail = new QTableWidgetItem;
    avail->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable);
    avail->setCheckState(p.available ? Qt::Checked : Qt::Unchecked);
    table->setItem(row, ColAvail, avail);
}

Product MenuEditorDialog::rowProduct(int row) const {
    auto text = [this, row](int col) {
        const auto *item = table->item(row, col);
        return item ? item->text().trimmed() : QString();
    };
    Product p;
    bool ok = false;
    p.name = text(ColName);
    p.price = parsePrice(text(ColPrice), &ok);
    p.area = text(ColArea);
    p.meat = Model::meatFromText(text(ColMeat));
    const auto *avail = table->item(row, ColAvail);
    p.available = !avail || avail->checkState() == Qt::Checked;
    return p;
}

void MenuEditorDialog::moveSelected(int delta) {
    const int from = table->currentRow();
    const int to = from + delta;
    if (from < 0 || to < 0 || to >= table->rowCount()) return;
    for (int c = 0; c < table->columnCount(); ++c) {
        QTableWidgetItem *a = table->takeItem(from, c);
        QTableWidgetItem *b = table->takeItem(to, c);
        table->setItem(from, c, b);
        table->setItem(to, c, a);
    }
    table->setCurrentCell(to, table->currentColumn() < 0 ? 0 : table->currentColumn());
}

QStringList MenuEditorDialog::knownAreas() const {
    QStringList areas;
    for (int r = 0; r < table->rowCount(); ++r) {
        const auto *item = table->item(r, ColArea);
        const QString a = item ? item->text().trimmed() : QString();
        if (!a.isEmpty() && !areas.contains(a)) areas << a;
    }
    for (const QString &def : {QString("Cucina"), QString("Griglia"), QString("Bar")})
        if (!areas.contains(def, Qt::CaseInsensitive)) areas << def;
    return areas;
}

bool MenuEditorDialog::collect() {
    QList<Product> result;
    for (int r = 0; r < table->rowCount(); ++r) {
        auto cell = [this, r](int col) {
            const auto *item = table->item(r, col);
            return item ? item->text().trimmed() : QString();
        };
        // Righe completamente vuote: ignorate
        if (cell(ColName).isEmpty() && cell(ColArea).isEmpty() && cell(ColMeat).isEmpty() &&
            (cell(ColPrice).isEmpty() || cell(ColPrice) == "0,00"))
            continue;

        auto fail = [this, r](int col, const QString &msg) {
            table->setCurrentCell(r, col);
            QMessageBox::warning(this, "Menu", QString("Riga %1: %2").arg(r + 1).arg(msg));
            return false;
        };
        if (cell(ColName).isEmpty()) return fail(ColName, "manca il nome del piatto.");
        if (cell(ColArea).isEmpty()) return fail(ColArea, "manca l'area (es. Cucina, Griglia, Bar).");
        bool ok = false;
        const double price = parsePrice(cell(ColPrice), &ok);
        if (!ok || price < 0) return fail(ColPrice, "il prezzo non è un numero valido (es. 7,50).");

        Product p;
        p.name = cell(ColName);
        p.price = price;
        p.area = cell(ColArea);
        p.meat = Model::meatFromText(cell(ColMeat));
        const auto *avail = table->item(r, ColAvail);
        p.available = !avail || avail->checkState() == Qt::Checked;
        result << p;
    }
    m_result = result;
    return true;
}
