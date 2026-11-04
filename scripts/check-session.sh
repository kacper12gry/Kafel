#!/bin/bash
# Sprawdza, czy host jest gotowy na sesję Kafel (nic nie zmienia).
cd "$(dirname "$(readlink -f "$0")")/.."
bad=0
ok()   { echo "OK      $1"; }
warn() { echo "UWAGA   $1"; }
fail() { echo "BRAK    $1"; bad=1; }
have() { command -v "$1" >/dev/null 2>&1; }

[ -x build-host/kafel-host ] && ok "kafel-host (host sesji z gestami gładzika)" || warn "kafel-host niezbudowany (potrzebny wlroots-devel: sudo dnf install wlroots-devel, potem scripts/build-host.sh) – sesja użyje cage"
have cage && ok "cage (zapasowy host sesji)" || { [ -x build-host/kafel-host ] && warn "brak cage (zapasowy host)" || fail "cage – sudo dnf install cage"; }
[ -x build-host/kafel ] && ok "build-host/kafel zbudowany" || fail "build-host/kafel – uruchom scripts/build-host.sh"
[ -x build-host/kafel-settings ] && ok "build-host/kafel-settings (aplikacja Ustawienia)" || fail "build-host/kafel-settings – uruchom scripts/build-host.sh"
if [ -x /usr/local/bin/kafel ] && [ -x /usr/local/bin/kafel-session ]; then ok "zainstalowano w /usr/local/bin"; else warn "jeszcze nie zainstalowano – scripts/install.sh"; fi
if [ -f /usr/local/share/wayland-sessions/kafel.desktop ] || [ -f /usr/share/wayland-sessions/kafel.desktop ]; then
    ok "sesja „Kafel” widoczna dla menedżera logowania"
else warn "brak kafel.desktop w wayland-sessions (instalacja go dodaje)"; fi

dm=$(systemctl status display-manager 2>/dev/null | sed -n 's/.*Main PID.*(\(.*\)).*/\1/p' | head -1)
[ -n "$dm" ] && ok "menedżer logowania: $dm" || warn "nie wykryto menedżera logowania (sesję można uruchomić z TTY: kafel-session)"

have dbus-run-session && ok "dbus-run-session" || warn "brak dbus-run-session (potrzebne tylko bez magistrali sesji)"
have dbus-update-activation-environment && ok "dbus-update-activation-environment" || warn "brak dbus-update-activation-environment – portale mogą nie widzieć Kafla"
for a in /usr/libexec/kf6/polkit-kde-authentication-agent-1 /usr/libexec/polkit-gnome-authentication-agent-1 /usr/libexec/lxqt-policykit-agent; do
    [ -x "$a" ] && { ok "agent polkit: $a"; pa=1; break; }
done
[ -z "$pa" ] && warn "brak agenta polkit – okna z hasłem administratora się nie pojawią (sudo dnf install polkit-kde)"
[ -n "$(ls /usr/share/xdg-desktop-portal/portals/*.portal 2>/dev/null)" ] && ok "portale XDG (okna plików itp.)" || warn "brak portali XDG"
have wpctl && ok "wpctl (głośność w zasobniku i klawisze)" || warn "brak wpctl (PipeWire) – bez wskaźnika głośności"
if ldconfig -p 2>/dev/null | grep -q "libpam.so.0" && ls /etc/pam.d/kscreensaver /etc/pam.d/login >/dev/null 2>&1; then ok "PAM (blokada ekranu: libpam + usługa kscreensaver/login)"; else warn "brak libpam lub usługi PAM – blokada ekranu będzie wyłączona"; fi
if [ -x build-host/kafel-host ]; then ok "gesty gładzika: przez kafel-host (grupa input niepotrzebna)"; elif id -nG | tr ' ' '\n' | grep -qx input; then ok "grupa input (gesty gładzika przez libinput)"; else warn "gesty gładzika wymagają kafel-host albo grupy input; patrz Ustawienia → Gesty"; fi
[ -f protocols/wlr-output-management-unstable-v1.xml ] && ok "protokół zarządzania wyjściami (zmiana rozdzielczości)" || warn "brak protocols/wlr-output-management-unstable-v1.xml – bez zmiany rozdzielczości"
if [ -e /usr/share/xdg-desktop-portal/portals/wlr.portal ] || [ -x /usr/libexec/xdg-desktop-portal-wlr ]; then ok "xdg-desktop-portal-wlr (udostępnianie ekranu: OBS, Meet…)"; else warn "brak xdg-desktop-portal-wlr – bez udostępniania ekranu w OBS/przeglądarkach (sudo dnf install xdg-desktop-portal-wlr)"; fi
[ -f build-host/qt-plugins/styles/libkafel.so ] && ok "styl Qt „Kafel” zbudowany (motywy aplikacji)" || warn "brak stylu Qt „Kafel” (build-host/qt-plugins/styles/libkafel.so) – programy Qt użyją motywu KDE"
if have xwayland-satellite && have Xwayland; then ok "xwayland-satellite + Xwayland (programy X11: Steam, Java, starsze aplikacje)"
else warn "brak xwayland-satellite lub Xwayland – działają tylko programy Wayland (sudo dnf install xwayland-satellite xorg-x11-server-Xwayland)"; fi
have pactl && ok "pactl (urządzenia dźwięku w Ustawieniach)" || warn "brak pactl – strona Dźwięk będzie pusta"
have localectl && ok "localectl (język systemu)" || warn "brak localectl – bez zmiany języka"
have gsettings && ok "gsettings (motyw GTK)" || warn "brak gsettings – motyw ciemny nie obejmie GTK (sudo dnf install glib2)"
have nmcli && ok "nmcli (sieć w zasobniku)" || warn "brak nmcli – bez wskaźnika sieci"
[ -n "$(ls /sys/class/backlight 2>/dev/null)" ] && ok "podświetlenie ekranu (klawisze jasności przez logind)"
rpm -q qt6-qtbase-private-devel >/dev/null 2>&1 && ok "qt6-qtbase-private-devel (wtyczka GPU kafel-dmabuf)" \
    || warn "brak qt6-qtbase-private-devel – aplikacje OpenGL będą liczone procesorem (sudo dnf install qt6-qtbase-private-devel, potem scripts/build-host.sh)"
if grep -q "kafel-dmabuf" build-host/kafel 2>/dev/null; then ok "wtyczka kafel-dmabuf wbudowana (GPU aplikacji)"; else warn "wtyczka kafel-dmabuf niezbudowana"; fi
if busctl --user list 2>/dev/null | grep -q "org.kde.StatusNotifierWatcher"; then
    warn "w bieżącej sesji działa inny StatusNotifierWatcher (Plasma) – to normalne tutaj; w sesji Kafla jego rolę przejmie Kafel"
fi
echo
[ $bad = 0 ] && echo "Gotowe do instalacji: scripts/install.sh, a potem test bez wylogowania: scripts/test-session.sh" || echo "Napraw pozycje BRAK i uruchom ponownie."
exit $bad
