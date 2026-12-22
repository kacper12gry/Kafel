#pragma once

#include <QString>
#include <QStringList>

// Ustawienia wyglądu wspólne z innymi pulpitami (Plasma, GNOME) – tylko na czas sesji Kafla.
//
// Programy GTK i KDE czytają wygląd ze wspólnych miejsc: gsettings (org.gnome.desktop.interface),
// ~/.config/gtk-3.0|4.0/settings.ini, ~/.config/gtk-4.0/gtk.css (libadwaita) i kdeglobals. Kafel musi je
// zmienić, żeby programy w jego sesji wyglądały jak Kafel – ale nie może zostawić ich zmienionych dla Plasmy.
//
// begin() przy starcie sesji zapisuje migawkę tych ustawień (~/.local/state/kafel/shared-appearance.json),
// restore() przy końcu sesji ją przywraca i usuwa. Gdy migawka już istnieje (poprzednia sesja padła),
// begin() jej nie nadpisuje – przywrócony zostanie stan sprzed tamtej sesji. Skrypt kafel-session woła
// restore() także po zakończeniu Kafla (`kafel --restore-shared-appearance`), więc awaria Kafla nie zostawia
// wyglądu Kafla w Plasmie.
namespace SharedConfig {

QString snapshotPath();
bool active();          // trwa sesja Kafla z migawką (wolno nadpisywać wspólne pliki)
bool begin();           // true: zapisano nową migawkę
bool restore();         // true: przywrócono

// Zapis klucza w pliku INI z zachowaniem pozostałych linii, komentarzy i kolejności (QSettings przepisuje
// cały plik i zmienia wartości z przecinkami, np. gtk-font-name).
bool iniSet(const QString &path, const QString &group, const QString &key, const QString &value);
bool iniRemove(const QString &path, const QString &group, const QString &key);
// Wybór „jak w systemie” w trakcie sesji: przywraca z migawki podane klucze (gsettings, plik KDE, settings.ini GTK).
// Nic nie robi bez migawki i gdy pierwszy klucz KDE jest taki jak w niej (Kafel zmienia je zawsze razem).
void revert(const QStringList &gsettings, const QString &kdeFile, const QString &kdeGroup, const QStringList &kdeKeys, const QStringList &gtkKeys);
QString iniGet(const QString &path, const QString &group, const QString &key);

}
