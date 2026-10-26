#include "theme.h"
#include "product.h"

#include <QApplication>
#include <QHash>
#include <QPalette>
#include <QRegularExpression>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QWidget>

namespace {

using Tokens = QHash<QString, QString>;

// ---------------------------------------------------------------------------
// Palette
// ---------------------------------------------------------------------------
const Tokens &professionalTokens() {
    static const Tokens t{
        // superfici e testo
        {"bg", "#F1F4F8"}, {"surface", "#FFFFFF"}, {"surface2", "#F8FAFC"}, {"surface3", "#EEF2F6"},
        {"border", "#E2E8F0"}, {"border2", "#CBD5E1"},
        {"text", "#0F172A"}, {"text2", "#475569"}, {"text3", "#94A3B8"},
        // barra superiore
        {"top", "#0F172A"}, {"top2", "#1E293B"}, {"top3", "#334155"}, {"topText", "#F1F5F9"}, {"topMuted", "#94A3B8"},
        // accento
        {"accent", "#2563EB"}, {"accentH", "#1D4ED8"}, {"accentP", "#1E40AF"}, {"accentSoft", "#DBEAFE"}, {"accentOff", "#BFD3F8"},
        // stati
        {"ok", "#16A34A"}, {"okH", "#15803D"}, {"okP", "#166534"}, {"okOff", "#BBE5C8"},
        {"warn", "#D97706"}, {"danger", "#DC2626"}, {"dangerSoft", "#FEF2F2"}, {"dangerBorder", "#FECACA"},
        {"pillOkBg", "#14532D"}, {"pillOkText", "#BBF7D0"}, {"pillBadBg", "#7F1D1D"}, {"pillBadText", "#FECACA"},
        {"pillWarnBg", "#78350F"}, {"pillWarnText", "#FDE68A"},
        {"noteBg", "#FEF9C3"}, {"noteText", "#713F12"},
        {"headFresh", "#334155"}, {"headWarn", "#D97706"}, {"headLate", "#DC2626"}, {"headDone", "#94A3B8"},
        {"sel", "#DBEAFE"}, {"lineDone", "#F1F5F9"},
        // forme
        {"rL", "10px"}, {"rH", "9px"}, {"rM", "8px"}, {"rS", "6px"}, {"wHeavy", "700"}, {"wBold", "600"},
    };
    return t;
}

const Tokens &warmTokens() {
    static const Tokens t{
        {"bg", "#F6F1EA"}, {"surface", "#FFFFFF"}, {"surface2", "#FBF8F4"}, {"surface3", "#F3EDE5"},
        {"border", "#E8DFD3"}, {"border2", "#DDD2C4"},
        {"text", "#2B2420"}, {"text2", "#5C5048"}, {"text3", "#A0948A"},
        {"top", "#2B2420"}, {"top2", "#3D332D"}, {"top3", "#4A3F38"}, {"topText", "#F6F1EA"}, {"topMuted", "#CFC3B6"},
        {"accent", "#B23A2B"}, {"accentH", "#9E3226"}, {"accentP", "#872A20"}, {"accentSoft", "#F6DCD7"}, {"accentOff", "#E3B9B2"},
        {"ok", "#2E7D4F"}, {"okH", "#276B43"}, {"okP", "#1F5A37"}, {"okOff", "#C3D9CB"},
        {"warn", "#D98E04"}, {"danger", "#B3261E"}, {"dangerSoft", "#FDF0EE"}, {"dangerBorder", "#EBC3BE"},
        {"pillOkBg", "#1F5E3A"}, {"pillOkText", "#CFF3DD"}, {"pillBadBg", "#8A2020"}, {"pillBadText", "#FFE1DC"},
        {"pillWarnBg", "#7A5410"}, {"pillWarnText", "#FFE7B8"},
        {"noteBg", "#FFF3CD"}, {"noteText", "#6B4E00"},
        {"headFresh", "#2E7D4F"}, {"headWarn", "#D98E04"}, {"headLate", "#C62828"}, {"headDone", "#8C8178"},
        {"sel", "#F6DCD7"}, {"lineDone", "#F4F0EA"},
        {"rL", "16px"}, {"rH", "15px"}, {"rM", "12px"}, {"rS", "10px"}, {"wHeavy", "900"}, {"wBold", "700"},
    };
    return t;
}

Theme::Variant g_variant = Theme::Variant::Professional;

const Tokens &tokens() {
    return g_variant == Theme::Variant::Warm ? warmTokens() : professionalTokens();
}

// ---------------------------------------------------------------------------
// Foglio di stile con segnaposto @token
// ---------------------------------------------------------------------------
const char *kTemplate = R"QSS(
QMainWindow, QDialog { background: @bg; }
QWidget { color: @text; font-size: 15px; }
QToolTip { background: @top; color: @topText; border: none; padding: 6px 8px; }

/* ---------- barra superiore ---------- */
QFrame#TopBar { background: @top; border: none; }
QFrame#TopBar QLabel { color: @topText; }
QLabel#AppTitle { font-size: 19px; font-weight: @wHeavy; color: @topText; padding-right: 4px; }
QLabel#TopPill { background: @top2; color: @topMuted; border-radius: @rS; padding: 5px 12px; font-size: 13px; font-weight: 600; }
QLabel#StatusPill { border-radius: @rS; padding: 5px 12px; font-size: 13px; font-weight: 600; }
QLabel#StatusPill[state="ok"]   { background: @pillOkBg; color: @pillOkText; }
QLabel#StatusPill[state="bad"]  { background: @pillBadBg; color: @pillBadText; }
QLabel#StatusPill[state="warn"] { background: @pillWarnBg; color: @pillWarnText; }
QLabel#Clock { font-size: 18px; font-weight: @wHeavy; color: @topText; padding: 0 6px; }

QToolButton#MenuButton { background: @top2; color: @topText; border: none; border-radius: @rM; padding: 8px 14px; font-size: 15px; font-weight: 600; }
QToolButton#MenuButton:hover { background: @top3; }
QToolButton#MenuButton::menu-indicator { image: none; width: 0px; }

/* ---------- bottoni ---------- */
QPushButton { background: @surface; color: @text; border: 1px solid @border2; border-radius: @rM; padding: 9px 16px; font-weight: 600; }
QPushButton:hover { background: @surface2; border-color: @text3; }
QPushButton:pressed { background: @surface3; }
QPushButton:disabled { color: @text3; background: @surface2; border-color: @border; }

QPushButton[variant="primary"] { background: @accent; color: #FFFFFF; border: none; }
QPushButton[variant="primary"]:hover { background: @accentH; }
QPushButton[variant="primary"]:pressed { background: @accentP; }
QPushButton[variant="primary"]:disabled { background: @accentOff; color: #FFFFFF; }

QPushButton[variant="success"] { background: @ok; color: #FFFFFF; border: none; font-size: 19px; font-weight: @wHeavy; border-radius: @rM; padding: 14px 18px; }
QPushButton[variant="success"]:hover { background: @okH; }
QPushButton[variant="success"]:pressed { background: @okP; }
QPushButton[variant="success"]:disabled { background: @okOff; color: #FFFFFF; }

QPushButton[variant="ghost"] { background: transparent; border: 1px solid transparent; color: @text2; }
QPushButton[variant="ghost"]:hover { background: @surface3; color: @text; }
QPushButton[variant="ghost"]:disabled { background: transparent; color: @text3; border-color: transparent; }

QPushButton[variant="danger"] { background: @surface; color: @danger; border: 1px solid @dangerBorder; }
QPushButton[variant="danger"]:hover { background: @dangerSoft; }
QPushButton[variant="danger"]:disabled { color: @text3; background: @surface2; border-color: @border; }

/* schede scure nella barra superiore */
QPushButton[variant="seg"] { background: transparent; color: @topMuted; border: none; border-radius: @rS; padding: 8px 16px; font-size: 15px; font-weight: 600; }
QPushButton[variant="seg"]:hover { background: @top2; color: @topText; }
QPushButton[variant="seg"]:checked { background: @accent; color: #FFFFFF; }

QPushButton[variant="icon"] { background: @top2; color: @topText; border: none; border-radius: @rS; padding: 8px 12px; font-size: 15px; }
QPushButton[variant="icon"]:hover { background: @top3; }

/* categorie del menu in cassa (il colore "checked" lo imposta il codice) */
QPushButton[variant="area"] { background: @surface; border: 1px solid @border2; border-radius: @rM; padding: 10px 22px; font-size: 16px; font-weight: 600; }

QPushButton[variant="chip"] { background: @surface; border: 1px solid @border2; border-radius: @rS; padding: 6px 16px; font-size: 14px; }
QPushButton[variant="chip"]:checked { background: @text; border-color: @text; color: #FFFFFF; }

QPushButton[variant="tab"] { background: transparent; border: none; border-bottom: 3px solid transparent; border-radius: 0px; padding: 8px 2px; margin-right: 22px; font-size: 17px; font-weight: 600; color: @text2; }
QPushButton[variant="tab"]:hover { color: @text; background: transparent; }
QPushButton[variant="tab"]:checked { color: @text; border-bottom: 3px solid @accent; }

QPushButton[variant="round"] { min-width: 36px; max-width: 36px; min-height: 36px; max-height: 36px; padding: 0px; border-radius: 18px; font-size: 19px; font-weight: 700; }

/* ---------- card e pannelli ---------- */
QFrame#Card { background: @surface; border: 1px solid @border; border-radius: @rL; }
QFrame#CartRow { background: @surface2; border: 1px solid @border; border-radius: @rS; }
QFrame#SumRow { background: @surface2; border: none; border-radius: @rS; }

QLabel[role="h1"] { font-size: 21px; font-weight: @wHeavy; }
QLabel[role="h2"] { font-size: 16px; font-weight: 600; color: @text2; }
QLabel[role="muted"] { color: @text2; font-size: 13px; }
QLabel[role="section"] { color: @text2; font-size: 12px; font-weight: 700; padding-top: 10px; }
QLabel[role="total"] { font-size: 32px; font-weight: @wHeavy; color: @text; }
QLabel[role="empty"] { color: @text3; font-size: 16px; }
QLabel[role="emptyBig"] { color: @text3; font-size: 21px; font-weight: 600; }
QLabel[role="cartName"] { font-size: 16px; font-weight: 600; }
QLabel[role="qty"] { font-size: 18px; font-weight: 700; }
QLabel[role="linePrice"] { font-size: 15px; font-weight: 600; color: @text2; }
QLabel[role="sumCount"] { font-size: 24px; font-weight: @wHeavy; }
QLabel[role="sumName"] { font-size: 16px; font-weight: 600; }
QLabel#LoginTitle { font-size: 28px; font-weight: @wHeavy; color: @text; }
QLabel#LoginBadge { background: @accent; color: #FFFFFF; border-radius: @rM; font-size: 22px; font-weight: @wHeavy; }
QLabel#ErrorText { color: @danger; font-weight: 600; }
QLabel#Hint { color: @text2; font-size: 13px; background: @surface3; border-radius: @rS; padding: 8px 12px; }

/* ---------- schermo cucina ---------- */
QFrame#OrderCard { background: @surface; border: 1px solid @border; border-radius: @rL; }
QFrame#CardHeader { border: none; border-top-left-radius: @rH; border-top-right-radius: @rH; }
QFrame#CardHeader[age="fresh"] { background: @headFresh; }
QFrame#CardHeader[age="warn"]  { background: @headWarn; }
QFrame#CardHeader[age="late"]  { background: @headLate; }
QFrame#CardHeader[age="done"]  { background: @headDone; }
QLabel#CardNumber { color: #FFFFFF; font-size: 26px; font-weight: @wHeavy; }
QLabel#CardTime { color: #FFFFFF; font-size: 15px; font-weight: 600; }
QLabel#CardNote { background: @noteBg; color: @noteText; font-size: 15px; font-weight: 600; padding: 8px 16px; }
QLabel#CardOther { color: @text2; font-size: 13px; padding: 8px 16px 0px 16px; }

QPushButton[variant="line"] { background: @surface; border: none; border-top: 1px solid @border; border-radius: 0px; padding: 0px; text-align: left; }
QPushButton[variant="line"]:hover { background: @surface2; }
QPushButton[variant="line"]:checked { background: @lineDone; }
QLabel#LineQty  { font-size: 21px; font-weight: @wHeavy; color: @text; }
QLabel#LineName { font-size: 18px; font-weight: 600; color: @text; }
QLabel#LineQty[done="true"], QLabel#LineName[done="true"] { color: @text3; }
QLabel#LineArea { font-size: 12px; font-weight: 700; color: #FFFFFF; border-radius: @rS; padding: 2px 8px; }

QPushButton[variant="bump"] { background: @ok; color: #FFFFFF; border: none; border-radius: @rM; font-size: 16px; font-weight: @wHeavy; padding: 10px; }
QPushButton[variant="bump"]:hover { background: @okH; }
QPushButton[variant="bump"]:pressed { background: @okP; }

QFrame#Banner { background: @danger; border: none; }
QFrame#Banner QLabel { color: #FFFFFF; font-size: 15px; font-weight: 600; }
QFrame#UndoBar { background: @top; border-radius: @rM; }
QFrame#UndoBar QLabel { color: @topText; font-size: 15px; font-weight: 600; }
QFrame#UndoBar QPushButton { background: transparent; color: @accentSoft; border: none; font-weight: 700; font-size: 15px; }

/* ---------- campi e liste ---------- */
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox { background: @surface; border: 1px solid @border2; border-radius: @rS; padding: 8px 12px; selection-background-color: @accent; selection-color: #FFFFFF; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus { border: 1px solid @accent; }
QComboBox QAbstractItemView { background: @surface; border: 1px solid @border; selection-background-color: @sel; selection-color: @text; }

QListWidget { background: @surface; border: 1px solid @border; border-radius: @rM; padding: 6px; }
QListWidget::item { padding: 10px; border-radius: @rS; }
QListWidget::item:selected { background: @sel; color: @text; }

QTableWidget { background: @surface; border: 1px solid @border; border-radius: @rM; gridline-color: @border; alternate-background-color: @surface2; selection-background-color: @sel; selection-color: @text; }
QTableWidget::item { padding: 4px 10px; border: none; }
QHeaderView::section { background: @surface3; color: @text2; border: none; border-bottom: 1px solid @border; padding: 10px; font-weight: 600; font-size: 13px; }
QTableCornerButton::section { background: @surface3; border: none; }

QScrollArea { background: transparent; border: none; }
QScrollArea > QWidget#qt_scrollarea_viewport { background: transparent; }
QWidget#ScrollHost { background: transparent; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: @border2; border-radius: 4px; min-height: 40px; }
QScrollBar::handle:vertical:hover { background: @text3; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle:horizontal { background: @border2; border-radius: 4px; min-width: 40px; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0px; }

QMenu { background: @surface; border: 1px solid @border; padding: 6px; }
QMenu::item { padding: 9px 28px 9px 16px; font-size: 15px; }
QMenu::item:selected { background: @sel; color: @text; }
QMenu::separator { height: 1px; background: @border; margin: 6px 8px; }

QStatusBar { background: @surface; border-top: 1px solid @border; min-height: 34px; }
QStatusBar::item { border: none; }
QStatusBar QLabel { padding: 0px 10px; font-size: 14px; color: @text2; }
QStatusBar QLabel[important="true"] { color: @okP; font-weight: 700; font-size: 15px; }
QStatusBar QLabel[warning="true"] { color: @danger; font-weight: 700; font-size: 15px; }

QRadioButton, QCheckBox { spacing: 10px; font-size: 15px; }
)QSS";

QString buildStyleSheet() {
    QString css = QString::fromUtf8(kTemplate);
    static const QRegularExpression re("@([A-Za-z0-9]+)");
    QString out;
    out.reserve(css.size() + 2048);
    qsizetype last = 0;
    auto it = re.globalMatch(css);
    while (it.hasNext()) {
        const auto m = it.next();
        out += css.mid(last, m.capturedStart() - last);
        out += tokens().value(m.captured(1), m.captured(0));
        last = m.capturedEnd();
    }
    out += css.mid(last);
    return out;
}

} // namespace

namespace Theme {

Variant variant() { return g_variant; }

QColor color(const char *token) { return QColor(tokens().value(QString::fromLatin1(token), "#FF00FF")); }
QString hex(const char *token) { return tokens().value(QString::fromLatin1(token), "#FF00FF"); }

void apply(QApplication &app) {
    const QString saved = QSettings(AppInfo::Org, AppInfo::App).value("ui/theme", "pro").toString();
    g_variant = (saved == "warm") ? Variant::Warm : Variant::Professional;

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // Anche se il Mac è in modalità scura, l'app resta chiara e leggibile
    app.styleHints()->setColorScheme(Qt::ColorScheme::Light);
#endif
    app.setStyle(QStyleFactory::create("Fusion"));

    QPalette pal;
    pal.setColor(QPalette::Window, color("bg"));
    pal.setColor(QPalette::WindowText, color("text"));
    pal.setColor(QPalette::Base, color("surface"));
    pal.setColor(QPalette::AlternateBase, color("surface2"));
    pal.setColor(QPalette::Text, color("text"));
    pal.setColor(QPalette::Button, color("surface"));
    pal.setColor(QPalette::ButtonText, color("text"));
    pal.setColor(QPalette::Highlight, color("accent"));
    pal.setColor(QPalette::HighlightedText, QColor("#FFFFFF"));
    pal.setColor(QPalette::ToolTipBase, color("top"));
    pal.setColor(QPalette::ToolTipText, color("topText"));
    pal.setColor(QPalette::PlaceholderText, color("text3"));
    pal.setColor(QPalette::Disabled, QPalette::Text, color("text3"));
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, color("text3"));
    app.setPalette(pal);

    app.setStyleSheet(buildStyleSheet());
}

void setVariant(QApplication &app, Variant v) {
    QSettings(AppInfo::Org, AppInfo::App).setValue("ui/theme", v == Variant::Warm ? "warm" : "pro");
    apply(app);
}

void repolish(QWidget *w) {
    if (!w) return;
    w->style()->unpolish(w);
    w->style()->polish(w);
    w->update();
}

} // namespace Theme
