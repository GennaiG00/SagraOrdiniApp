#include "qrdecoder.h"

extern "C" {
#include "third_party/quirc/quirc.h"
}

#include <cstring>

QrDecoder::QrDecoder() { q = quirc_new(); }

QrDecoder::~QrDecoder() {
    if (q) quirc_destroy(q);
}

QString QrDecoder::decode(const QImage &frame) {
    if (!q || frame.isNull()) return QString();

    // Fotogrammi grandi: si riducono (il QR resta leggibile e la lettura è molto più veloce)
    QImage gray = frame;
    if (gray.width() > 960) gray = gray.scaledToWidth(960, Qt::FastTransformation);
    gray = gray.convertToFormat(QImage::Format_Grayscale8);

    if (gray.width() != w || gray.height() != h) {
        if (quirc_resize(q, gray.width(), gray.height()) < 0) return QString();
        w = gray.width();
        h = gray.height();
    }
    int bw = 0, bh = 0;
    uint8_t *buffer = quirc_begin(q, &bw, &bh);
    for (int y = 0; y < h; ++y) std::memcpy(buffer + y * bw, gray.constScanLine(y), size_t(w));
    quirc_end(q);

    const int count = quirc_count(q);
    for (int i = 0; i < count; ++i) {
        struct quirc_code code;
        struct quirc_data data;
        quirc_extract(q, i, &code);
        if (quirc_decode(&code, &data) == QUIRC_SUCCESS)
            return QString::fromUtf8(reinterpret_cast<const char *>(data.payload), data.payload_len);
    }
    return QString();
}
