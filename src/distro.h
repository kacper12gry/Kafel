#pragma once

#include <QString>
#include <QStringList>
#include <QVariantMap>

// Różnice między dystrybucjami w jednym miejscu: gdzie leżą programy pomocnicze (libexec Fedory/openSUSE,
// multiarch Debiana/Ubuntu, /usr/lib Archa), konfiguracja PAM (/etc/pam.d albo /usr/lib/pam.d openSUSE)
// i jak podpowiedzieć instalację brakującego pakietu (dnf/apt/pacman/zypper, różne nazwy pakietów).
namespace Distro {

// "fedora" | "debian" (także Ubuntu, Mint…) | "arch" (także Manjaro, EndeavourOS…) | "suse" | "" (nieznana)
QString family();
QString prettyName();                       // PRETTY_NAME z /etc/os-release
// Do strony „O systemie”: name („Fedora Linux 44”), variant („KDE Plasma Mobile”), base (dystrybucja macierzysta, np. „Debian”),
// website, supportEnd (rrrr-mm-dd), logos (nazwy ikon od najlepszej); czego os-release nie podaje, jest puste. file – do testów.
QVariantMap about(const QString &file = {});

// Katalogi z programami pomocniczymi (nie w PATH): libexec, /usr/lib, multiarch
QStringList helperDirs();
// Program pomocniczy: najpierw PATH, potem helperDirs() (także w podkatalogach, np. kf6, polkit-gnome)
QString findHelper(const QString &name, const QStringList &subdirs = {});

// Plik usługi PAM (np. "login") w /etc/pam.d, /usr/lib/pam.d (openSUSE), /usr/etc/pam.d; "" gdy brak
QString pamServiceFile(const QString &service);

// Polecenie instalacji dla tej dystrybucji; pakiety to nazwy logiczne Kafla, np. "xwayland-satellite",
// "xdg-desktop-portal", "polkit-agent", "gsettings" (nieznane – bez zmian).
QString installCommand(const QStringList &packages);

}
