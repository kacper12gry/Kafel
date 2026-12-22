#pragma once

#include <QImage>
#include <QString>
#include <QVariant>

// Dane powiadomień od programów: nic z tego, co przyszło, nie jest zaufane.
namespace NoteData {
// Obraz z hintu image-data (iiibiiay); pusty, gdy wymiary i długość danych się nie zgadzają
QImage image(int width, int height, int stride, bool alpha, int bits, int channels, const QByteArray &data);
QImage image(const QVariant &hint);
// Treść dla Text.StyledText: zostają <b>, <i>, <u>; reszta znaczników (także <img> z sieci) znika, zwykłe < i & są widoczne
QString body(const QString &text);
// Nazwa ikony albo ścieżka pliku (także z file://)
QString icon(const QString &value);
}
