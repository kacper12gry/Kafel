#pragma once

#include <QImage>
#include <QString>
#include <QVariant>

// Dane powiadomień od programów: nic z tego, co przyszło, nie jest zaufane.
namespace NoteData {
// Obraz z hintu image-data (iiibiiay); pusty, gdy wymiary i długość danych się nie zgadzają
QImage image(int width, int height, int stride, bool alpha, int bits, int channels, const QByteArray &data);
QImage image(const QVariant &hint);
// Treść dla Text.StyledText: zostają <b>, <i>, <u> i odnośniki do stron i poczty (http, https, mailto); reszta znaczników (także <img> z sieci) znika, zwykłe < i & są widoczne
QString body(const QString &text);
// Adres z odnośnika, który wolno otworzyć; pusty = inny rodzaj adresu (plik, polecenie programu…)
QString link(const QString &address);
// Nazwa ikony albo ścieżka pliku (także z file://)
QString icon(const QString &value);
}
