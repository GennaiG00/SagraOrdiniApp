#ifndef UIWIDGETS_H
#define UIWIDGETS_H

#include <QAbstractButton>
#include <QPoint>
#include <QWidget>
#include <functional>
#include "product.h"

// Tessera grande e colorata per un piatto nella cassa.
// Mostra nome, prezzo e un contatore di quante porzioni sono già nell'ordine.
// In modalità modifica si può trascinare per cambiarne la posizione.
class ProductTile : public QAbstractButton {
public:
    explicit ProductTile(const Product &product, QWidget *parent = nullptr);

    const Product &product() const { return m_product; }
    void setCount(int count);
    void setEditMode(bool on, int areaIndex);
    int areaIndex() const { return m_areaIndex; }

    QSize sizeHint() const override { return {180, 104}; }
    QSize minimumSizeHint() const override { return {130, 104}; }

    static const char *MimeType;

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    Product m_product;
    QColor m_color;
    int m_count = 0;
    bool m_edit = false;
    int m_areaIndex = -1;
    QPoint m_pressPos;
};

// Tessera tratteggiata "+ Aggiungi piatto" mostrata in modalità modifica
class AddTile : public QAbstractButton {
public:
    explicit AddTile(const QString &text, QWidget *parent = nullptr);
    QSize sizeHint() const override { return {180, 104}; }

protected:
    void paintEvent(QPaintEvent *event) override;
};

// Contenitore della griglia che accetta il rilascio delle tessere trascinate
class DropHost : public QWidget {
public:
    explicit DropHost(QWidget *parent = nullptr);
    std::function<void(int fromIndex, const QPoint &pos)> onDrop;

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
};

#endif // UIWIDGETS_H
