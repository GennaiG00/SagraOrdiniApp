#include "uiwidgets.h"
#include "theme.h"

#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

const char *ProductTile::MimeType = "application/x-sagra-tile";

ProductTile::ProductTile(const Product &product, QWidget *parent)
    : QAbstractButton(parent), m_product(product), m_color(Model::areaColor(product.area)) {
    setAttribute(Qt::WA_Hover);
    setCursor(product.available ? Qt::PointingHandCursor : Qt::ForbiddenCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(104);
    setEnabled(product.available);   // in modifica viene riattivata da setEditMode
    setToolTip(product.available ? QString("%1 — %2").arg(product.name, Model::euro(product.price))
                                 : QString("%1 — esaurito (segnalato dalla cucina)").arg(product.name));
}

void ProductTile::setCount(int count) {
    if (m_count == count) return;
    m_count = count;
    update();
}

void ProductTile::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const bool soldOut = !m_product.available;
    const qreal radius = Theme::variant() == Theme::Variant::Warm ? 14 : 9;
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    QPainterPath path;
    path.addRoundedRect(r, radius, radius);

    QColor bg = Theme::color("surface");
    if (soldOut) bg = Theme::color("surface3");
    else if (isDown()) bg = Theme::color("surface3");
    else if (underMouse()) bg = Theme::color("surface2");
    p.fillPath(path, bg);

    // Banda colorata del reparto a sinistra
    p.save();
    p.setClipPath(path);
    p.fillRect(QRectF(r.left(), r.top(), 6, r.height()), soldOut ? Theme::color("border2") : m_color);
    p.restore();

    // Bordo: evidenziato quando il piatto è già nell'ordine
    p.setPen(m_count > 0 ? QPen(m_color, 2.5) : QPen(Theme::color("border"), 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);

    // Nome
    QFont nameFont = font();
    nameFont.setPixelSize(17);
    nameFont.setWeight(QFont::DemiBold);
    nameFont.setStrikeOut(soldOut);
    p.setFont(nameFont);
    p.setPen(soldOut ? Theme::color("text3") : Theme::color("text"));
    const QRectF nameRect = r.adjusted(18, 14, -12, -36);
    p.drawText(nameRect, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, m_product.name);

    // Prezzo oppure "ESAURITO"
    QFont priceFont = font();
    priceFont.setPixelSize(soldOut ? 13 : 15);
    priceFont.setWeight(QFont::DemiBold);
    p.setFont(priceFont);
    p.setPen(soldOut ? Theme::color("danger") : Theme::color("text2"));
    p.drawText(r.adjusted(18, 0, -12, -12), Qt::AlignLeft | Qt::AlignBottom,
               soldOut ? QString("ESAURITO") : Model::euro(m_product.price));

    // In modifica: maniglia per trascinare
    if (m_edit) {
        QFont handleFont = font();
        handleFont.setPixelSize(16);
        p.setFont(handleFont);
        p.setPen(Theme::color("text3"));
        p.drawText(r.adjusted(0, 8, -10, 0), Qt::AlignRight | Qt::AlignTop, QString::fromUtf8("✎  ⋮⋮"));
    }

    // Contatore
    if (m_count > 0 && !m_edit) {
        const QRectF badge(r.right() - 42, r.bottom() - 40, 32, 32);
        p.setPen(Qt::NoPen);
        p.setBrush(m_color);
        p.drawEllipse(badge);
        QFont badgeFont = font();
        badgeFont.setPixelSize(15);
        badgeFont.setBold(true);
        p.setFont(badgeFont);
        p.setPen(Qt::white);
        p.drawText(badge, Qt::AlignCenter, QString::number(m_count));
    }
}

void ProductTile::setEditMode(bool on, int areaIndex) {
    m_edit = on;
    m_areaIndex = areaIndex;
    if (on) {
        setEnabled(true);   // anche gli esauriti si possono modificare
        setCursor(Qt::OpenHandCursor);
        setToolTip("Tocca per modificare, trascina per spostare");
    }
    update();
}

void ProductTile::mousePressEvent(QMouseEvent *event) {
    m_pressPos = event->pos();
    QAbstractButton::mousePressEvent(event);
}

void ProductTile::mouseMoveEvent(QMouseEvent *event) {
    if (m_edit && (event->buttons() & Qt::LeftButton) &&
        (event->pos() - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
        setDown(false);
        auto *mime = new QMimeData;
        mime->setData(MimeType, QByteArray::number(m_areaIndex));
        auto *drag = new QDrag(this);
        drag->setMimeData(mime);
        drag->setPixmap(grab());
        drag->setHotSpot(event->pos());
        drag->exec(Qt::MoveAction);
        return;
    }
    QAbstractButton::mouseMoveEvent(event);
}

// ---------------------------------------------------------------------------
AddTile::AddTile(const QString &text, QWidget *parent) : QAbstractButton(parent) {
    setText(text);
    setAttribute(Qt::WA_Hover);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(104);
}

void AddTile::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal radius = Theme::variant() == Theme::Variant::Warm ? 14 : 9;
    const QRectF r = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
    QPainterPath path;
    path.addRoundedRect(r, radius, radius);
    p.fillPath(path, underMouse() ? Theme::color("accentSoft") : Theme::color("surface2"));
    QPen pen(Theme::color("accent"), 1.6, Qt::DashLine);
    p.setPen(pen);
    p.drawPath(path);
    QFont f = font();
    f.setPixelSize(16);
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.setPen(Theme::color("accent"));
    p.drawText(r, Qt::AlignCenter, QString("+  %1").arg(text()));
}

// ---------------------------------------------------------------------------
DropHost::DropHost(QWidget *parent) : QWidget(parent) { setAcceptDrops(true); }

void DropHost::dragEnterEvent(QDragEnterEvent *event) {
    if (event->mimeData()->hasFormat(ProductTile::MimeType)) event->acceptProposedAction();
}

void DropHost::dragMoveEvent(QDragMoveEvent *event) {
    if (event->mimeData()->hasFormat(ProductTile::MimeType)) event->acceptProposedAction();
}

void DropHost::dropEvent(QDropEvent *event) {
    if (!event->mimeData()->hasFormat(ProductTile::MimeType)) return;
    const int from = event->mimeData()->data(ProductTile::MimeType).toInt();
    event->acceptProposedAction();
    if (onDrop) onDrop(from, event->position().toPoint());
}
