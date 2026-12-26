#!/bin/bash
# Sprawdza, czy host jest gotowy na sesję Kafel (nic nie zmienia).
cd "$(dirname "$(readlink -f "$0")")/.."
bad=0
ok()   { echo "OK      $1"; }
warn() { echo "UWAGA   $1"; }
fail() { echo "BRAK    $1"; bad=1; }
have() { command -v "$1" >/dev/null 2>&1; }

# --- dystrybucja: nazwy pakietów i polecenie instalacji (fedora | debian | arch | suse) ---
fam=""
if [ -r /etc/os-release ]; then
    for id in $(. /etc/os-release; echo "$ID $ID_LIKE"); do
        case "$id" in
            fedora|rhel|centos) fam=fedora; break ;;  debian|ubuntu) fam=debian; break ;;
            arch|archlinux) fam=arch; break ;;        opensuse*|suse|sles) fam=suse; break ;;
        esac
    done
fi
pkg() {   # nazwa logiczna -> nazwa pakietu w tej dystrybucji ("" = brak pakietu)
    case "$1:$fam" in
        polkit-agent:fedora) echo polkit-kde ;; polkit-agent:debian) echo polkit-kde-agent-1 ;;
        polkit-agent:arch) echo polkit-kde-agent ;; polkit-agent:suse) echo polkit-kde-agent-6 ;;
        xwayland:fedora) echo xorg-x11-server-Xwayland ;; xwayland:arch) echo xorg-xwayland ;; xwayland:*) echo xwayland ;;
        xwayland-satellite:debian) echo "" ;;
        gsettings:debian) echo libglib2.0-bin ;; gsettings:suse) echo glib2-tools ;; gsettings:*) echo glib2 ;;
        nmcli:debian) echo network-manager ;; nmcli:arch) echo networkmanager ;; nmcli:*) echo NetworkManager ;;
        libseat-dev:fedora) echo libseat-devel ;; libseat-dev:debian) echo libseat-dev ;;
        libseat-dev:arch) echo seatd ;; libseat-dev:suse) echo seatd-devel ;;
        qt-private:fedora) echo "qt6-qtbase-private-devel" ;; qt-private:debian) echo "qt6-base-private-dev qt6-wayland-private-dev" ;;
        qt-private:arch) echo "qt6-base" ;; qt-private:suse) echo "qt6-base-private-devel qt6-waylandcompositor-private-devel" ;;
        *) echo "$1" ;;
    esac
}
inst() {  # polecenie instalacji dla nazw logicznych
    local list="" p n
    for p in "$@"; do n=$(pkg "$p"); [ -n "$n" ] && list="$list $n"; done
    [ -z "$list" ] && { echo "brak pakietu w tej dystrybucji"; return; }
    case "$fam" in
        fedora) echo "sudo dnf install$list" ;; debian) echo "sudo apt install$list" ;;
        arch) echo "sudo pacman -S$list" ;; suse) echo "sudo zypper install$list" ;; *) echo "zainstaluj:$list" ;;
    esac
}
helperdirs="/usr/libexec /usr/local/libexec /usr/lib64/libexec /usr/lib/libexec $(ls -d /usr/lib/*-linux-gnu*/libexec /usr/lib/*-linux-gnu* 2>/dev/null) /usr/lib /usr/lib64"
findhelper() {   # program pomocniczy w PATH albo w libexec/lib (także w podkatalogach $2…)
    local name=$1 d s; shift
    command -v "$name" 2>/dev/null && return
    for d in $helperdirs; do for s in "" "$@"; do
        [ -x "$d/${s:+$s/}$name" ] && [ -f "$d/${s:+$s/}$name" ] && { echo "$d/${s:+$s/}$name"; return; }
    done; done
}
pamfile() { local d; for d in /etc/pam.d /usr/lib/pam.d /usr/etc/pam.d; do [ -f "$d/$1" ] && { echo "$d/$1"; return; }; done; }
echo "Dystrybucja: $(. /etc/os-release 2>/dev/null; echo "${PRETTY_NAME:-nieznana}") (${fam:-nieznana rodzina – podpowiedzi ogólne})"

if [ -x build-host/kafel ] && build-host/kafel --has-kms; then ok "tryb KMS: Kafel sam rysuje na karcie i czyta wejście; zapasowo tryb programowy"
else fail "tryb KMS niezbudowany – bez niego sesja na sprzęcie nie wstanie (libseat: $(inst libseat-dev), potem scripts/build-host.sh)"; fi
[ -n "$(ls "$(build-host/kafel --qt-plugin-dir 2>/dev/null)"/platforms/libqlinuxfb.so 2>/dev/null)" ] && ok "Qt linuxfb (tryb programowy sesji)" \
    || warn "brak wtyczki Qt linuxfb – gdy tryb KMS na GPU się nie uruchomi, nie będzie trybu zapasowego"
