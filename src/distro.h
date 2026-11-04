#pragma once

#include <QString>
#include <QStringList>

// Różnice między dystrybucjami w jednym miejscu: gdzie leżą programy pomocnicze (libexec Fedory/openSUSE,
// multiarch Debiana/Ubuntu, /usr/lib Archa), konfiguracja PAM (/etc/pam.d albo /usr/lib/pam.d openSUSE)
// i jak podpowiedzieć instalację brakującego pakietu (dnf/apt/pacman/zypper, różne nazwy pakietów).
namespace Distro {

// "fedora" | "debian" (także Ubuntu, Mint…) | "arch" (także Manjaro, EndeavourOS…) | "suse" | "" (nieznana)
QString family();
QString prettyName();                       // PRETTY_NAME z /etc/os-release

// Katalogi z programami pomocniczymi (nie w PATH): libexec, /usr/lib, multiarch
QStringList helperDirs();
// Program pomocniczy: najpierw PATH, potem helperDirs() (także w podkatalogach, np. kf6, polkit-gnome)
QString findHelper(const QString &name, const QStringList &subdirs = {});

// Plik usługi PAM (np. "login") w /etc/pam.d, /usr/lib/pam.d (openSUSE), /usr/etc/pam.d; "" gdy brak
QString pamServiceFile(const QString &service);

// Polecenie instalacji dla tej dystrybucji; pakiety to nazwy logiczne Kafla, np. "xwayland-satellite",
// "xdg-desktop-portal-wlr", "polkit-agent", "gsettings", "cage" (nieznane – bez zmian).
QString installCommand(const QStringList &packages);

}
