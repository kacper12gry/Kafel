#pragma once

// Kursory z motywu systemu (pliki XCursor) – własny odczyt, bez libXcursor. Używa ich kursor sprzętowy w trybie
// KMS (atlas dla eglfs) i udostępnianie ekranu (kursor wrysowany w klatki, cursor_mode=embedded).

#include <QImage>
#include <QPoint>
#include <QString>
#include <QStringList>

namespace CursorTheme {

QString name();          // motyw: XCURSOR_THEME, KDE (kcminputrc), breeze_cursors, Adwaita…; pusty = brak
int baseSize();          // XCURSOR_SIZE albo 24 (piksele przy skali 1)
bool set(const QString &theme, int size);   // wybór z Ustawień (puste, 0 = jak wyżej); true = coś się zmieniło
QStringList installed(); // katalogi motywów, które mają kursory
QString title(const QString &theme);
bool loadFrom(const QString &theme, int shape, int size, QImage *img, QPoint *hot);
// Obraz kształtu Qt::CursorShape w rozmiarze najbliższym size; false = brak w motywie
bool load(int shape, int size, QImage *img, QPoint *hot);

}