[ -x build-host/kafel ] && ok "build-host/kafel zbudowany" || fail "build-host/kafel – uruchom scripts/build-host.sh"
[ -x build-host/kafel-settings ] && ok "build-host/kafel-settings (aplikacja Ustawienia)" || fail "build-host/kafel-settings – uruchom scripts/build-host.sh"
# bez Name i Exec menedżer logowania pokazuje sesję bez nazwy i nie umie jej uruchomić
if grep -q '^Name=.' build-host/kafel.desktop 2>/dev/null && grep -q '^Exec=/.' build-host/kafel.desktop; then ok "wpis sesji build-host/kafel.desktop (nazwa i polecenie)"
else fail "build-host/kafel.desktop pusty albo bez Name/Exec – sprawdź data/kafel.desktop.in i uruchom scripts/build-host.sh"; fi
if [ -x /usr/local/bin/kafel ] && [ -x /usr/local/bin/kafel-session ]; then ok "zainstalowano w /usr/local/bin"; else warn "jeszcze nie zainstalowano – scripts/install.sh"; fi
if grep -qs '^Exec=/.' /usr/local/share/wayland-sessions/kafel.desktop /usr/share/wayland-sessions/kafel.desktop; then
    ok "sesja „Kafel” widoczna dla menedżera logowania"
else warn "brak poprawnego kafel.desktop w wayland-sessions (instalacja go dodaje)"; fi

dm=$(systemctl status display-manager 2>/dev/null | sed -n 's/.*Main PID.*(\(.*\)).*/\1/p' | head -1)
[ -n "$dm" ] && ok "menedżer logowania: $dm" || warn "nie wykryto menedżera logowania (sesję można uruchomić z TTY: kafel-session)"

