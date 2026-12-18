#ifndef QRDECODER_H
#define QRDECODER_H

#include <QImage>
#include <QString>

struct quirc;

// Legge i QR da un'immagine (un fotogramma della telecamera). Usa la libreria quirc (ISC) in third_party/quirc.
class QrDecoder {
public:
    QrDecoder();
    ~QrDecoder();
    QrDecoder(const QrDecoder &) = delete;
    QrDecoder &operator=(const QrDecoder &) = delete;

    // Testo del primo QR leggibile, oppure stringa vuota
    QString decode(const QImage &frame);

private:
    struct quirc *q = nullptr;
    int w = 0, h = 0;
};

#endif // QRDECODER_H
