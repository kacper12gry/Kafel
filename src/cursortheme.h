#pragma once

// Kursory z motywu systemu (pliki XCursor) – własny odczyt, bez libXcursor. Używa ich kursor sprzętowy w trybie
// KMS (atlas dla eglfs) i udostępnianie ekranu (kursor wrysowany w klatki, cursor_mode=embedded).

#include <QImage>
#include <QPoint>
#include <QString>

namespace CursorTheme {

QString name();          // motyw: XCURSOR_THEME, KDE (kcminputrc), breeze_cursors, Adwaita…; pusty = brak
int baseSize();          // XCURSOR_SIZE albo 24 (piksele przy skali 1)
// Obraz kształtu Qt::CursorShape w rozmiarze najbliższym size; false = brak w motywie
bool load(int shape, int size, QImage *img, QPoint *hot);

}