have dbus-run-session && ok "dbus-run-session" || warn "brak dbus-run-session (potrzebne tylko bez magistrali sesji)"
have dbus-update-activation-environment && ok "dbus-update-activation-environment" || warn "brak dbus-update-activation-environment – portale mogą nie widzieć Kafla"
if busctl --system list --no-legend 2>/dev/null | grep -q '^org.freedesktop.UDisks2 '; then ok "pendrive'y i dyski: UDisks2"
else warn "brak UDisks2 (pakiet udisks2) – pendrive'y nie będą się montować"; fi
if busctl --system list --no-legend 2>/dev/null | grep -q '^org.freedesktop.Accounts '; then ok "konta użytkowników: AccountsService"
else warn "brak AccountsService (pakiet accountsservice) – w Ustawieniach zmienisz tylko własne hasło"; fi
if command -v ffmpeg >/dev/null; then ok "nagrywanie ekranu: ffmpeg"
else warn "brak ffmpeg (Fedora: ffmpeg-free) – nagrywanie ekranu nie zadziała"; fi
if ls /usr/lib64/security/pam_kwallet5.so /usr/lib/security/pam_kwallet5.so /usr/lib/*/security/pam_kwallet5.so >/dev/null 2>&1; then ok "portfel haseł otwiera się przy logowaniu: pam-kwallet"
else warn "brak pam-kwallet (Debian: libpam-kwallet5, Arch: kwallet-pam) – portfel haseł zapyta o hasło po zalogowaniu"; fi
# okno z hasłem administratora rysuje Kafel; hasło sprawdza pomocnik z pakietu polkit
pa=$(findhelper polkit-agent-helper-1 polkit-1 policykit-1)
if [ -n "$pa" ] || [ -e /run/polkit/agent-helper.socket ]; then ok "agent polkit: wbudowany (pomocnik: ${pa:-gniazdo systemd})"
else warn "brak polkit-agent-helper-1 (pakiet polkit) – okna z hasłem administratora się nie pojawią"; fi
[ -n "$(ls /usr/share/xdg-desktop-portal/portals/*.portal /usr/local/share/xdg-desktop-portal/portals/*.portal 2>/dev/null)" ] && ok "portale XDG (okna plików itp.)" || warn "brak portali XDG"
[ -S "${XDG_RUNTIME_DIR:-/run/user/$(id -u)}/pipewire-0" ] && ok "PipeWire (dźwięk, udostępnianie ekranu)" || warn "PipeWire nie działa – bez dźwięku i udostępniania ekranu"
if { ldconfig -p 2>/dev/null || /sbin/ldconfig -p 2>/dev/null; } | grep -q "libpam.so.0" && [ -n "$(pamfile kscreensaver)$(pamfile login)" ]; then ok "PAM (blokada ekranu: $(pamfile kscreensaver || true)$( [ -z "$(pamfile kscreensaver)" ] && pamfile login))"; else warn "brak libpam lub usługi PAM – blokada ekranu będzie wyłączona"; fi
if [ -x build-host/kafel ] && build-host/kafel --has-kms; then ok "gesty gładzika: przez libseat (grupa input niepotrzebna)"; elif id -nG | tr ' ' '\n' | grep -qx input; then ok "grupa input (gesty gładzika przez libinput)"; else warn "gesty gładzika wymagają trybu KMS albo grupy input; patrz Ustawienia → Gesty"; fi
[ -f protocols/wlr-output-management-unstable-v1.xml ] && ok "protokół zarządzania wyjściami (zmiana rozdzielczości)" || warn "brak protocols/wlr-output-management-unstable-v1.xml – bez zmiany rozdzielczości"
if [ -n "$(findhelper xdg-desktop-portal)" ]; then ok "xdg-desktop-portal (przez niego OBS, Meet… proszą o udostępnienie ekranu)"; else warn "brak xdg-desktop-portal – bez udostępniania ekranu w OBS/przeglądarkach ($(inst xdg-desktop-portal))"; fi
[ -e /usr/share/xdg-desktop-portal/portals/kafel.portal ] && ok "portal udostępniania ekranu Kafla (kafel.portal)" || warn "brak /usr/share/xdg-desktop-portal/portals/kafel.portal – instaluje go scripts/install.sh"
if [ -S "${XDG_RUNTIME_DIR:-/run/user/$(id -u)}/pipewire-0" ]; then ok "PipeWire działa (obraz udostępnianego ekranu)"; else warn "PipeWire nie działa – udostępnianie ekranu nie zadziała"; fi
[ -f build-host/qt-plugins/styles/libkafel.so ] && ok "styl Qt „Kafel” zbudowany (motywy aplikacji)" || warn "brak stylu Qt „Kafel” (build-host/qt-plugins/styles/libkafel.so) – programy Qt użyją motywu KDE"
if have xwayland-satellite && have Xwayland; then ok "xwayland-satellite + Xwayland (programy X11: Steam, Java, starsze aplikacje)"
else
    sat=""; [ -z "$(pkg xwayland-satellite)" ] && sat="; xwayland-satellite ze źródeł: cargo install --git https://github.com/Supreeeme/xwayland-satellite"
    warn "brak xwayland-satellite lub Xwayland – działają tylko programy Wayland ($(inst xwayland-satellite xwayland)$sat)"
fi
have localectl && ok "localectl (język systemu)" || warn "brak localectl – bez zmiany języka"
have gsettings && ok "gsettings (motyw GTK)" || warn "brak gsettings – motyw ciemny nie obejmie GTK ($(inst gsettings))"
have fusermount3 && ok "fusermount3 (telefony i aparaty przez USB)" || warn "brak fusermount3 – bez plików z telefonu ($(inst fuse3))"
have nmcli && ok "nmcli (sieć w zasobniku)" || warn "brak nmcli – bez wskaźnika sieci ($(inst nmcli))"
[ -n "$(ls /sys/class/backlight 2>/dev/null)" ] && ok "podświetlenie ekranu (klawisze jasności przez logind)"
if grep -q "kafel-dmabuf" build-host/kafel 2>/dev/null; then ok "wtyczka kafel-dmabuf wbudowana (GPU aplikacji)"
else warn "wtyczka kafel-dmabuf niezbudowana – aplikacje OpenGL będą liczone procesorem (prywatne nagłówki Qt: $(inst qt-private), potem scripts/build-host.sh)"; fi
if busctl --user list 2>/dev/null | grep -q "org.kde.StatusNotifierWatcher"; then
    warn "w bieżącej sesji działa inny StatusNotifierWatcher (Plasma) – to normalne tutaj; w sesji Kafla jego rolę przejmie Kafel"
fi
echo
[ $bad = 0 ] && echo "Gotowe do instalacji: scripts/install.sh, a potem test bez wylogowania: scripts/test-session.sh" || echo "Napraw pozycje BRAK i uruchom ponownie."
exit $bad
