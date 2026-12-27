#pragma once

// Programy uruchamiane razem z sesją (XDG Autostart): ~/.config/autostart przesłania pliki o tej samej nazwie
// z $XDG_CONFIG_DIRS/autostart (zwykle /etc/xdg/autostart). Wspólne dla Kafla (uruchamianie) i Ustawień (lista
// z przełącznikami).
//
// Wyłączenie w Ustawieniach dotyczy tylko Kafla: kopia wpisu w katalogu użytkownika z „Kafel” w NotShowIn –
// Plasma i inne pulpity nadal uruchamiają ten program. Ponowne włączenie zdejmuje „Kafel” z NotShowIn, a gdy
// kopia nie różni się już od pliku systemowego, usuwa ją.

#include <QList>
#include <QString>
#include <QStringList>

namespace Autostart {

struct Entry {
    QString file;            // nazwa pliku (identyfikator), np. org.kde.kclockd-autostart.desktop
    QString path;            // obowiązujący plik (użytkownika albo systemowy)
    QString name;            // nazwa w języku systemu
    QString comment;
    QString icon;
    QString exec;            // polecenie bez kodów pól (%f, %U…) – do pokazania
    QStringList command;     // program i argumenty – do uruchomienia
    bool enabled = false;    // Kafel go uruchomi
    bool hiddenEverywhere = false;   // Hidden=true / X-GNOME-Autostart-enabled=false – wyłączony we wszystkich pulpitach
    bool systemd = false;    // ten sam program uruchamia systemd razem z sesją graficzną (X-systemd-skip) – Kafel nie robi tego drugi raz
    bool userEntry = false;  // tylko w katalogu użytkownika (bez pliku systemowego)
};

QString userDir();           // $XDG_CONFIG_HOME/autostart
QStringList systemDirs();    // $XDG_CONFIG_DIRS/*/autostart
QStringList unitDirs();      // katalogi jednostek systemd użytkownika, od najważniejszego

// Wpisy, które w Kaflu mają sens: bez programów tylko dla innych pulpitów (OnlyShowIn bez Kafla,
// xwaylandvideobridge z KDE) i bez niezainstalowanych (TryExec, program z Exec). Posortowane po nazwie.
QList<Entry> entries();

// Włącza/wyłącza program startowy w Kaflu (patrz opis wyżej); false = błąd zapisu albo nieznany wpis
bool setEnabled(const QString &file, bool on);

}
