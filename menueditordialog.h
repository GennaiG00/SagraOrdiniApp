#ifndef MENUEDITORDIALOG_H
#define MENUEDITORDIALOG_H

#include <QDialog>
#include <QList>
#include "product.h"

class QTableWidget;

// Editor del menu per l'amministratore: aggiungi, modifica, duplica,
// elimina e riordina i piatti. L'ordine delle righe è l'ordine in cassa.
class MenuEditorDialog : public QDialog {
public:
    explicit MenuEditorDialog(const QList<Product> &menu, QWidget *parent = nullptr);
    QList<Product> products() const { return m_result; }

private:
    QTableWidget *table;
    QList<Product> m_result;

    void addRow(const Product &p, int at = -1);
    Product rowProduct(int row) const;
    void moveSelected(int delta);
    QStringList knownAreas() const;
    bool collect();
};

#endif // MENUEDITORDIALOG_H
