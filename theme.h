#ifndef THEME_H
#define THEME_H

#include <QColor>
#include <QString>

class QApplication;
class QWidget;

// Tema grafico unico per tutta l'app. Due varianti:
//  - Professionale (predefinito): grigi ardesia, accento blu, angoli più squadrati
//  - Sagra: colori caldi crema / rosso mattone
// Tutti i colori passano da qui (token), così QSS e disegno a mano restano coerenti.
namespace Theme {

enum class Variant { Professional, Warm };

void apply(QApplication &app);               // legge la scelta salvata e applica
void setVariant(QApplication &app, Variant v); // cambia, salva e riapplica subito
Variant variant();

QColor color(const char *token);              // es. color("accent")
QString hex(const char *token);               // es. "#2563EB"

// Da chiamare dopo aver cambiato una proprietà usata nei selettori QSS
void repolish(QWidget *w);

} // namespace Theme

#endif // THEME_H
