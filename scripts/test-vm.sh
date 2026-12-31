#!/bin/bash
# Test prawdziwej sesji Kafla w maszynie wirtualnej (QEMU/KVM w kontenerze): Fedora z autologowaniem na tty1,
# sesja logind, karta virtio-gpu z KMS, wejście virtio. Sprawdza tryb KMS (Kafel bez hosta) tak, jak na sprzęcie –
# bez ryzyka dla działającego pulpitu. Wymaga: docker/podman, /dev/kvm, ok. 4 GB miejsca w ~/.cache/kafel-vm.
#
#   scripts/test-vm.sh smoke        całość: przygotowanie (raz), start VM, build-host -> VM, test, zrzuty
#   scripts/test-vm.sh smoke-soft   to samo w trybie programowym (zapasowy tryb sesji: linuxfb, bez EGL/GBM)
#   scripts/test-vm.sh setup|start|push|session|stop
#   scripts/test-vm.sh shot PLIK.png | key COMBO (np. ctrl-alt-f2, meta_l-r, ret) | type "TEKST" | click X Y | rclick X Y
#   scripts/test-vm.sh blank [software]  wygaszanie ekranu: DPMS wyłączony/włączony, budzenie klawiszem, zmiana konsoli
#   scripts/test-vm.sh sleep        uśpienie i wybudzenie maszyny: najpierw ekran blokady, potem sen (na końcu VM zatrzymana)
#   scripts/test-vm.sh power        przycisk zasilania (ACPI) i pokrywa (uinput) z prawdziwym logind; na końcu uśpienie (VM zatrzymana)
#   scripts/test-vm.sh poweroff     „Zamknij” na ekranie blokady naprawdę wyłącza maszynę (logind)
#   scripts/test-vm.sh night [software]  światło nocne: krzywe gamma przez DRM, ponownie po zmianie konsoli
#   scripts/test-vm.sh scanout      program na pełnym ekranie wprost z jego bufora
#   scripts/test-vm.sh rotate       obracanie ekranu: z Ustawień i z czujnika położenia
#   scripts/test-vm.sh share-screen udostępnianie wybranego monitora na dwóch wyjściach (vkms)
#   scripts/test-vm.sh terminal     kafel-terminal z ../Kafel-Pliki: klawiatura, vim, htop, mc, karty, skala
#   scripts/test-vm.sh screencast   udostępnianie ekranu jak OBS: portal -> Kafel (wybór w oknie) -> klatka z PipeWire
#   scripts/test-vm.sh remote       zdalne sterowanie: zgoda w oknie, klawisze i mysz przez portal, z obrazem i bez, blokada
#   scripts/test-vm.sh kdeconnect   prawdziwy KDE Connect: drugi egzemplarz jako telefon steruje myszą i pisze
#   scripts/test-vm.sh capture [deskflow]  wspólna mysz i klawiatura: Input Leap, przejście przez krawędź ekranu, powrót, Super+Esc
#   scripts/test-vm.sh screenshot   zrzuty w sesji KMS: Print (cały ekran w natywnej rozdzielczości), Shift+Print (obszar)
#   scripts/test-vm.sh pointer      gra w sesji KMS: zablokowany wskaźnik i ruch względny myszy (libinput)
#   scripts/test-vm.sh input        ustawienia myszy, gładzika i klawiatury na żywo (wirtualne urządzenia uinput)
#   scripts/test-vm.sh touch        ekran dotykowy: palce na ekranie przy wygaszeniu i zmianie konsoli nie psują dalszego dotyku;
#                                   klawiatura ekranowa palcem: Uruchom (nic do programu z tyłu) i hasło na ekranie blokady
#   scripts/test-vm.sh access       dostępność: lupa, klawisze trwałe, mysz z klawiatury, wysoki kontrast
#   scripts/test-vm.sh reader       czytnik ekranu: prawdziwa Orca w sesji KMS – uruchamianie, Insert i Caps Lock, zdania powłoki, blokada, program
#   scripts/test-vm.sh restore      przywracanie okien po wylogowaniu, awarii i ponownym uruchomieniu maszyny (ok. 3 min)
#   scripts/test-vm.sh crash        awaria Kafla w sesji KMS: wznowienie na tej samej karcie, okna, mysz i klawiatura, blokada (ok. 1 min)
#   scripts/test-vm.sh restore-screens  to samo na dwóch ekranach (vkms) i po odłączeniu drugiego
#   scripts/test-vm.sh time         data i czas: zmiana strefy i skok zegara widoczne od razu, zmiana z Ustawień (polkit)
#   scripts/test-vm.sh audio        dźwięk: urządzenia, programy, profile, klawisze
#   scripts/test-vm.sh notes        dźwięki powiadomień (nagranie z wyjścia karty)
#   scripts/test-vm.sh network [wifi|firmowa|certyfikat|vpn]  sieć: emulowane Wi-Fi (tests/wifi_lab.sh), 802.1X, WireGuard i OpenVPN
#   scripts/test-vm.sh bluetooth    parowanie: kod, odmowa, z telefonu, zablokowany ekran, PIN, klawiatura
#   scripts/test-vm.sh phone        telefon MTP (QEMU usb-mtp), partycje dysku wbudowanego, nośnik niesformatowany
#   scripts/test-vm.sh disks        pendrive'y: montowanie, wysuwanie, zajęty, wyrwany, zaszyfrowany, zablokowany ekran
#   scripts/test-vm.sh record       nagranie ekranu z dźwiękiem: prawdziwy ffmpeg i PipeWire, film sprawdzony ffprobe (ffmpeg też na komputerze)
#   scripts/test-vm.sh printers     prawdziwy CUPS i wirtualna drukarka IPP: usługa, dodanie z adresu, strona testowa, kolejka, usunięcie z hasłem
#   scripts/test-vm.sh keys         diody i Num Lock po zalogowaniu, Caps Lock po powrocie z innej konsoli, Compose i martwe klawisze w polach Kafla
#   scripts/test-vm.sh wallet       logowanie przez SDDM: portfel KDE otwarty bez pytania, portal Secret, „Zmień użytkownika” do ekranu SDDM i powrót
#   scripts/test-vm.sh users        konta: własne hasło (passwd), nazwa, obraz, nowe konto (polkit), przełączenie na jego sesję, usunięcie
#   scripts/test-vm.sh polkit       okno hasła administratora (agent polkit): pkexec, złe hasło, anulowanie, próba przejęcia klawiatury
#   scripts/test-vm.sh presentation czas wyświetlenia klatek (wp_presentation) z page flip karty: vsync, kolejne vblank
#   scripts/test-vm.sh cursor       kursor po dotknięciu krawędzi okna palcem (virtio-multitouch) wraca do zwykłego
#   scripts/test-vm.sh tablet       rysik (zwp_tablet_v2): wirtualny rysik uinput -> libinput -> program do rysowania
#   scripts/test-vm.sh layout       kolejność, główny i wyłączony ekran bez wylogowania (karta vkms); scale – skala interfejsu;
#   scripts/test-vm.sh lid          zamknięta pokrywa z drugim monitorem (vkms): panel gaśnie, pulpit przechodzi i wraca
#   scripts/test-vm.sh global-shortcuts  skróty programów w tle przez prawdziwy xdg-desktop-portal
#   scripts/test-vm.sh portal-parent [v1]  okno wyboru pliku z portalu GTK przypięte do programu (xdg_foreign)
#   scripts/test-vm.sh mirror       kopia ekranu głównego na drugim (vkms): obraz, kursor, dotyk, obrót, zmiany układu
#                                       screen-scale – osobna skala każdego ekranu
#   scripts/test-vm.sh focus        klikanie w okna na dwóch monitorach (vkms): klawiatura od razu trafia do klikniętego
#   scripts/test-vm.sh unplug       monitor odłączony w czasie snu (razem z wybudzeniem) i przy świecącym ekranie (vkms)
#   scripts/test-vm.sh multi        dwa monitory w trybie KMS: wirtualna karta vkms z dwoma wyjściami (configfs),
#                                   okna na obu ekranach, odłączenie i podłączenie monitora w trakcie sesji
#   scripts/test-vm.sh ssh POLECENIE | log
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
REPO="$PWD"
V="${KAFEL_VM_DIR:-$HOME/.cache/kafel-vm}"
ENGINE="$(command -v docker || command -v podman || true)"
IMG_URL="${KAFEL_VM_IMAGE:-https://ftp.icm.edu.pl/pub/Linux/fedora/linux/releases/44/Cloud/x86_64/images/Fedora-Cloud-Base-Generic-44-1.7.x86_64.qcow2}"
W=1280; H=800
mkdir -p "$V"

qmp() { "$ENGINE" exec -i kafel-vm socat - "UNIX-CONNECT:$V/qmp.sock" <<< "{\"execute\":\"qmp_capabilities\"}
$1" | tail -n +3; }
hmp() { qmp "{\"execute\":\"human-monitor-command\",\"arguments\":{\"command-line\":\"$1\"}}" >/dev/null; }
abs() { echo "{\"type\":\"abs\",\"data\":{\"axis\":\"x\",\"value\":$(( $1 * 32767 / W ))}},{\"type\":\"abs\",\"data\":{\"axis\":\"y\",\"value\":$(( $2 * 32767 / H ))}}"; }
vssh() { ssh -q -i "$V/id_kafel" -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=5 -p 2222 tester@127.0.0.1 "$@"; }
crun() { "$ENGINE" run --rm --security-opt label=disable -v "$V:$V" -w "$V" kafel-qemu "$@"; }

setup() {
    [ -n "$ENGINE" ] || { echo "potrzebny docker albo podman"; exit 1; }
    # docker otwiera urządzenie jako root; podman bez roota potrzebuje dostępu użytkownika
    [ -r /dev/kvm ] || { [ "$(basename "$ENGINE")" = docker ] && [ -e /dev/kvm ]; } || { echo "brak dostępu do /dev/kvm"; exit 1; }
    "$ENGINE" image inspect kafel-qemu >/dev/null 2>&1 || \
        printf 'FROM fedora:44\nRUN dnf -y install qemu-system-x86 qemu-img genisoimage socat && dnf clean all\n' | "$ENGINE" build -q -t kafel-qemu -
    [ -s "$V/fedora44.qcow2" ] || { echo "== pobieranie obrazu Fedora Cloud"; curl -fL -o "$V/fedora44.qcow2" "$IMG_URL" || exit 1; }
    [ -f "$V/id_kafel" ] || ssh-keygen -q -t ed25519 -N "" -f "$V/id_kafel"
    cat > "$V/user-data" <<EOF
#cloud-config
users:
  - name: tester
    plain_text_passwd: kafel
    lock_passwd: false
    groups: [wheel]
    shell: /bin/bash
    ssh_authorized_keys: ["$(cat "$V/id_kafel.pub")"]
    sudo: "ALL=(ALL) NOPASSWD:ALL"
packages: [qt6-qtbase, qt6-qtbase-gui, qt6-qtdeclarative, qt6-qtwayland, qt6-qtsvg, libseat, libinput, mesa-dri-drivers,
           mesa-libgbm, mesa-libEGL, google-noto-sans-fonts, xkeyboard-config, pipewire-libs, glib2, dbus-daemon, libxkbcommon]
write_files:
  - path: /etc/systemd/system/getty@tty1.service.d/autologin.conf
    content: |
      [Service]
      ExecStart=
      ExecStart=-/sbin/agetty --autologin tester --noclear %I \$TERM
  - path: /etc/profile.d/kafel.sh
    content: |
      if [ "\$(tty)" = /dev/tty1 ] && [ -x /opt/kafel/kafel-session ] && [ ! -e /tmp/kafel-stop ]; then
          /opt/kafel/kafel-session
      fi
runcmd:
  - [mkdir, -p, /opt/kafel]
  - [chown, tester, /opt/kafel]
  - [touch, /var/tmp/cloud-ready]
EOF
    printf 'instance-id: kafel-vm-1\nlocal-hostname: kafelvm\n' > "$V/meta-data"
    if [ ! -f "$V/disk.qcow2" ]; then
        crun bash -c 'genisoimage -quiet -output seed.iso -volid cidata -joliet -rock user-data meta-data &&
                      qemu-img create -q -f qcow2 -F qcow2 -b fedora44.qcow2 disk.qcow2 20G'
    fi
}

start() {
    "$ENGINE" ps --format '{{.Names}}' | grep -qx kafel-vm && return 0
    "$ENGINE" rm -f kafel-vm >/dev/null 2>&1
    "$ENGINE" run -d --name kafel-vm --net=host --device /dev/kvm --security-opt label=disable -v "$V:$V" -w "$V" kafel-qemu \
        qemu-system-x86_64 -enable-kvm -m 3072 -smp 4 -cpu host -drive file=disk.qcow2,if=virtio -cdrom seed.iso \
        -device virtio-vga -display none -device virtio-keyboard-pci -device virtio-tablet-pci -device virtio-multitouch-pci -device virtio-mouse-pci \
        -netdev user,id=n,hostfwd=tcp:127.0.0.1:2222-:22 -device virtio-net-pci,netdev=n \
        -audiodev none,id=snd -device intel-hda -device hda-duplex,audiodev=snd \
        -qmp "unix:$V/qmp.sock,server,nowait" -serial "file:$V/serial.log" >/dev/null
    echo "== czekam na maszynę (pierwszy start: instalacja pakietów, kilka minut)"
    for _ in $(seq 1 450); do vssh "test -e /var/tmp/cloud-ready" 2>/dev/null && return 0; sleep 2; done
    echo "maszyna nie wstała – $V/serial.log"; exit 1
}

push() {
    [ -x build-host/kafel ] || scripts/build-host.sh >/dev/null
    vssh "rpm -q pipewire-libs >/dev/null || sudo dnf -y -q install pipewire-libs >/dev/null"   # Kafel łączy się z PipeWire
    sed -e 's|^KAFEL_BIN=.*|KAFEL_BIN="/opt/kafel/kafel"|' build-host/kafel-session > "$V/kafel-session.vm"
    tar -C build-host -cf - kafel kafel-guard kafel-mtp kafel-settings qt-plugins | vssh "tar -C /opt/kafel -xf -"
    vssh "cat > /opt/kafel/kafel-session && chmod +x /opt/kafel/kafel-session" < "$V/kafel-session.vm"
    vssh "echo LANG=C.UTF-8 | sudo tee /etc/locale.conf >/dev/null; echo 'export LANG=C.UTF-8' | sudo tee /etc/profile.d/00-jezyk.sh >/dev/null"   # Kafel po polsku (testy szukają polskich napisów)
}

session() {   # (ponowny) start sesji na tty1; $1 = tryb z ~/.config/kafel/session-mode (np. software), $2 = system.json
    vssh "pkill -x kafel; rm -f /tmp/kafel-stop; rm -rf ~/.config/kafel ~/.local/state/kafel
          if [ -n '${1:-}' ]; then mkdir -p ~/.config/kafel && echo '${1:-}' > ~/.config/kafel/session-mode; fi
          if [ -n '${2:-}' ]; then mkdir -p ~/.config/kafel && echo '${2:-}' > ~/.config/kafel/system.json; fi
          sudo chvt 1; sudo systemctl restart getty@tty1"   # chvt: sesja dostanie kartę tylko na aktywnej konsoli
    # czekamy, aż Kafel zgłosi gotowość (po zimnym starcie maszyny trwa to dłużej)
    for _ in $(seq 1 60); do vssh "grep -q 'gniazdo Wayland' ~/.local/state/kafel/session.log" 2>/dev/null && break; sleep 2; done
    sleep 3
}

shot() { qmp "{\"execute\":\"screendump\",\"arguments\":{\"filename\":\"$V/shot.png\",\"format\":\"png\"}}" >/dev/null; sleep 0.5; cp "$V/shot.png" "$1"; }
key() { hmp "sendkey $1"; }
typetext() { local t="$1" c k i; for ((i = 0; i < ${#t}; i++)); do c="${t:$i:1}"
    case "$c" in " ") k=spc ;; ".") k=dot ;; "-") k=minus ;; "/") k=slash ;; ":") k=shift-semicolon ;; ">") k=shift-dot ;; [A-Z]) k="shift-${c,,}" ;; *) k="$c" ;; esac; hmp "sendkey $k"; sleep 0.05; done; }
click() { local b=${3:-left}
    # najpierw piksel obok: ta sama pozycja co ostatnio (np. z poprzedniej sesji) nie daje zdarzenia ruchu,
    # a świeżo uruchomiony Kafel nie zna stanu urządzenia absolutnego – kliknięcie trafiłoby w środek ekranu
    qmp "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[$(abs "$(( $1 + 1 ))" "$(( $2 + 1 ))")]}}" >/dev/null; sleep 0.05
    qmp "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[$(abs "$1" "$2")]}}" >/dev/null; sleep 0.1
    qmp "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[{\"type\":\"btn\",\"data\":{\"down\":true,\"button\":\"$b\"}}]}}" >/dev/null; sleep 0.08
    qmp "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[{\"type\":\"btn\",\"data\":{\"down\":false,\"button\":\"$b\"}}]}}" >/dev/null; }

smoke() {   # $1 = software: tryb programowy
    local soft="${1:-}"
    setup; start; push; session "$soft"
    local out="$V/smoke${soft:+-$soft}"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    log() { vssh "cat ~/.local/state/kafel/session.log" 2>/dev/null; }
    if [ -n "$soft" ]; then
        log | grep -q "kafel-session: tryb programowy" && ok "sesja w trybie programowym" || bad "nie wystartował tryb programowy"
    else
        log | grep -q "kafel-session: tryb KMS (GPU)" && ok "sesja w trybie KMS (GPU)" || bad "nie wystartował tryb KMS"
    fi
    log | grep -q "miejsce .* otwarte (libseat)" && ok "miejsce (seat) z logind przez libseat" || bad "brak libseat"
    log | grep -q "KMS: urządzenie wejścia .*Keyboard" && ok "wejście: klawiatura przez libinput" || bad "brak klawiatury"
    local plat=eglfs; [ -n "$soft" ] && plat=linuxfb
    log | grep -q "gniazdo Wayland .*platforma $plat" && ok "Kafel działa na $plat" || bad "Kafel nie wystartował na $plat"
    shot "$out/1-start.png"
    typetext ustaw; sleep 1.5; shot "$out/2-szukaj.png"; key esc; sleep 1
    key meta_l-r; sleep 1.5; typetext /opt/kafel/kafel-settings; key ret; sleep 6; shot "$out/3-program.png"
    log | grep -q "okno zmapowane: kafel-settings" && ok "program Wayland uruchomiony i zmapowany" || bad "okno programu się nie pojawiło"
    click 190 268; sleep 1.5; shot "$out/4-klik.png"
    key ctrl-alt-f2; sleep 3; shot "$out/5-tty2.png"; key ctrl-alt-f1; sleep 3; shot "$out/6-powrot.png"
    log | grep -q "konsola nieaktywna" && [ "$(log | grep "kafel: konsola" | tail -1)" = "kafel: konsola aktywna" ] && ok "przełączenie VT tam i z powrotem" || bad "przełączanie VT"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel"; sleep 4; shot "$out/7-wylogowanie.png"
    log | grep -q "kafel-session: koniec" && ok "wylogowanie: sesja zakończona, konsola tekstowa wraca" || bad "sesja nie zakończyła się"
    vssh "test ! -e ~/.local/state/kafel/shared-appearance.json" && ok "wspólny wygląd przywrócony" || bad "migawka wyglądu została"
    echo "zrzuty (wyjście karty graficznej VM): $out/"
    return $fail
}

# Wygaszanie ekranu w prawdziwej sesji: „minuta” = 2 s, wygaszenie po 3 „minutach” (6 s); stan wyjścia z sysfs (DPMS)
sleep_lock() {
    setup; start; push; session
    local out="$V/sleep"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    log() { vssh "cat ~/.local/state/kafel/session.log" 2>/dev/null; }
    vssh "systemd-inhibit --list --no-legend" | grep -q "Kafel.*sleep.*delay" && ok "logind: Kafel wstrzymuje uśpienie (delay)" || bad "brak blokady delay w logind"
    shot "$out/1-przed.png"
    vssh "sudo systemctl suspend" ; sleep 5
    qmp '{"execute":"query-status"}' | grep -q '"suspended"' && ok "maszyna uśpiona" || bad "maszyna nie zasnęła: $(qmp '{"execute":"query-status"}')"
    hmp system_wakeup
    for _ in $(seq 20); do vssh true && break; sleep 1; done
    log | grep "uśpienie dozwolone"
    log | grep -q "uśpienie dozwolone – ekran blokady widoczny" && ok "uśpienie dopiero po pokazaniu blokady" || bad "blokada nie była widoczna przed uśpieniem"
    sleep 1
    vssh "systemd-inhibit --list --no-legend" | grep -q "Kafel.*sleep.*delay" && ok "po wybudzeniu blokada delay wzięta od nowa" || bad "po wybudzeniu brak blokady delay"
    # virtio-gpu i wejście virtio nie wracają po S3 (czarna także konsola tekstowa, zero zdarzeń w /dev/input),
    # więc obrazu po wybudzeniu tu nie sprawdzimy, a maszyna nie nadaje się do następnych testów
    "$ENGINE" rm -f kafel-vm >/dev/null
    return $fail
}

lid() { vssh "echo $1 > /tmp/lid"; }      # 1 = zamknięta
lid_device() {   # pokrywa laptopa z uinput
    vssh "sudo modprobe uinput; mkfifo /tmp/lid 2>/dev/null; cat > /tmp/lid.py" <<'PY'
import fcntl, os, struct
f = os.open('/dev/uinput', os.O_WRONLY)
fcntl.ioctl(f, 0x40045564, 5); fcntl.ioctl(f, 0x4004556d, 0)       # EV_SW, SW_LID
os.write(f, struct.pack('80sHHHHi', b'Lid Switch (test)', 0x19, 1, 5, 1, 0) + bytes(4 * 64 * 4)); fcntl.ioctl(f, 0x5501)
while True:
    for line in open('/tmp/lid'):
        os.write(f, struct.pack('qqHHi', 0, 0, 5, 0, int(line)) + struct.pack('qqHHi', 0, 0, 0, 0, 0))
PY
    vssh "sudo setsid -f python3 /tmp/lid.py >/dev/null 2>&1 </dev/null"; sleep 1.5
}

# Przyciski zasilania i pokrywa: logind widzi te same urządzenia, więc bez blokady Kafla sam wyłączyłby albo uśpił maszynę
power_buttons() {
    setup; start; push
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null"
    conf() { vssh "mkdir -p ~/.config/kafel; echo '{\"power\":{\"lockMinutes\":0,\"blankMinutes\":0,$1}}' > ~/.config/kafel/system.json"; sleep 1; }
    session; conf '"lidAction":"lock"'
    local out="$V/power"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    st() { vssh "python3 -c 'import json; s=json.load(open(\"/tmp/kafel-wm.json\")); print($1)'"; }
    is() { local got; for _ in $(seq 12); do got="$(st "$2")"; [ "$got" = "$3" ] && { ok "$1"; return; }; sleep 0.4; done; bad "$1 ($2 = $got)"; }
    asleep() { qmp '{"execute":"query-status"}' | grep -q '"suspended"'; }
    lid_device
    vssh "systemd-inhibit --list --no-legend" | grep "Kafel.*block" | grep -q "handle-power-key.*handle-lid-switch" && ok "logind: przyciski i pokrywę ma Kafel" || bad "brak blokady: $(vssh 'systemd-inhibit --list --no-legend')"
    vssh "udevadm info -q property -p /sys/class/input/\$(basename \$(ls -d /sys/devices/virtual/input/input*/event* | tail -1))" | grep -q "ID_INPUT_SWITCH=1" && ok "pokrywa widoczna dla logind i libinput" || bad "urządzenie pokrywy bez ID_INPUT_SWITCH"
    is "monitor maszyny liczy się jako wbudowany" 's["power"]["docked"]' False
    hmp system_powerdown; is "przycisk zasilania (ACPI): okno zamiast wyłączenia" 's["power"]["menu"]' True; shot "$out/1-okno.png"
    key esc; is "Esc zamyka okno" 's["power"]["menu"]' False
    lid 1; is "pokrywa zamknięta: blokada" 's["locked"]' True; is "…i wygaszony ekran" 's["blanked"]' True
    [ "$(vssh 'cat /sys/class/drm/card*-Virtual-1/dpms')" = Off ] && ok "…wyjście karty wyłączone" || bad "wyjście karty dalej włączone"
    lid 0; is "otwarcie włącza ekran" 's["blanked"]' False; is "…dalej zablokowany" 's["locked"]' True; sleep 1; shot "$out/2-otwarta.png"
    conf '"lidAction":"nothing"'; lid 1; sleep 3; is "„Nic nie rób”: ekran zostaje włączony" 's["blanked"]' False
    asleep && bad "maszyna zasnęła mimo „Nic nie rób”" || ok "…maszyna nie śpi (logind też nie reaguje)"
    # pm_test=freezer: pełny cykl logind i zamrożenie procesów na 5 s, ale urządzenia działają (virtio-gpu po S3 nie wraca)
    lid 0; vssh "echo freezer | sudo tee /sys/power/pm_test" >/dev/null; conf '"lidAction":"suspend"'
    naps() { vssh "sudo journalctl -b -k --no-pager | grep -c 'PM: suspend entry'"; }
    until_naps() { for _ in $(seq "$2"); do [ "$(naps || echo 0)" -ge "$1" ] 2>/dev/null && return 0; sleep 1; done; return 1; }
    local n; n="$(naps)"; lid 1
    until_naps $((n + 1)) 6 && ok "zamknięcie usypia" || bad "zamknięcie nie uśpiło"
    until_naps $((n + 2)) 30 && ok "obudzona z zamkniętą pokrywą zasypia ponownie" || bad "z zamkniętą pokrywą nie zasnęła ponownie"
    sleep 6; lid 0; n="$(naps)"; is "po otwarciu ekran włączony" 's["blanked"]' False; sleep 18
    [ "$(naps)" = "$n" ] && ok "…i komputer już nie zasypia" || bad "zasnęła z otwartą pokrywą"; shot "$out/3-po-wybudzeniu.png"
    vssh "echo none | sudo tee /sys/power/pm_test" >/dev/null; key sleep
    for _ in $(seq 12); do asleep && break; sleep 0.5; done; asleep && ok "klawisz uśpienia: prawdziwe uśpienie maszyny" || bad "klawisz uśpienia nie uśpił maszyny"
    hmp system_wakeup; for _ in $(seq 15); do vssh true && break; sleep 0.5; done
    vssh "grep -E 'pokrywa|TypeError|ReferenceError' ~/.local/state/kafel/session.log; sudo rm -f /etc/profile.d/00-kafel-test.sh; rm -f ~/.config/kafel/system.json; sync"
    "$ENGINE" rm -f kafel-vm >/dev/null      # po S3 virtio nie wraca (jak w teście sleep)
    return $fail
}

# Nagrywanie ekranu (src/recorder.*): sesja KMS, prawdziwy ffmpeg i dźwięk z monitora wyjścia; film ściągnięty i sprawdzony tutaj
record() {
    command -v ffprobe >/dev/null || { echo "POMINIĘTO: brak ffprobe na komputerze"; return 77; }
    setup; start; push
    vssh "rpm -q ffmpeg-free pipewire wireplumber pipewire-utils kernel-modules-\$(uname -r) >/dev/null || sudo dnf -y -q install ffmpeg-free pipewire wireplumber pipewire-utils kernel-modules-\$(uname -r) >/dev/null 2>&1
          sudo modprobe snd-hda-intel; printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null; rm -f ~/.config/kafel/system.json; rm -rf ~/Videos/'Nagrania ekranu'
          systemctl --user restart wireplumber pipewire; pkill -x pw-play; pkill -x pw-cat
          python3 -c \"
import wave,math,array
w=wave.open('/tmp/ton440.wav','wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(48000)
w.writeframes(array.array('h',[int(9000*math.sin(i*2*math.pi*440/48000)) for i in range(48000*60)]).tobytes()); w.close()\"; wpctl set-volume @DEFAULT_AUDIO_SINK@ 1.0"
    session
    local out="$V/record"; mkdir -p "$out"; rm -f "$out"/*
    local fail=0 got n
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    st() { echo "python3 -c 'import json,sys; s=json.load(open(\"/tmp/kafel-wm.json\")); r=s[\"record\"]; sys.exit(not ($1))'"; }
    is() { local i; for i in $(seq 25); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; shot "$out/blad-$SECONDS.png"; }
    key esc; key meta_l-shift-r; is "panel nagrywania" "$(st 'r["open"] and r["available"]')"; sleep 0.5; shot "$out/1-panel.png"
    key ret; is "nagrywa" "$(st 'r["state"]=="recording"')"
    sleep 1.5; vssh "nohup pw-play /tmp/ton440.wav >/dev/null 2>&1 </dev/null &"; sleep 1; key meta_l-r; sleep 0.8; typetext "abc"; sleep 1.2; vssh "pkill -x pw-play; pkill -x pw-cat"; sleep 1; shot "$out/2-zegar.png"
    vssh "ps -o %cpu,ni,args -C ffmpeg | cut -c1-90; ps -o %cpu,args -C kafel | tail -1 | cut -c1-60"
    key esc; key meta_l-shift-r; is "zapisane" "$(st 'r["state"]==""')"
    vssh "cat ~/Videos/'Nagrania ekranu'/*" > "$out/film"; vssh "ls -l ~/Videos/'Nagrania ekranu'; grep -a 'nagrywanie' ~/.local/state/kafel/session.log | tail -5"
    got="$(ffprobe -v error -count_frames -show_entries stream=codec_name,width,height,nb_read_frames,duration -of csv=p=0 "$out/film")"; echo "$got"
    [ "$(grep -c . <<< "$got")" = 2 ] && grep -q '1280,800' <<< "$got" && ok "film z obrazem 1280×800 i dźwiękiem" || bad "film: $got"
    # klatki na bieżąco: bez cyfry odliczania na początku, zegar na filmie zgodny z czasem filmu (bufor sprzed kilku klatek)
    for n in 0.05 3.7; do ffmpeg -v error -y -ss $n -i "$out/film" -frames:v 1 -vf "crop=100:100:590:350,format=gray" -f rawvideo "$out/srodek-$n"; done
    python3 -c "import sys; sys.exit(max(open('$out/srodek-0.05','rb').read()) > 190)" && ok "na początku filmu nie ma odliczania" || bad "odliczanie na filmie"
    # pole z wynikiem zegara (sekundy) zmienia się co sekundę: liczymy różne obrazy
    n="$(ffmpeg -v error -i "$out/film" -vf "fps=30,crop=70:30:1170:765" -f framemd5 - | awk -F, '!/^#/{print $NF}' | uniq | wc -l)"
    [ "$n" -ge 7 ] && ok "zegar na filmie zmienia się co sekundę" || bad "zegar na filmie: $n zmian"; rm -f "$out"/srodek-*
    # dźwięk: cisza, ton, cisza – długość tonu i jego częstotliwość; obraz: okno Uruchom na drugiej połowie
    ffmpeg -v error -y -i "$out/film" -ac 1 -ar 48000 -f s16le "$out/dzwiek.raw"; ffmpeg -v error -y -ss 0.2 -i "$out/film" -frames:v 1 "$out/3-poczatek.png"; ffmpeg -v error -y -ss 5 -i "$out/film" -frames:v 1 "$out/4-dalej.png"
    n="$(python3 - "$out/dzwiek.raw" <<'P'
import array, sys
a = array.array('h', open(sys.argv[1], 'rb').read()); B = 480
loud = [i for i in range(len(a) // B) if max(map(abs, a[i * B:i * B + B])) > 200]
if not loud: print("cisza"); sys.exit()
part = a[loud[0] * B + 9600:loud[0] * B + 57600]; hz = sum(1 for x, y in zip(part, part[1:]) if x < 0 <= y) / (len(part) / 48000)
gaps = (loud[-1] - loud[0] + 1) - len(loud)
print("dobrze" if loud[0] > 80 and 200 < len(loud) < 700 and abs(hz - 440) < 6 and gaps < 3 else "źle", f"od {loud[0] / 100} s, {len(loud) / 100} s, {hz:.0f} Hz, przerwy {gaps}")
P
)"; [[ "$n" == dobrze* ]] && ok "dźwięk komputera: $n" || bad "dźwięk: $n"
    vssh "grep -qE 'TypeError|ReferenceError' ~/.local/state/kafel/session.log" && bad "błędy QML w logu" || ok "log bez błędów QML"
    # brutalne wyłączenie Kafla: ffmpeg widzi koniec danych i domyka plik
    vssh "rm -f ~/Videos/'Nagrania ekranu'/*"; key meta_l-shift-r; sleep 0.8; key ret; is "drugie nagranie" "$(st 'r["state"]=="recording"')"; sleep 2; vssh "touch /tmp/kafel-stop; pkill -KILL -x 'kafel-guard|kafel'"; sleep 2.5
    vssh "cat ~/Videos/'Nagrania ekranu'/*" > "$out/film-po-awarii"; [ "$(ffprobe -v error -count_frames -select_streams v -show_entries stream=nb_read_frames -of csv=p=0 "$out/film-po-awarii" 2>/dev/null | tr -dc 0-9)" -gt 30 ] 2>/dev/null && ok "po zabiciu Kafla film się otwiera" || bad "film po awarii"
    vssh "sudo rm -f /etc/profile.d/00-kafel-test.sh; rm -rf ~/Videos/'Nagrania ekranu' /tmp/ton440.wav; sync"; rm -f "$out/dzwiek.raw"
    echo "zrzuty: $out/"
    return $fail
}

# Drukarki (src/printers.*, src/ipp.*): CUPS z drukarką udawaną przez ippeveprinter, która zapisuje wydruki do /tmp/spool
# Prywatność: pytanie o położenie (prawdziwy GeoClue), ikony mikrofonu i kamery (vivid: wprost i przez PipeWire), uprawnienia Flatpaka, zgody portalu
privacy() {
    setup; start; push
    vssh "rpm -q flatpak v4l-utils pipewire-gstreamer geoclue2-demos >/dev/null || sudo dnf -y -q install flatpak v4l-utils pipewire-gstreamer geoclue2-demos >/dev/null 2>&1
          printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null; sudo modprobe vivid; sudo systemctl stop geoclue
          rm -rf ~/.local/share/flatpak/overrides ~/.local/share/flatpak/app/org.test.Proba; mkdir -p ~/.local/share/flatpak/app/org.test.Proba/current/active
          printf '[Application]\nname=org.test.Proba\n\n[Context]\nshared=network;ipc;\nsockets=pulseaudio;\ndevices=all;\nfilesystems=xdg-download;\n' > ~/.local/share/flatpak/app/org.test.Proba/current/active/metadata"
    session
    local out="$V/privacy"; mkdir -p "$out"; rm -f "$out"/*; local fail=0 env='export XDG_RUNTIME_DIR=/run/user/$(id -u) DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/$(id -u)/bus;'
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-15}"); do vssh "$env $2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.4; done; bad "$1"; shot "$out/blad-$SECONDS.png"; }
    st() { echo "python3 -c 'import json,sys; s=json.load(open(\"/tmp/kafel-wm.json\")); sys.exit(not ($1))'"; }
    bg() { vssh "$env nohup $1 </dev/null >/tmp/$2.log 2>&1 &"; }
    # GeoClue pyta tylko o programy z Flatpaka, a poznaje je po nazwie grupy systemd
    where() { vssh "pkill -f demos/where-am-i"; sleep 0.5; bg "${1:+systemd-run --user --scope -q --unit=app-flatpak-org.test.Proba-$RANDOM} /usr/libexec/geoclue-2.0/demos/where-am-i -t 40" where; }
    location() { vssh "python3 -c 'import json,os; p=os.path.expanduser(\"~/.config/kafel/system.json\"); d=json.load(open(p)); d[\"location\"]=$1; open(p,\"w\").write(json.dumps(d))'"; sleep 0.8; }
    key esc; is "nic nie używa: bez ikony" "$(st 's["privacyTip"]=="" and "privacy" not in s["traySlots"]')"
    where; is "domyślnie nikt nie dostaje położenia" "grep -qi disabled /tmp/where.log"
    key meta_l-r; sleep 0.8; typetext "/opt/kafel/kafel-settings --page privacy"; key ret; sleep 2.5; key meta_l-up; sleep 1.2; shot "$out/1-strona.png"
    click 1142 434; is "włączone w Ustawieniach" "grep -q '\"enabled\": true' ~/.config/kafel/system.json"
    where flatpak; is "pytanie o położenie" "$(st 's["location"]["shown"] and s["location"]["app"]=="org.test.Proba"')"; sleep 0.5; shot "$out/2-pytanie.png"
    key ret; sleep 0.5; is "Enter nic nie potwierdza" "$(st 's["location"]["shown"]')" 2
    key esc; is "odmowa zapamiętana" "grep -q 'org.test.Proba\": false' ~/.config/kafel/system.json"; is "program nie dostał położenia" "grep -qi rejected /tmp/where.log"; sleep 0.5; shot "$out/3-zapamietany.png"
    where flatpak; sleep 1.5; is "drugi raz nie pyta" "$(st 'not s["location"]["shown"] and not s["location"]["inUse"]')" 3
    location '{"enabled": True, "apps": {"org.test.Proba": True}}'; where flatpak; is "dozwolony: ikona położenia" "$(st 's["location"]["inUse"] and "org.test.Proba" in s["privacyTip"]')"
    bg "pw-record /tmp/m.wav" rec; is "ikona mikrofonu" "$(st '"Mikrofon: pw-" in s["privacyTip"]')"
    bg "v4l2-ctl -d /dev/\$(basename \$(dirname \$(grep -l vid-cap /sys/class/video4linux/*/name))) --stream-mmap --stream-count=100000" v4l; is "kamera otwarta wprost" "$(st '"Kamera: v4l2-ctl" in s["privacyTip"]')"; sleep 0.5; shot "$out/4-w-uzyciu.png"
    location '{"enabled": False, "apps": {}}'; is "wyłączenie zatrzymuje śledzenie" "$(st 'not s["location"]["inUse"]')"
    vssh "pkill v4l2-ctl; pkill pw-record; pkill -f demos/where-am-i"; is "po zamknięciu ikony znikają" "$(st 's["privacyTip"]==""')"
    bg "gst-launch-1.0 pipewiresrc target-object=v4l2_input.platform-vivid.0 ! video/x-raw ! videoconvert ! fakesink" gst
    is "kamera przez PipeWire" "$(st '"Kamera: gst-launch" in s["privacyTip"]')"; vssh "pkill gst-launch"; is "i znika" "$(st 's["privacyTip"]==""')"
    click 740 612; sleep 1; shot "$out/5-uprawnienia.png"
    local store="busctl --user call org.freedesktop.impl.portal.PermissionStore /org/freedesktop/impl/portal/PermissionStore org.freedesktop.impl.portal.PermissionStore GetPermission sss devices camera org.test.Proba"
    click 787 576; is "zgoda na kamerę w portalu" "$store | grep -q '\"yes\"'"
    click 715 576; is "zgoda cofnięta" "$store | grep -q 'as 0'"
    click 888 171; is "sieć odebrana (potwierdza flatpak)" "flatpak override --user --show org.test.Proba | grep -q 'shared=!network'"; sleep 0.7; shot "$out/6-bez-sieci.png"
    click 888 171; is "przywrócona: plik zmian znika" "[ ! -e ~/.local/share/flatpak/overrides/org.test.Proba ]"
    vssh "grep -aE 'ReferenceError|TypeError|Unable to assign' ~/.local/state/kafel/session.log" && bad "błędy QML" || ok "log bez błędów QML"
    echo "zrzuty: $out/"
    return $fail
}

# Czcionki, kursor (sprzętowy, zmiana w trakcie), kosz i aktualizacje: prawdziwy PackageKit z instalacją przy ponownym uruchomieniu
system_pages() {
    setup; start; push
    vssh "rpm -q PackageKit breeze-cursor-theme adwaita-cursor-theme >/dev/null || sudo dnf -y -q install PackageKit breeze-cursor-theme adwaita-cursor-theme >/dev/null 2>&1
          printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null
          pkill -x kafel; sleep 3; rm -f ~/.config/kdeglobals ~/.config/kcminputrc ~/.config/gtk-?.0/settings.ini     # sesja najpierw kończy przywracanie, session() kasuje migawkę
          export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/\$(id -u)/bus; for k in font-name document-font-name monospace-font-name cursor-theme cursor-size; do gsettings reset org.gnome.desktop.interface \$k; done
          sudo sed -i '/^includepkgs=/d' /etc/dnf/dnf.conf; echo 'includepkgs=which,xxhash-libs,zchunk-libs' | sudo tee -a /etc/dnf/dnf.conf >/dev/null
          sudo dnf -yq downgrade which xxhash-libs zchunk-libs >/dev/null 2>&1; sudo rm -rf /system-update /var/lib/PackageKit/prepared-update /var/lib/PackageKit/offline-update-competed; sudo systemctl stop packagekit
          rm -rf ~/.local/share/Trash ~/Projekt; mkdir -p ~/Projekt ~/.local/share/Trash/files ~/.local/share/Trash/info; head -c 900M /dev/zero > ~/Projekt/duzy; head -c 700M /dev/zero > ~/.local/share/Trash/files/stary; echo x > ~/.local/share/Trash/info/stary.trashinfo"
    session
    local out="$V/system"; mkdir -p "$out"; rm -f "$out"/*; local fail=0 env='export XDG_RUNTIME_DIR=/run/user/$(id -u) DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/$(id -u)/bus;'
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-12}"); do vssh "$env $2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.4; done; bad "$1"; shot "$out/blad-$SECONDS.png"; }
    page() { vssh "pkill kafel-settings"; key meta_l-r; sleep 0.8; typetext "/opt/kafel/kafel-settings --page $1"; key ret; sleep "${2:-2.5}"; key meta_l-up; sleep 1; }
    local gs="gsettings get org.gnome.desktop.interface" log='~/.local/state/kafel/session.log' plane="sudo sh -c 'cat /sys/kernel/debug/dri/*/state' | grep -c 'size=64x64'"
    key esc; local font planes; font="$(vssh "$env $gs font-name")"; planes="$(vssh "$plane")"
    page fonts; click 740 402; is "czcionka w programach GTK i KDE" "$gs font-name | grep -q 'Adwaita Mono 10' && grep -q '^font=Adwaita Mono,10' ~/.config/kdeglobals"; sleep 0.5; shot "$out/1-czcionka.png"
    click 740 339; is "„jak w systemie” przywraca poprzednią" "[ \"\$($gs font-name)\" = \"$font\" ] && ! grep -qs Adwaita ~/.config/kdeglobals ~/.config/gtk-3.0/settings.ini"
    page themes; for _ in 1 2 3 4 5 6; do click 740 600 wheel-down; done; sleep 0.5; click 1000 534; is "nowy kursor sprzętowy bez wylogowania" "grep -aq 'kursory z motywu Breeze_Light (24' $log"
    is "kursor w programach" "$gs cursor-theme | grep -q Breeze_Light && grep -q '^cursorTheme=Breeze_Light' ~/.config/kcminputrc"
    click 1075 344; sleep 0.5; shot "$out/2-kursor.png"; key down; key down; key ret; is "większy kursor" "grep -aqE 'kursory z motywu Breeze_Light \((32|48)' $log"; click 300 600; sleep 0.5
    [ "${planes:-0}" -gt 0 ] && [ "$(vssh "$plane")" = "$planes" ] && ok "kursor dalej jest na ekranie (warstwa sprzętowa)" || bad "warstwy karty: było $planes, jest $(vssh "$plane")"
    key meta_l-r; sleep 0.8; typetext "sleep 77"; key ret; is "nowy program dostaje kursor" "tr '\\0' '\\n' < /proc/\$(pgrep -nx sleep)/environ | grep -q XCURSOR_THEME=Breeze_Light"
    page storage 4; shot "$out/3-miejsce.png"; click 867 365; sleep 0.5; is "jedno kliknięcie nie opróżnia kosza" "[ -s ~/.local/share/Trash/files/stary ]" 2; shot "$out/4-kosz.png"; click 867 365; is "kosz opróżniony" "[ -z \"\$(ls ~/.local/share/Trash/files ~/.local/share/Trash/info | grep stary)\" ]"
    sleep 1.5; click 700 301; sleep 1.5; shot "$out/5-katalog.png"
    page updates 7; shot "$out/6-aktualizacje.png"; click 1088 316; is "aktualizacje pobrane i czekają na uruchomienie" "test -L /system-update" 100; sleep 1.5; shot "$out/7-pobrane.png"
    is "nic jeszcze nie zainstalowane" "! rpm -q which | grep -q \"\$(sudo dnf -q repoquery --latest-limit=1 --qf '%{version}-%{release}' which)\"" 1
    vssh "pkill -x kafel"; sleep 3; is "po wylogowaniu dawny kursor i czcionka" "! grep -qs Breeze_Light ~/.config/kcminputrc && ! $gs cursor-theme | grep -q Breeze_Light"
    vssh "rm -f /tmp/przed; sudo systemctl reboot"; sleep 25; is "zainstalowane przy uruchamianiu" "test ! -e /tmp/przed && test ! -L /system-update && [ \"\$(rpm -q which --qf '%{version}-%{release}')\" = \"\$(sudo dnf -q repoquery --latest-limit=1 --qf '%{version}-%{release}' which)\" ]" 60
    session; key esc; page updates 7; shot "$out/8-po-aktualizacji.png"
    vssh "grep -aE 'ReferenceError|TypeError|Unable to assign' $log" && bad "błędy QML" || ok "log bez błędów QML"
    vssh "sudo sed -i '/^includepkgs=/d' /etc/dnf/dnf.conf; rm -rf ~/Projekt"; echo "zrzuty: $out/"
    return $fail
}

printers() {
    setup; start; push
    vssh "rpm -q cups cups-client cups-printerapp cups-filters avahi >/dev/null || sudo dnf -y -q install cups cups-client cups-printerapp cups-filters avahi >/dev/null 2>&1
          printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null; pkill ippeveprinter; rm -rf /tmp/spool ~/.cups; mkdir -p /tmp/spool
          sudo sed -i 's/^SystemGroup.*/SystemGroup sys root wheel/' /etc/cups/cups-files.conf; sudo systemctl restart cups avahi-daemon; for p in \$(lpstat -e 2>/dev/null); do sudo lpadmin -x \$p; done
          (nohup ippeveprinter -k -p 8631 -d /tmp/spool 'Wirtualna drukarka' >/tmp/ipp.log 2>&1 </dev/null &); sudo systemctl disable --now cups.service cups.socket cups.path 2>/dev/null; sudo rm -f /run/cups/cups.sock"
    session
    local out="$V/printers"; mkdir -p "$out"; rm -f "$out"/*; local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-15}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.4; done; bad "$1"; shot "$out/blad-$SECONDS.png"; }
    auth() { is "$1" "python3 -c 'import json,sys; s=json.load(open(\"/tmp/kafel-wm.json\")); sys.exit(not s[\"auth\"][\"shown\"])'"; sleep 0.5; shot "$out/haslo-$SECONDS.png"; typetext kafel; key ret; }
    key esc; key meta_l-r; sleep 0.8; typetext "/opt/kafel/kafel-settings --page printers"; key ret; sleep 2.5; key meta_l-up; sleep 1.2; shot "$out/1-brak-uslugi.png"
    click 1120 185; auth "uruchomienie usługi: pytanie o hasło"; is "CUPS działa i jest włączony na stałe" "systemctl -q is-active cups && systemctl -q is-enabled cups && test -S /run/cups/cups.sock"; sleep 4; shot "$out/2-pusta.png"
    click 740 253; sleep 5; shot "$out/3-dodawanie.png"; typetext "localhost:8631"; sleep 0.2; key ret
    is "drukarka dodana z adresu, bez sterownika i bez hasła" "lpstat -v localhost | grep -q ipp://localhost:8631/ipp/print" 30
    is "pierwsza drukarka jest domyślna" "grep -q '^Default localhost' ~/.cups/lpoptions"; sleep 1.2; shot "$out/4-dodana.png"
    click 740 258; sleep 0.8; shot "$out/5-okno.png"; click 453 381; is "strona testowa wydrukowana" "ls /tmp/spool | grep -q strona_testowa" 40; is "kolejka pusta po wydruku" "[ -z \"\$(lpstat -o)\" ]" 60; sleep 3.5; shot "$out/6-po-wydruku.png"
    click 600 353; is "wstrzymana" "lpstat -p localhost | grep -q disabled"; sleep 1; shot "$out/7-wstrzymana.png"
    click 453 353; is "wydruk czeka w kolejce" "lpstat -o | grep -q localhost-"; sleep 1.2; shot "$out/8-kolejka.png"
    click 862 480; is "anulowany" "[ -z \"\$(lpstat -o)\" ]"; sleep 1.2; shot "$out/9-anulowany.png"
    click 600 381; is "wznowiona" "lpstat -p localhost | grep -q idle"; sleep 1
    # konto, którego CUPS nie uważa za administratora: zmiana idzie przez okno hasła
    vssh "sudo sed -i 's/^SystemGroup.*/SystemGroup root/' /etc/cups/cups-files.conf; sudo systemctl restart cups"; sleep 4; shot "$out/10-wznowiona.png"
    click 520 528; sleep 0.4; shot "$out/11-na-pewno.png"; is "jedno kliknięcie nie usuwa" "lpstat -v localhost"; click 520 528; auth "bez uprawnień w CUPS: pytanie o hasło"
    is "drukarka usunięta" "! lpstat -v localhost"; sleep 1; shot "$out/12-usunieta.png"
    click 740 253; sleep 3; click 475 416; auth "szukanie bez uprawnień: pytanie o hasło"; sleep 6; shot "$out/13-znalezione.png"; key esc; sleep 0.5
    click 740 185; sleep 3; typetext "socket://localhost:9100"; sleep 1.5; click 640 484; typetext "laserjet"; sleep 0.5; click 640 527; sleep 0.3; shot "$out/14-sterownik.png"; click 398 696
    auth "dodanie ze sterownikiem: pytanie o hasło"; is "drukarka ze sterownikiem z listy" "lpstat -v localhost | grep -q socket://localhost:9100 && lpstat -l -p localhost | grep -qi 'enabled' && sudo grep -qi laserjet /etc/cups/ppd/localhost.ppd" 30; sleep 1; shot "$out/15-ze-sterownikiem.png"
    vssh "sudo lpadmin -x localhost"
    vssh "grep -qE 'TypeError|ReferenceError|kafel-settings.*Error' ~/.local/state/kafel/session.log" && bad "błędy QML w logu" || ok "log bez błędów QML"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; pkill ippeveprinter; sudo sed -i 's/^SystemGroup.*/SystemGroup sys root wheel/' /etc/cups/cups-files.conf; rm -rf /tmp/spool ~/.cups; sudo rm -f /etc/profile.d/00-kafel-test.sh; sync"
    echo "zrzuty: $out/"
    return $fail
}

# Blokady klawiatury i składanie znaków (KmsInput): diody z /sys, stan u programu z WAYLAND_DEBUG, znaki w polach Kafla przez
# okno Uruchom (polecenie tworzy plik o nazwie z wpisanych znaków)
keys() {
    setup; start; push; session "" '{"keyboard":{"layouts":[{"layout":"us","variant":""}],"numLock":true,"compose":"menu"}}'
    local out="$V/keys"; mkdir -p "$out"; rm -f "$out"/*; local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq 8); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; shot "$out/blad-$SECONDS.png"; }
    led() { is "$1" "[ \"\$(cat /sys/class/leds/*::$2/brightness | sort -u)\" = $3 ]"; }      # $2 = numlock|capslock; wszystkie klawiatury
    # wpisuje w oknie Uruchom „touch /tmp/kz-” i dalej podane klawisze; plik ma mieć nazwę $2
    field() { local n="$1" want="$2" k; shift 2; vssh "rm -f /tmp/kz-*"; key meta_l-r; sleep 0.7; typetext "touch /tmp/kz-"; for k in "$@"; do key "$k"; sleep 0.05; done; sleep 0.2; key ret; is "$n" "[ -e '/tmp/kz-$want' ]"; key esc; }
    # klawisz w działającym programie: ostatnie zablokowane modyfikatory, jakie dostał (2 = Caps, 16 = Num)
    client() { is "$1" "[ \"\$(grep -aoE 'wl_keyboard[@#][0-9]+\.modifiers\([0-9]+, [0-9]+, [0-9]+, [0-9]+' /tmp/kz.log | tail -1 | grep -oE '[0-9]+$')\" = $2 ]"; }
    vssh "ls /sys/class/leds | tr '\n' ' '"; echo
    led "Num Lock włączony po zalogowaniu: dioda" numlock 1
    led "…Caps Lock zgaszony" capslock 0
    key esc
    field "klawiatura numeryczna pisze cyfry" 5 kp_5
    field "Compose + ' + e = é" é compose apostrophe e
    field "nieudane złożenie nic nie wpisuje" x compose q x
    vssh 'K=$(pgrep -x kafel); eval $(tr "\0" "\n" < /proc/$K/environ | grep -E "^XDG_RUNTIME_DIR=" | sed "s/^/export /")
          export QT_QPA_PLATFORM=wayland WAYLAND_DISPLAY=$(grep -o "gniazdo Wayland kafel-[0-9]*" ~/.local/state/kafel/session.log | tail -1 | cut -d" " -f3)
          WAYLAND_DEBUG=client nohup /opt/kafel/kafel-settings --page keyboard > /tmp/kz.log 2>&1 </dev/null &'
    sleep 2.5; client "nowy program widzi Num Lock" 16
    key caps_lock; led "Caps Lock: dioda" capslock 1; client "…i program" 18
    vssh "sudo chvt 3; sleep 1; sudo chvt 1"; sleep 2
    led "powrót z innej konsoli: dioda Caps Lock" capslock 1; led "…i Num Lock" numlock 1
    key shift; client "…stan u programu ten sam" 18
    vssh "rm -f /tmp/KZ"; key meta_l-r; sleep 0.7; key caps_lock; typetext "touch /tmp/"; key caps_lock; key k; key z; key ret; is "…a w polu Kafla dalej wielkie litery" "[ -e /tmp/KZ ]"
    key caps_lock; led "Caps Lock wyłączony" capslock 0
    key meta_l-up; sleep 0.5; for _ in 1 2 3 4 5 6 7 8 9; do click 900 600 wheel-down; done; sleep 0.6; shot "$out/1-ustawienia.png"
    vssh "pkill -x kafel-settings; cd ~/.config/kafel && echo '{\"keyboard\":{\"layouts\":[{\"layout\":\"us\",\"variant\":\"intl\"}],\"numLock\":true}}' > n.json && mv n.json system.json"; sleep 1
    led "zmiana układu nie gasi Num Lock" numlock 1
    field "martwy klawisz: ' + e = é" é apostrophe e
    key num_lock; led "Num Lock wyłączony" numlock 0
    vssh "grep -qE 'TypeError|ReferenceError' ~/.local/state/kafel/session.log" && bad "błędy QML w logu" || ok "log bez błędów QML"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; rm -f /tmp/kz* /tmp/KZ; ! pgrep -x kafel" && ok "Kafel kończy się czysto" || bad "Kafel nie kończy się"
    echo "zrzuty: $out/"
    return $fail
}

# Portfel haseł KDE (src/wallet.*): prawdziwe logowanie przez SDDM z pam-kwallet. Potem maszyna wraca do logowania na tty1
wallet() {
    setup; start; push
    vssh "rpm -q sddm pam-kwallet kf6-kwallet libsecret xdg-desktop-portal >/dev/null || sudo dnf -y -q install sddm pam-kwallet kf6-kwallet libsecret xdg-desktop-portal >/dev/null 2>&1; rpm -q gnome-keyring >/dev/null && sudo dnf -y -q remove gnome-keyring >/dev/null 2>&1
          printf '[Desktop Entry]\nType=Application\nName=Kafel\nExec=/opt/kafel/kafel-session\nDesktopNames=Kafel\n' | sudo tee /usr/share/wayland-sessions/kafel.desktop >/dev/null
          printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null; sudo mkdir -p /usr/local/share/xdg-desktop-portal
          touch /tmp/kafel-stop; pkill -x kafel; pkill ksecretd; pkill kwalletd6; rm -rf ~/.local/share/kwalletd ~/.config/kwalletrc ~/.config/kafel; sudo systemctl stop getty@tty1"
    vssh "sudo tee /usr/local/share/xdg-desktop-portal/kafel-portals.conf >/dev/null" < data/kafel-portals.conf
    local out="$V/wallet"; mkdir -p "$out"; rm -f "$out"/*
    local fail=0 bus="export XDG_RUNTIME_DIR=/run/user/1000 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus;"
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq 20); do vssh "$bus $2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.4; done; bad "$1"; shot "$out/blad-$SECONDS.png"; }
    st() { echo "python3 -c 'import json,sys; s=json.load(open(\"/tmp/kafel-wm.json\")); sys.exit(not ($1))'"; }
    login() { vssh "rm -f /tmp/kafel-wm.json; sudo systemctl restart sddm"; sleep 5; shot "$out/$1-sddm.png"; click 767 489; typetext kafel; key ret; is "$2" "$(st 's["screens"] and not s["locked"]')"; sleep 1.5; }
    login 1 "logowanie przez SDDM"
    is "portfel powstał i jest otwarty" "busctl --user get-property org.freedesktop.secrets /org/freedesktop/secrets/collection/kdewallet org.freedesktop.Secret.Collection Locked | grep -q false"
    is "zapis hasła bez pytania" "echo tajne | timeout 4 secret-tool store --label=proba kafel proba"
    login 2 "drugie logowanie"
    is "hasło do odczytania bez pytania" "[ \"\$(timeout 4 secret-tool lookup kafel proba)\" = tajne ]"
    is "…przez KWallet, jak Chrome" "timeout 4 busctl --user call org.kde.kwalletd6 /modules/kwalletd6 org.kde.KWallet open sxs kdewallet 0 chromium | grep -q '^i [1-9]'"
    is "jeden portfel" "[ \$(pgrep -xc ksecretd) = 1 ]"
    is "portal Secret dla Flatpaków" "busctl --user introspect org.freedesktop.portal.Desktop /org/freedesktop/portal/desktop org.freedesktop.portal.Secret | grep -q RetrieveSecret"
    key esc; key meta_l-r; sleep 0.8; typetext "/opt/kafel/kafel-settings --page users"; key ret; sleep 2.5; key meta_l-up; sleep 1; for _ in 1 2 3 4 5 6 7 8; do click 900 600 wheel-down; done; sleep 0.5; shot "$out/3-ustawienia.png"
    # ekran blokady → „Zmień użytkownika” → SDDM na drugiej konsoli; zalogowanie tej samej osoby wraca do jej sesji
    key meta_l-l; is "blokada" "$(st 's["locked"]')"; sleep 0.5; key spc; sleep 0.7; key backspace; shot "$out/4-blokada.png"; local tty; tty="$(vssh 'cat /sys/class/tty/tty0/active')"
    click "$SWITCH_USER_X" 752; is "„Zmień użytkownika”: ekran logowania na innej konsoli" "[ \$(cat /sys/class/tty/tty0/active) != $tty ] && pgrep -f sddm-greeter"; sleep 4; shot "$out/5-sddm.png"
    vssh "sudo chvt ${tty#tty}"; sleep 1; key spc; sleep 0.4; key backspace; typetext kafel; key ret; is "powrót i odblokowanie" "$(st 'not s["locked"]')"
    vssh "grep -qE 'TypeError|ReferenceError' ~/.local/state/kafel/session.log" && bad "błędy QML w logu" || ok "log bez błędów QML"
    vssh "touch /tmp/kafel-stop; sudo systemctl stop sddm; pkill -x kafel; pkill ksecretd; pkill kwalletd6; sudo rm -f /usr/share/wayland-sessions/kafel.desktop /etc/profile.d/00-kafel-test.sh; rm -rf ~/.local/share/kwalletd ~/.config/kwalletrc; sync"
    echo "zrzuty: $out/"
    return $fail
}
SWITCH_USER_X=897

# Strona Użytkownicy z prawdziwym AccountsService, passwd i logind (czytnik palców: scripts/test-users.sh, z atrapą)
users() {
    setup; start; push
    vssh "rpm -q accountsservice >/dev/null || sudo dnf -y -q install accountsservice >/dev/null 2>&1
          printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null
          sudo pkill -u anna; sudo userdel -rf anna 2>/dev/null; sudo usermod -c '' tester; sudo rm -f /var/lib/AccountsService/{icons,users}/{tester,anna}
          echo tester:kafel | sudo chpasswd; sudo systemctl restart accounts-daemon; rm -f ~/.config/kafel/system.json; mkdir -p ~/Pictures; rm -f ~/Pictures/obraz.png
          python3 -c \"import zlib,struct; c=lambda t,d: struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d)); open('Pictures/obraz.png','wb').write(b'\\x89PNG\\r\\n\\x1a\\n'+c(b'IHDR',struct.pack('>IIBBBBB',900,600,8,2,0,0,0))+c(b'IDAT',zlib.compress((b'\\0'+bytes((30,160,90))*900)*600))+c(b'IEND',b''))\"" 2>/dev/null
    session
    local out="$V/users"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq 12); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.4; done; bad "$1"; shot "$out/blad-$SECONDS.png"; }
    st() { echo "python3 -c 'import json,sys; s=json.load(open(\"/tmp/kafel-wm.json\")); sys.exit(not ($1))'"; }
    login() { echo "echo '$2' | sudo -u nobody su $1 -c true"; }
    key esc; key meta_l-r; sleep 0.8; typetext "/opt/kafel/kafel-settings --page users"; key ret; sleep 2.5; key meta_l-up; sleep 1.2; shot "$out/1-strona.png"

    click 1122 479; sleep 0.7; typetext "zle"; key ret; typetext "Nowe-haslo-77"; key ret; typetext "Nowe-haslo-77"; key ret; sleep 3.5; shot "$out/2-zle-haslo.png"
    is "złe obecne hasło nic nie zmienia" "$(login tester kafel)"
    typetext "kafel"; key ret; sleep 0.2; key ret; sleep 0.2; key ret; sleep 2
    is "własne hasło zmienione bez administratora" "$(login tester Nowe-haslo-77)"; shot "$out/3-po-zmianie.png"
    vssh "echo tester:kafel | sudo chpasswd"
    click 1122 416; sleep 0.7; typetext "Jan Tester"; key ret; is "wyświetlana nazwa" "getent passwd tester | grep -q ':Jan Tester:'"
    sleep 0.6; click 1122 351; sleep 1.5; shot "$out/4-obraz.png"; click 390 260
    is "obraz konta: kwadrat w AccountsService" "file -L /var/lib/AccountsService/icons/tester | grep -q 'PNG.*512 x 512\|PNG.*600 x 600'"; sleep 0.8; shot "$out/5-konto.png"

    click 1100 604; sleep 0.8; typetext "Anna Nowak"; key tab; key tab; typetext "Tajne-haslo-5"; key ret; typetext "Tajne-haslo-5"; shot "$out/6-nowe-konto.png"; key ret
    is "nowe konto: pytanie o hasło administratora" "$(st 's["auth"]["shown"]')"; sleep 0.5; typetext "kafel"; key ret
    is "konto powstało (nazwa z imienia)" "getent passwd anna | grep -q ':Anna Nowak:'"; is "…zwykłe" "! id -nG anna | grep -qw wheel"
    is "…z podanym hasłem" "$(login anna Tajne-haslo-5)"; sleep 1; shot "$out/7-dwa-konta.png"

    # sesja drugiej osoby na drugiej konsoli – jak po „Zmień użytkownika” i zalogowaniu
    vssh "sudo systemd-run -q --collect -p User=anna -p PAMName=login -p TTYPath=/dev/tty4 -p StandardInput=tty sleep 90"; sleep 2; shot "$out/8-zalogowana.png"
    click "$SWITCH_X" 604; is "„Przełącz”: jej konsola na ekranie" "[ \$(cat /sys/class/tty/tty0/active) = tty4 ]"; is "…a ekran Kafla zablokowany" "$(st 's["locked"]')"
    vssh "sudo chvt 1; sleep 1; sudo pkill -u anna sleep"; sleep 1; key spc; sleep 0.5; key backspace; typetext "kafel"; key ret; is "powrót i odblokowanie hasłem" "$(st 'not s["locked"]')"
    sleep 1.5; shot "$out/9-wylogowana.png"; click 500 604; sleep 0.6; shot "$out/10-rozwiniete.png"; click "$DELETE_X" 660; sleep 0.8; shot "$out/11-usuwanie.png"; click 470 455; sleep 1
    vssh "$(st 's["auth"]["shown"]')" && { typetext "kafel"; key ret; }
    is "konto usunięte" "! getent passwd anna"; is "…pliki zostały" "sudo test -d /home/anna"
    vssh "grep -E 'Error|konta:' ~/.local/state/kafel/session.log; sudo rm -rf /home/anna; sudo usermod -c '' tester; sudo rm -f /etc/profile.d/00-kafel-test.sh ~/Pictures/obraz.png; sync"
    echo "zrzuty: $out/"
    return $fail
}
SWITCH_X=1080; DELETE_X=760

poweroff_lock() {
    setup; start; push; session
    local out="$V/poweroff"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    vssh 'loginctl lock-session $(loginctl list-sessions --no-legend | awk "/seat0/ {print \$1}")'; sleep 1.5; shot "$out/1-blokada.png"
    key spc; sleep 1; shot "$out/2-logowanie.png"
    # „Zamknij” na ekranie blokady (bez otwartych programów – bez pytania): prawdziwe PowerOff przez logind
    click $((W - 58)) $((H - 45))
    for _ in $(seq 30); do "$ENGINE" ps --format '{{.Names}}' | grep -qx kafel-vm || break; sleep 1; done
    "$ENGINE" ps --format '{{.Names}}' | grep -qx kafel-vm && bad "„Zamknij” nie wyłączyło maszyny" || ok "„Zamknij” wyłącza komputer przez logind"
    echo "zrzuty: $out/"
    return $fail
}

blank() {   # $1 = software: tryb programowy
    local soft="${1:-}"
    setup; start; push
    vssh "echo 'export KAFEL_TEST_MINUTE_MS=2000' | sudo tee /etc/profile.d/kafel-test.sh >/dev/null"
    session "$soft" '{"power": {"lockMinutes": 0, "blankMinutes": 3}}'
    vssh "sudo rm -f /etc/profile.d/kafel-test.sh"
    local out="$V/blank${soft:+-$soft}"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    log() { vssh "cat ~/.local/state/kafel/session.log" 2>/dev/null; }
    dpms() { vssh "cat /sys/class/drm/card*-*/dpms 2>/dev/null | head -1"; }
    waitfor() { for _ in $(seq 1 "$2"); do [ "$(dpms)" = "$1" ] && return 0; sleep 1; done; return 1; }
    [ "$(dpms)" = On ] && ok "ekran włączony po starcie" || bad "DPMS po starcie: $(dpms)"
    shot "$out/1-start.png"
    waitfor Off 20 && ok "po bezczynności wyjście wyłączone (DPMS Off)" || bad "ekran nie zgasł (DPMS: $(dpms))"
    log | grep -q "kafel: ekran wygaszony" && ok "Kafel zgłasza wygaszenie" || bad "brak wpisu o wygaszeniu"
    shot "$out/2-wygaszony.png"
    key a; sleep 2
    [ "$(dpms)" = On ] && ok "klawisz budzi ekran (DPMS On)" || bad "klawisz nie obudził ekranu (DPMS: $(dpms))"
    shot "$out/3-obudzony.png"      # ekran Start bez wyszukiwania „a”: zdarzenie budzące nie trafia dalej
    key b; sleep 1.5; shot "$out/4-pisanie.png"; key esc
    # zmiana konsoli przy wygaszonym ekranie: po powrocie ekran włączony, obraz Kafla
    waitfor Off 20 || bad "ekran nie zgasł drugi raz"
    vssh "sudo chvt 2"; sleep 3; vssh "sudo chvt 1"; sleep 3
    [ "$(dpms)" = On ] && ok "powrót na konsolę Kafla przy wygaszonym ekranie: ekran włączony" || bad "po powrocie DPMS: $(dpms)"
    shot "$out/5-po-konsoli.png"
    waitfor Off 20 && ok "…i znowu gaśnie po bezczynności" || bad "nie gaśnie po powrocie z konsoli"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel"; sleep 4
    log | grep -q "kafel-session: koniec" && ok "wylogowanie przy wygaszonym ekranie" || bad "sesja nie zakończyła się"
    [ "$(dpms)" = On ] && ok "po wylogowaniu konsola tekstowa z włączonym ekranem" || bad "po wylogowaniu DPMS: $(dpms)"
    shot "$out/6-wylogowanie.png"
    echo "zrzuty: $out/"
    return $fail
}

# Światło nocne na prawdziwej karcie (krzywe gamma przez DRM): włączone od startu, po zmianie konsoli ponownie
night() {   # $1 = software: tryb programowy
    local soft="${1:-}"
    setup; start; push
    session "$soft" '{"nightLight": {"mode": "always", "temperature": 3000}}'
    local out="$V/night${soft:+-$soft}"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    log() { vssh "cat ~/.local/state/kafel/session.log" 2>/dev/null; }
    sleep 3
    shot "$out/1-cieplo.png"
    if ! vssh "python3 -" < tests/drm_gamma_size.py | grep -q "gamma_size [1-9]"; then
        # virtio-gpu nie ma krzywych gamma: Kafel ma to rozpoznać (bez przełącznika w zasobniku) i działać dalej
        log | grep -q "światło nocne:" && bad "sterownik bez gamma, a Kafel zgłasza krzywe" \
            || ok "sterownik bez krzywych gamma (gamma_size 0): Kafel nie zgłasza światła nocnego"
        vssh "pgrep -x kafel >/dev/null" && ok "Kafel działa" || bad "Kafel nie działa"
        vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel"; sleep 4
        echo "POMINIĘTO: krzywe na karcie – ten sterownik ich nie ma (sprawdź na sprzęcie: dziennik „światło nocne: … K”)"
        return $fail
    fi
    if log | grep -q "światło nocne: 3000 K"; then
        ok "karta przyjęła krzywe gamma: 3000 K"
    else
        bad "brak krzywych gamma"; log | grep -i "nocne" | tail -3
    fi
    local n=$(log | grep -c "światło nocne: 3000 K")
    vssh "sudo chvt 2"; sleep 3; vssh "sudo chvt 1"; sleep 4
    [ "$(log | grep -c "światło nocne: 3000 K")" -gt "$n" ] && ok "po powrocie na konsolę krzywe ustawione ponownie" \
        || bad "po powrocie z konsoli krzywe nie zostały ustawione"
    shot "$out/2-po-konsoli.png"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel"; sleep 4
    log | grep -q "kafel-session: koniec" && ok "wylogowanie" || bad "sesja nie zakończyła się"
    echo "zrzuty: $out/"
    return $fail
}

# Udostępnianie ekranu tak jak OBS/przeglądarka: xdg-desktop-portal -> portal Kafla (kafel.portal); okno wyboru
# w Kaflu (klik „Udostępnij”), na końcu klatka odebrana ze strumienia PipeWire.
# Zrzuty ekranu w sesji KMS (grabWindow na karcie): Print – cały ekran W×H, Shift+Print – zaznaczony obszar
screenshot() {
    setup; start; push; session
    local out="$V/screenshot"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    size() { vssh "python3 -c 'import sys; d=open(sys.argv[1],\"rb\").read(24); print(int.from_bytes(d[16:20],\"big\"), int.from_bytes(d[20:24],\"big\"))' \"$1\""; }
    newest() { vssh "ls -t ~/Pictures/Zrzuty\\ ekranu/*.png ~/Obrazy/Zrzuty\\ ekranu/*.png 2>/dev/null | head -1"; }
    key esc; sleep 1
    vssh "rm -rf ~/Pictures/Zrzuty\\ ekranu ~/Obrazy/Zrzuty\\ ekranu"
    key print; sleep 2
    local f; f="$(newest)"
    [ -n "$f" ] && [ "$(size "$f")" = "$W $H" ] && ok "Print: cały ekran $W×$H ($f)" || bad "Print: ${f:-brak pliku} $( [ -n "$f" ] && size "$f")"
    [ -n "$f" ] && vssh "cat \"$f\"" > "$out/print.png"
    hmp "sendkey shift-print"; sleep 1.5
    shot "$out/wybor.png"
    # przeciągnięcie myszą (tablet: położenia bezwzględne) 200,200 → 520,440
    qmp "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[$(abs 200 200)]}}" >/dev/null; sleep 0.2
    qmp '{"execute":"input-send-event","arguments":{"events":[{"type":"btn","data":{"down":true,"button":"left"}}]}}' >/dev/null; sleep 0.2
    for i in $(seq 1 8); do qmp "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[$(abs $((200 + 40 * i)) $((200 + 30 * i)))]}}" >/dev/null; sleep 0.05; done
    qmp '{"execute":"input-send-event","arguments":{"events":[{"type":"btn","data":{"down":false,"button":"left"}}]}}' >/dev/null; sleep 2
    local g; g="$(newest)"
    [ -n "$g" ] && [ "$g" != "$f" ] && [ "$(size "$g")" = "320 240" ] && ok "Shift+Print: obszar 320×240 ($g)" || bad "Shift+Print: ${g:-brak pliku} $( [ -n "$g" ] && size "$g")"
    [ -n "$g" ] && vssh "cat \"$g\"" > "$out/obszar.png"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel"; sleep 3
    echo "zrzuty: $out/"
    return $fail
}

# Agent polkit (src/polkitagent.*, qml/AuthDialog.qml) z prawdziwym polkitd i PAM: programy uruchamiane w sesji Kafla
polkit() {
    setup; start; push
    tar -C build-host -cf - kafel-pointer-test | vssh "tar -C /opt/kafel -xf -"
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null
          printf '#!/bin/sh\nrm -f /tmp/pk.out; pkexec /usr/bin/id -u > /tmp/pk.tmp 2>/dev/null; echo rc=\$? >> /tmp/pk.tmp; mv /tmp/pk.tmp /tmp/pk.out\n' > /tmp/pk.sh; chmod +x /tmp/pk.sh; rm -f /tmp/pk.out"
    session
    local out="$V/polkit"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    auth() { vssh "python3 -c 'import json; a=json.load(open(\"/tmp/kafel-wm.json\"))[\"auth\"]; print(a[\"$1\"])'"; }
    until_auth() { local got; for _ in $(seq 15); do got="$(auth "$2")"; [ "$got" = "$3" ] && { ok "$1"; return; }; sleep 0.3; done; bad "$1 ($2: $got, oczekiwano: $3)"; }
    locked() { [ "$(vssh "python3 -c 'import json; print(json.load(open(\"/tmp/kafel-wm.json\"))[\"locked\"])'")" = "$1" ]; }
    ask() { vssh "rm -f /tmp/pk.out"; key meta_l-r; sleep 0.8; typetext /tmp/pk.sh; key ret; }
    result() { local got; for _ in $(seq 20); do got="$(vssh "cat /tmp/pk.out 2>/dev/null" | tr '\n' ' ')"; [ -n "$got" ] && break; sleep 0.3; done
               [ "$got" = "$2" ] && ok "$1" || bad "$1 (jest: $got, oczekiwano: $2)"; }
    vssh "grep -q 'agent polkit – własny' ~/.local/state/kafel/session.log" && ok "agent Kafla zarejestrowany" || bad "agent niezarejestrowany"
    key esc; sleep 0.5
    echo "pomocnik: $(vssh "systemctl is-active polkit-agent-helper.socket; ls -l /usr/lib/polkit-1/polkit-agent-helper-1")"
    ask; until_auth "pkexec: okno z hasłem" asking True; until_auth "pole hasła ma klawiaturę" focused True; shot "$out/1-okno.png"
    typetext zle; key ret; until_auth "złe hasło: komunikat" error "Nieprawidłowe hasło"; until_auth "…i ponowne pytanie" asking True; shot "$out/2-zle.png"
    typetext kafel; key ret; result "dobre hasło: polecenie jako root" "0 rc=0 "; until_auth "okno znika" shown False
    ask; until_auth "drugie pytanie" asking True; key esc; result "Esc: odmowa dla programu" "rc=126 "
    # nowe okno w trakcie wpisywania hasła nie może dostać klawiszy
    ask; until_auth "trzecie pytanie" asking True; typetext kaf
    vssh 'K=$(pgrep -x kafel); eval $(tr "\0" "\n" < /proc/$K/environ | grep -E "^XDG_RUNTIME_DIR=" | sed "s/^/export /")
          export WAYLAND_DISPLAY=$(grep -o "gniazdo Wayland kafel-[0-9]*" ~/.local/state/kafel/session.log | tail -1 | cut -d" " -f3)
          nohup /opt/kafel/kafel-pointer-test free Zlodziej 60 > /tmp/in.out 2>&1 &'
    sleep 1.5; until_auth "nowe okno nie zabiera klawiatury" focused True
    typetext el; shot "$out/3-nowe-okno.png"; key ret; result "hasło dokończone mimo nowego okna" "0 rc=0 "
    vssh "grep -q '^key ' /tmp/in.out" && bad "program dostał klawisze hasła: $(vssh "grep '^key ' /tmp/in.out" | head -3)" || ok "nowe okno nie dostało ani jednego klawisza"
    key a; sleep 0.4; vssh "grep -q '^key 30 1' /tmp/in.out" && ok "po zamknięciu klawiatura wraca do okna programu" || bad "klawiatura nie wróciła do programu"
    vssh "pkill -f kafel-pointer-test"
    # blokada ekranu w trakcie: okno znika, wraca po odblokowaniu
    ask; until_auth "czwarte pytanie" asking True; key meta_l-l; until_auth "na zablokowanym ekranie okna nie ma" shown False
    locked True && ok "ekran zablokowany" || bad "ekran niezablokowany"; until_auth "…i nie trzyma klawiatury" focused False
    key ret; sleep 0.6; typetext kafel; key ret; sleep 1.5; locked False && ok "hasło trafia do ekranu blokady" || bad "ekran się nie odblokował"
    until_auth "po odblokowaniu znów pyta" focused True
    vssh "test ! -e /tmp/pk.out" && ok "…a prośba dalej czeka" || bad "prośba rozstrzygnięta na zablokowanym ekranie"
    typetext kafel; key ret; result "hasło po odblokowaniu" "0 rc=0 "
    # polkitd uruchomiony od nowa i drugi sposób uruchamiania pomocnika
    local sock; sock="$(vssh "systemctl is-active polkit-agent-helper.socket")"
    # SELinux Fedory 44 nie pozwala pomocnikowi z gniazda sprawdzić hasła (unix_chkpwd; gniazdo jest tam domyślnie wyłączone)
    vssh "sudo setenforce 0; sudo systemctl $([ "$sock" = active ] && echo stop || echo start) polkit-agent-helper.socket; sudo systemctl restart polkit"; sleep 2
    echo "pomocnik: $(vssh "systemctl is-active polkit-agent-helper.socket")"
    ask; until_auth "po restarcie polkitd agent dalej działa" asking True; typetext kafel; key ret; result "hasło drugim sposobem" "0 rc=0 "
    vssh "sudo setenforce 1; sudo systemctl $([ "$sock" = active ] && echo start || echo stop) polkit-agent-helper.socket
          touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; sudo rm -f /etc/profile.d/00-kafel-test.sh /tmp/pk.sh /tmp/pk.out" 2>/dev/null
    echo "zrzuty: $out/"
    return $fail
}

# Pendrive'y (src/disks.*, qml/DiskPrompt.qml) z prawdziwym UDisks2: pamięci USB wkładane i wyjmowane przez QEMU
disks() {
    setup; start; push
    vssh "rpm -q udisks2 cryptsetup dosfstools >/dev/null || sudo dnf -y -q install udisks2 cryptsetup dosfstools >/dev/null 2>&1
          rm -f /tmp/[ab].img; truncate -s 64M /tmp/a.img /tmp/b.img; mkfs.vfat -n KAFEL /tmp/a.img >/dev/null
          printf sekret | sudo cryptsetup -q luksFormat --type luks2 --pbkdf pbkdf2 --pbkdf-force-iterations 1000 /tmp/b.img -
          printf sekret | sudo cryptsetup open /tmp/b.img kafeltest -; sudo mkfs.ext4 -q -L Tajne -E root_owner=1000:1000 /dev/mapper/kafeltest; sudo cryptsetup close kafeltest
          printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null
          printf '#!/bin/sh\necho \"\$1\" >> /tmp/opened\n' | sudo tee /usr/local/bin/xdg-open >/dev/null; sudo chmod +x /usr/local/bin/xdg-open; rm -f /tmp/opened"
    vssh "cat /tmp/a.img" > "$V/usb-a.img"; vssh "cat /tmp/b.img" > "$V/usb-b.img"
    out_() { hmp "device_del $1"; sleep 0.7; hmp "drive_del d$1"; }
    in_() { hmp "drive_add 0 if=none,id=d$1,file=$V/usb-$1.img,format=raw"; hmp "device_add usb-storage,id=$1,drive=d$1,bus=kusb.0,removable=on"; }
    out_ a; out_ b; hmp "device_add qemu-xhci,id=kusb"      # kontroler zostaje do wyłączenia maszyny
    session
    local out="$V/disks"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    st() { vssh "python3 -c 'import json; s=json.load(open(\"/tmp/kafel-wm.json\")); v={x[\"label\"]: x for d in s[\"disks\"] for x in d[\"volumes\"]}; p=s[\"diskPrompt\"]; t=\" | \".join(s[\"toastTexts\"]); print($1)' 2>/dev/null"; }
    until_() { local got; for _ in $(seq "${4:-20}"); do got="$(st "$2")"; [[ "$got" == $3 ]] && { ok "$1"; return; }; sleep 0.3; done; bad "$1 (jest: $got, oczekiwano: $3)"; }
    opened() { local got; for _ in $(seq 12); do got="$(vssh "tail -1 /tmp/opened 2>/dev/null")"; [ "$got" = "$2" ] && { ok "$1"; return; }; sleep 0.3; done; bad "$1 (jest: $got)"; }
    # przycisk dymka, który zaczyna się od $1; $2 = 0 lewy, 1 prawy
    toastbtn() { local y; y="$(st '[b for b,x in zip(s["toastBottoms"], s["toastTexts"]) if x.startswith("'"$1"'")][-1]')"; click $(( W - 12 - 250 + $2 * 160 )) $(( y - 25 )); }
    key esc; sleep 0.5
    in_ a; until_ "pendrive zamontowany po włożeniu" 'v.get("KAFEL",{}).get("path")' "/run/media/tester/KAFEL"
    [ $fail = 0 ] || { echo "nośnik się nie pojawił – dalsze kroki nie mają sensu"; return 1; }
    until_ "dymek o nośniku" 't' "*KAFEL: Nośnik gotowy*"; shot "$out/1-wlozony.png"
    toastbtn KAFEL 0; opened "„Otwórz” z dymka otwiera katalog" /run/media/tester/KAFEL
    # program trzyma plik: odmowa z jego nazwą, dane bezpieczne
    vssh "echo dane > /run/media/tester/KAFEL/plik.txt; nohup tail -f /run/media/tester/KAFEL/plik.txt >/dev/null 2>&1 &"
    local x; x="$(st 's["traySlots"]["disks"]')"; click "$x" $(( H - 20 )); sleep 1; until_ "panel na pasku zadań" 's["trayPanel"]' disks; shot "$out/2-panel.png"
    local ex ey; read -r ex ey <<< "$(st 'str(s["ejectAt"]["KAFEL"][0])+" "+str(s["ejectAt"]["KAFEL"][1])')"
    click "$ex" "$ey"; until_ "nośnik w użyciu: nazwa programu" 't' "*Nie można wysunąć*tail*"; shot "$out/3-zajety.png"
    vssh "pkill -x tail"; click "$ex" "$ey"; until_ "wysunięty" 't' "*Można odłączyć „KAFEL”*"; until_ "znika z listy" '"KAFEL" in v' False; sleep 1; shot "$out/4-wysuniety.png"
    until_ "stare komunikaty zniknęły" '"Zapisywanie" in t or "Nie można" in t' False 1
    until_ "bez ostrzeżenia o wyrwaniu" '"bez wysunięcia" in t' False 1
    out_ a; [ "$(mtype -i "$V/usb-a.img" ::plik.txt 2>/dev/null || vssh "cat > /tmp/a.img; mkdir -p /tmp/m; sudo mount -o ro,loop /tmp/a.img /tmp/m; cat /tmp/m/plik.txt; sudo umount /tmp/m" < "$V/usb-a.img")" = dane ] && ok "dane zapisane na nośniku" || bad "brak danych na nośniku"
    # wyrwany bez wysunięcia
    in_ a; until_ "włożony ponownie" 'v.get("KAFEL",{}).get("mounted")' True; sleep 0.5; out_ a
    until_ "wyrwany: ostrzeżenie" 't' "*odłączony bez wysunięcia*"; shot "$out/5-wyrwany.png"
    # wysunięcie poza Kaflem nie jest wyrwaniem
    session; key esc; in_ a; until_ "włożony po nowym starcie" 'v.get("KAFEL",{}).get("mounted")' True
    vssh "sudo udisksctl unmount -b \$(readlink -f /dev/disk/by-label/KAFEL) >/dev/null && sudo udisksctl power-off -b \$(readlink -f /dev/disk/by-label/KAFEL)"
    until_ "wysunięty innym programem: znika" '"KAFEL" in v' False; until_ "…bez ostrzeżenia" '"bez wysunięcia" in t' False 1; out_ a
    # zablokowany ekran: nic się nie montuje, dopóki użytkownik nie wróci
    key meta_l-l; sleep 1; in_ a; until_ "zablokowany ekran: nośnik czeka" '(s["locked"], v.get("KAFEL",{}).get("mounted"))' "(True, False)"; sleep 1.5
    until_ "…dalej niezamontowany" 'v["KAFEL"]["mounted"]' False 1
    key ret; sleep 0.6; typetext kafel; key ret; until_ "po odblokowaniu zamontowany" 'v["KAFEL"]["mounted"]' True
    # zaszyfrowany
    in_ b; until_ "zaszyfrowany: dymek" 't' "*Zaszyfrowany nośnik*zaszyfrowany*"; sleep 0.5; shot "$out/6-szyfrowany.png"
    toastbtn Zaszyfrowany 0; until_ "okno hasła z klawiaturą" 'p["focused"]' True; shot "$out/7-haslo.png"
    typetext zle; key ret; until_ "złe hasło: komunikat" 'p["error"]' "Nieprawidłowe hasło" 40; until_ "…i znów można pisać" '(p["busy"], p["focused"])' "(False, True)"
    typetext sekret; key ret; until_ "odblokowany i zamontowany" 'v.get("Tajne",{}).get("path")' "/run/media/tester/Tajne" 40; opened "…i otwarty" /run/media/tester/Tajne
    until_ "okno hasła znika" 'p["shown"]' False
    click "$x" $(( H - 20 )); sleep 1; shot "$out/8-dwa.png"; read -r ex ey <<< "$(st 'str(s["ejectAt"]["Tajne"][0])+" "+str(s["ejectAt"]["Tajne"][1])')"
    click "$ex" "$ey"; until_ "zaszyfrowany wysunięty" 't' "*Można odłączyć „Tajne”*"; vssh "ls /dev/mapper" | grep -q luks && bad "nośnik dalej odblokowany" || ok "…i zamknięty"
    until_ "bez ostrzeżenia" '"bez wysunięcia" in t' False 1
    # wyłączone automatyczne montowanie
    key esc; out_ b; vssh "echo '{\"media\":{\"autoMount\":false}}' > ~/.config/kafel/n.json; mv ~/.config/kafel/n.json ~/.config/kafel/system.json"; sleep 0.7
    out_ a; sleep 1; in_ a; until_ "bez automatu: tylko dymek" '("KAFEL: Podłączono" in t, v.get("KAFEL",{}).get("mounted"))' "(True, False)"
    vssh "grep -iE 'TypeError|ReferenceError' ~/.local/state/kafel/session.log" && bad "błędy QML" || ok "log bez błędów QML"
    out_ a; rm -f "$V"/usb-[ab].img
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; sudo rm -f /etc/profile.d/00-kafel-test.sh /usr/local/bin/xdg-open /tmp/opened /tmp/[ab].img" 2>/dev/null
    echo "zrzuty: $out/"
    return $fail
}

# Telefon (src/mtp, Kafel-Ui: phones.*) jako urządzenie usb-mtp z QEMU na prawdziwym stosie USB – bez zmiany nazw, więc tylko do odczytu
# i usuwania; zapis sprawdza tests/tst_mtp.cpp. Do tego partycja dysku wbudowanego (hasło administratora) i pusty pendrive.
phone() {
    setup; start; push
    vssh "rpm -q udisks2 fuse3 >/dev/null || sudo dnf -y -q install udisks2 fuse3 >/dev/null 2>&1
          printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null
          for p in xdg-open partitionmanager; do printf '#!/bin/sh\necho \"\$(basename \$0) \$*\" >> /tmp/opened\n' | sudo tee /usr/local/bin/\$p >/dev/null; sudo chmod +x /usr/local/bin/\$p; done
          rm -f /tmp/opened /tmp/d.img; truncate -s 64M /tmp/d.img; printf ',32M\n,\n' | sfdisk -q /tmp/d.img; L=\$(sudo losetup -fP --show /tmp/d.img)
          sudo mkfs.ext4 -q -L Dane -E root_owner=1000:1000 \${L}p1; sudo mkfs.ext4 -q -L Drugi \${L}p2; sudo losetup -d \$L"
    vssh "cat /tmp/d.img" > "$V/disk-d.img"; rm -f "$V/usb-e.img"; truncate -s 32M "$V/usb-e.img"
    local P="$V/phone-files" run=/run/user/1000/kafel-mtp i; mkdir -p "$P/DCIM/Kamera"; rm -f "$P"/*.* "$P"/DCIM/Kamera/*
    head -c 9000000 /dev/urandom > "$P/film.mp4"; printf 'Zażółć' > "$P/notatka.txt"; for i in $(seq 30); do head -c $((500 + i)) /dev/urandom > "$P/DCIM/Kamera/IMG_$i.jpg"; done
    hmp "device_del ph"; hmp "device_del e"; hmp "device_del dd"; sleep 1.5; hmp "drive_del de"; hmp "drive_del ddd"; hmp "device_add qemu-xhci,id=kusb"
    hmp "drive_add 0 if=none,id=ddd,file=$V/disk-d.img,format=raw"; hmp "device_add virtio-blk-pci,id=dd,drive=ddd"
    session
    local out="$V/phone"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    st() { vssh "python3 -c 'import json; s=json.load(open(\"/tmp/kafel-wm.json\")); d=[x for x in s[\"disks\"] if x[\"kind\"] in (\"phone\",\"camera\")]; v=d[0][\"volumes\"][0] if d else {}; t=\" | \".join(s[\"toastTexts\"]); print($1)' 2>/dev/null"; }
    until_() { local got; for _ in $(seq "${4:-20}"); do got="$(st "$2")"; [[ "$got" == $3 ]] && { ok "$1"; return; }; sleep 0.3; done; bad "$1 (jest: $got, oczekiwano: $3)"; }
    opened() { local got; for _ in $(seq 15); do got="$(vssh "tail -1 /tmp/opened 2>/dev/null")"; [[ "$got" == $2 ]] && { ok "$1"; return; }; sleep 0.3; done; bad "$1 (jest: $got)"; }
    toastbtn() { local y; y="$(st '[b for b,x in zip(s["toastBottoms"], s["toastTexts"]) if x.startswith("'"$1"'")][-1]')"; click $(( W - 12 - 250 + $2 * 160 )) $(( y - 25 )); }
    key esc; sleep 0.5
    until_ "bez telefonu nie ma go na liście" 'len(d)' 0 1
    in_phone() { hmp "device_add usb-mtp,id=ph,bus=kusb.0,rootdir=$P,desc=Telefon"; }
    in_phone; until_ "telefon wykryty" 'len(d)' 1; until_ "dymek o telefonie" 't' "*Podłączono telefon*"; shot "$out/1-dymek.png"
    vssh "ls $run/*/ 2>/dev/null" | grep -q . && bad "zamontowany bez pytania" || ok "sam się nie montuje"
    toastbtn "" 0; opened "„Otwórz pliki” montuje i otwiera katalog" "xdg-open $run/*"
    until_ "…na liście jako połączony" 'v.get("mounted")' True
    local at; at="$(st 'v["path"]')"
    [ "$(vssh "cat '$at/notatka.txt'")" = "Zażółć" ] && ok "odczyt małego pliku" || bad "odczyt małego pliku"
    [ "$(vssh "sha256sum < '$at/film.mp4'")" = "$(sha256sum < "$P/film.mp4")" ] && ok "odczyt dużego pliku" || bad "odczyt dużego pliku"
    [ "$(vssh "export LC_ALL=C; cat '$at'/DCIM/Kamera/*.jpg | sha256sum")" = "$(export LC_ALL=C; cat "$P"/DCIM/Kamera/*.jpg | sha256sum)" ] && ok "katalog zdjęć" || bad "katalog zdjęć"
    head -c 700 /dev/urandom > "$P/nowe.tmp"; mv "$P/nowe.tmp" "$P/DCIM/Kamera/nowe.jpg"      # plik dopiero tworzony QEMU pokazuje jako pusty
    for i in $(seq 12); do vssh "test -s '$at/DCIM/Kamera/nowe.jpg'" && break; sleep 0.5; done; vssh "test -s '$at/DCIM/Kamera/nowe.jpg'" && ok "nowe zdjęcie widać bez ponownego łączenia" || bad "nowego zdjęcia nie widać"
    vssh "echo x > '$at/x.txt'" 2>/dev/null; [ -e "$P/x.txt" ] && bad "zapis mimo braku zmiany nazw" || ok "zapis odrzucony (urządzenie nie umie zmieniać nazw)"
    # odłączenie z panelu: najpierw zajęty
    vssh "nohup tail -f '$at/notatka.txt' >/dev/null 2>&1 &"
    local x ex ey; x="$(st 's["traySlots"]["disks"]')"; click "$x" $(( H - 20 )); sleep 1; shot "$out/2-panel.png"
    read -r ex ey <<< "$(st 'str(s["ejectAt"][v["label"]][0])+" "+str(s["ejectAt"][v["label"]][1])')"
    click "$ex" "$ey"; until_ "w użyciu: nazwa programu" 't' "*Nie można odłączyć*tail*"; vssh "pkill -x tail"; sleep 0.3
    click "$ex" "$ey"; until_ "odłączony" 't' "*Można odłączyć*"; until_ "…niezamontowany" 'v.get("mounted")' False
    for i in $(seq 10); do vssh "pgrep -x kafel-mtp >/dev/null" || break; sleep 0.3; done; vssh "pgrep -x kafel-mtp >/dev/null || test -e '$at'" && bad "został proces albo katalog" || ok "proces i katalog zniknęły"
    # drugi raz, potem wyrwany kabel
    key esc; vssh "XDG_RUNTIME_DIR=/run/user/1000 setsid -f /opt/kafel/kafel-mtp \$(for i in /sys/bus/usb/devices/*:1.0; do grep -qs 06 \$i/bInterfaceClass && cat \${i%:*}/busnum \${i%:*}/devnum; done | tr '\n' ' ') >/tmp/mtp.log 2>&1"
    until_ "połączony przez inny program: Kafel to widzi" 'v.get("mounted")' True
    hmp "device_del ph"; until_ "wyrwany: znika z listy" 'len(d)' 0
    for i in $(seq 10); do vssh "pgrep -x kafel-mtp >/dev/null || grep -q kafel-mtp /proc/self/mountinfo" || break; sleep 0.3; done
    vssh "pgrep -x kafel-mtp >/dev/null || grep -q kafel-mtp /proc/self/mountinfo" && bad "zostało martwe montowanie" || ok "…bez martwego montowania"
    # niesformatowany pendrive
    vssh "rm -f /tmp/opened"; hmp "drive_add 0 if=none,id=de,file=$V/usb-e.img,format=raw"; hmp "device_add usb-storage,id=e,drive=de,bus=kusb.0,removable=on"
    until_ "pusty pendrive: dymek" 't' "*niesformatowany*"; sleep 0.4; shot "$out/3-pusty.png"
    toastbtn Pendrive 0; opened "„Formatuj…” otwiera Zarządzanie partycjami na tym dysku" "partitionmanager --device /dev/sd*"; hmp "device_del e"
    # partycje dysku wbudowanego w Ustawieniach
    key esc; key meta_l-r; sleep 0.8; typetext "/opt/kafel/kafel-settings --page storage"; key ret; sleep 3; key meta_l-up; sleep 1; shot "$out/4-ustawienia.png"
    vssh "grep -iE 'TypeError|ReferenceError|kafel-mtp' ~/.local/state/kafel/session.log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    echo "zrzuty: $out/"
    return $fail
}

# Parowanie Bluetooth (src/bluetooth.*, qml/PairingDialog.qml): prawdziwy BlueZ z dwoma emulowanymi adapterami (btvirt ze źródeł
# BlueZ, budowany raz w maszynie), a kody PIN i klawiatury – których emulator nie wywoła – przez tests/fake_bluez.py
bluetooth() {
    setup; start; push
    vssh "test -x ~/bz/emulator/btvirt || { sudo dnf -y -q install bluez kernel-modules-\$(uname -r) gcc make glib2-devel dbus-devel systemd-devel readline-devel python3-dbus python3-gobject >/dev/null 2>&1
          mkdir -p ~/bz && cd ~/bz && curl -fsSL https://www.kernel.org/pub/linux/bluetooth/bluez-5.86.tar.xz | tar -xJ --strip 1 &&
          ./configure --enable-testing --disable-cups --disable-manpages --disable-obex --disable-client --disable-udev --disable-systemd --disable-monitor >/dev/null 2>&1 && make -j4 emulator/btvirt >/dev/null 2>&1; }
          test -x ~/bz/emulator/btvirt" || { echo "nie udało się zbudować btvirt"; return 1; }
    # czyste adaptery i pamięć BlueZ; hci0 = Kafel, hci1 = „telefon”
    fresh() {
        vssh "sudo pkill -x btvirt; sudo pkill -f '^python3 /tmp/fake_bluez'; sudo systemctl stop bluetooth; sudo sh -c 'rm -rf /var/lib/bluetooth/00:AA:01:*'; sudo modprobe hci_vhci; sudo systemctl start bluetooth
              (sudo nohup ~/bz/emulator/btvirt -l2 >/dev/null 2>&1 &); sleep 1.5
              for a in hci0 hci1; do busctl set-property org.bluez /org/bluez/\$a org.bluez.Adapter1 Powered b true; busctl set-property org.bluez /org/bluez/\$a org.bluez.Adapter1 Discoverable b true; done
              busctl set-property org.bluez /org/bluez/hci0 org.bluez.Adapter1 Alias s Kafel; busctl set-property org.bluez /org/bluez/hci1 org.bluez.Adapter1 Alias s Telefon"; }
    fresh
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null"
    vssh "busctl get-property org.bluez /org/bluez/hci1 org.bluez.Adapter1 Discoverable" | grep -q true || { echo "brak emulowanych adapterów"; return 1; }
    vssh "cat > /tmp/fake_bluez.py" < tests/fake_bluez.py
    session
    local out="$V/bluetooth"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0 A=/org/bluez/hci0/dev_00_AA_01_01_00_01 B=/org/bluez/hci1/dev_00_AA_01_00_00_00
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    st() { vssh "python3 -c 'import json; s=json.load(open(\"/tmp/kafel-wm.json\")); p=s[\"pairing\"]; t=\" | \".join(s[\"toastTexts\"]); print($1)' 2>/dev/null"; }
    until_() { local got; for _ in $(seq "${4:-20}"); do got="$(st "$2")"; [[ "$got" == $3 ]] && { ok "$1"; return; }; sleep 0.3; done; bad "$1 (jest: $got, oczekiwano: $3)"; }
    dev() { local got; for _ in $(seq 20); do got="$(vssh "busctl get-property org.bluez $2 org.bluez.Device1 $3 2>/dev/null")"; [ "$got" = "$4" ] && { ok "$1"; return; }; sleep 0.3; done; bad "$1 (jest: $got)"; }
    said() { local got; for _ in $(seq 12); do got="$(vssh "tail -1 /tmp/bz.out 2>/dev/null")"; [ "$got" = "$2" ] && { ok "$1"; return; }; sleep 0.3; done; bad "$1 (jest: $got, oczekiwano: $2)"; }
    bz() { vssh "echo '$1' > /tmp/bz.cmd"; }
    vssh "grep -q 'agent Bluetooth – własny' ~/.local/state/kafel/session.log" && ok "agent Kafla zarejestrowany w BlueZ" || bad "agent niezarejestrowany"
    key esc; key meta_l-r; sleep 0.8; typetext "/opt/kafel/kafel-settings --page bluetooth"; key ret; sleep 2.5; key meta_l-up; sleep 0.8
    click 1115 378
    for _ in $(seq 25); do vssh "busctl get-property org.bluez $A org.bluez.Device1 Alias >/dev/null 2>&1" && break; sleep 0.5; done; sleep 0.6; shot "$out/1-znaleziony.png"
    # odmowa, potem zgoda
    click 1130 443; until_ "parowanie z Ustawień: okno z kodem" '(p["kind"], p["device"], len(p["code"]))' "('confirm', 'Telefon', 6)"; shot "$out/2-kod.png"
    key ret; sleep 0.5; until_ "Enter nic nie potwierdza" 'p["shown"]' True 1
    key esc; until_ "Esc zamyka okno" 'p["shown"]' False; dev "…i urządzenie nie jest sparowane" $A Paired "b false"; sleep 1; shot "$out/3-odmowa.png"
    click 1130 501; until_ "druga próba" 'p["kind"]' confirm
    key tab; key spc; sleep 1.2; [ "$(st 'p["kind"]')" = service ] && key esc      # oba adaptery ma jeden BlueZ: pyta za jedną albo drugą stronę
    until_ "zgoda z klawiatury (Tab, spacja): dymek" 't' "*Sparowano „*”*"; until_ "okno znika" 'p["shown"]' False; dev "sparowane" $A Paired "b true"; dev "…i zaufane" $A Trusted "b true"
    sleep 1; shot "$out/4-sparowany.png"
    # parowanie rozpoczęte na drugim urządzeniu
    fresh; vssh "cat > /tmp/phone.py <<'P'
import dbus, dbus.service, dbus.mainloop.glib, sys, time
from gi.repository import GLib
dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SystemBus(); D = sys.argv[1]
class Agent(dbus.service.Object):
    @dbus.service.method('org.bluez.Agent1', in_signature='ou')
    def RequestConfirmation(self, d, k): pass
    @dbus.service.method('org.bluez.Agent1')
    def Cancel(self): pass
a = Agent(bus, '/phone/agent')
dbus.Interface(bus.get_object('org.bluez', '/org/bluez'), 'org.bluez.AgentManager1').RegisterAgent('/phone/agent', 'DisplayYesNo')
ad = dbus.Interface(bus.get_object('org.bluez', '/org/bluez/hci1'), 'org.bluez.Adapter1'); ad.StartDiscovery()
om = dbus.Interface(bus.get_object('org.bluez', '/'), 'org.freedesktop.DBus.ObjectManager')
for _ in range(40):
    if D in om.GetManagedObjects(): break
    time.sleep(0.5)
ad.StopDiscovery(); l = GLib.MainLoop()
def end(r): print(r, flush=True); l.quit()
dbus.Interface(bus.get_object('org.bluez', D), 'org.bluez.Device1').Pair(reply_handler=lambda: end('ok'), error_handler=lambda e: end(e.get_dbus_name()), timeout=60)
l.run()
P
          nohup python3 /tmp/phone.py $B > /tmp/phone.out 2>&1 &"
    until_ "parowanie z telefonu: Kafel pyta" '(p["shown"], p["device"])' "(True, 'Telefon')" 70; shot "$out/5-z-telefonu.png"
    key tab; key spc; dev "zgoda: telefon sparowany" $A Paired "b true"
    # przy zablokowanym ekranie nikt się nie sparuje
    fresh; key meta_l-l; until_ "ekran zablokowany" 's["locked"]' True; vssh "rm -f /tmp/phone.out; timeout 40 python3 /tmp/phone.py $B" > "$out/zablokowany.txt" 2>&1
    grep -q '^org.bluez.Error' "$out/zablokowany.txt" && ok "zablokowany ekran: parowanie odrzucone" || bad "zablokowany ekran: $(cat "$out/zablokowany.txt")"
    until_ "…bez okna" 'p["shown"]' False 1
    key ret; sleep 0.6; typetext kafel; key ret; until_ "odblokowany" 's["locked"]' False
    # klawiatury i starsze urządzenia: podstawiony BlueZ; Kafel sam rejestruje się u nowej usługi
    vssh "sudo pkill -x btvirt; sudo systemctl mask --runtime --now bluetooth >/dev/null 2>&1; sleep 0.5; sudo rm -f /tmp/bz.out; (sudo nohup python3 /tmp/fake_bluez.py >/tmp/bz.log 2>&1 &); sleep 1.5; sudo chmod 666 /tmp/bz.out"
    said "nowa usługa: agent zarejestrowany od nowa" default
    bz pin; until_ "PIN: pole ma klawiaturę" '(p["kind"], p["focused"])' "('pin', True)"; typetext 0000; shot "$out/6-pin.png"; key ret; said "PIN trafia do urządzenia" "pin ok 0000"
    bz passkey; until_ "kod z urządzenia" 'p["kind"]' passkey; typetext 12a; key ret; sleep 0.4; until_ "litera nie przechodzi" 'p["shown"]' True 1
    key backspace; typetext 3; key ret; said "kod jako liczba" "passkey ok 123"
    bz "show 42 0"; until_ "klawiatura: kod do przepisania" '(p["kind"], p["code"], p["entered"])' "('show', '000042', 0)"
    bz "show 42 3"; until_ "…postęp wpisywania" 'p["entered"]' 3; shot "$out/7-klawiatura.png"
    bz paired; until_ "po sparowaniu okno znika" 'p["shown"]' False; said "…a klawiatura jest zaufana" "set Trusted True"
    bz "show 42 0"; until_ "kod jeszcze raz" 'p["kind"]' show; key esc; said "Esc przerywa parowanie" "cancel-pairing"
    bz service; until_ "zgoda na połączenie" 'p["kind"]' service; key esc; said "odmowa" "service error org.bluez.Error.Rejected"
    bz pin; until_ "PIN przed przerwaniem" 'p["shown"]' True; bz cancel; until_ "urządzenie przerwało: okno znika" 'p["shown"]' False
    # obcy (nawet root) nie wywoła okna: próba na każdym połączeniu Kafla z magistralą
    local foreign; foreign="$(vssh "for c in \$(busctl --system list --no-legend | awk '\$3==\"kafel\"{print \$1}'); do sudo busctl call \$c /org/kafel/BluetoothAgent org.bluez.Agent1 RequestAuthorization o /x 2>&1; done")"
    grep -qi 'only bluetoothd\|denied' <<< "$foreign" && ok "obcy proces dostaje odmowę" || bad "obcy proces: $foreign"
    until_ "…i nie wywoła okna" 'p["shown"]' False 1
    vssh "grep -iE 'TypeError|ReferenceError' ~/.local/state/kafel/session.log" && bad "błędy QML" || ok "log bez błędów QML"
    vssh "sudo pkill -f '^python3 /tmp/fake_bluez'; sudo systemctl unmask --runtime bluetooth >/dev/null 2>&1; touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2
          sudo rm -f /etc/profile.d/00-kafel-test.sh /tmp/bz.* /tmp/fake_bluez.py /tmp/phone.*" 2>/dev/null
    echo "zrzuty: $out/"
    return $fail
}

# Dźwięk (src/audio.*, strona Dźwięk, panel na pasku, klawisze): prawdziwy PipeWire z emulowaną kartą, wynik sprawdza wpctl
audio() {
    setup; start; push
    vssh "rpm -q kernel-modules-\$(uname -r) pipewire wireplumber pipewire-alsa pipewire-utils alsa-utils >/dev/null || sudo dnf -y -q install kernel-modules-\$(uname -r) pipewire wireplumber pipewire-alsa pipewire-utils alsa-utils alsa-ucm >/dev/null 2>&1
          sudo modprobe snd-hda-intel; grep -q HDA /proc/asound/cards" || { echo "brak karty dźwiękowej w maszynie (uruchom ją od nowa: stop)"; return 1; }
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null
          cat > /tmp/dzwieki.sh" <<'P'
pkill -x pw-cat; pkill -x pw-play; pkill -x pw-record; pkill -x pw-cli
[ -f /tmp/ton.wav ] || python3 -c "
import wave,math,struct
w=wave.open('/tmp/ton.wav','wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
w.writeframes(b''.join(struct.pack('<hh',*[int(3000*math.sin(i/20))]*2) for i in range(48000*400))); w.close()"
run() { nohup "$@" >/dev/null 2>&1 </dev/null & }
run pw-cli -m create-node adapter '{ factory.name=support.null-audio-sink node.name=drugie node.description="Wyjście próbne" media.class=Audio/Sink audio.position=[FL FR] }'
run pw-play -P '{ "application.name": "Odtwarzacz", "media.name": "Piosenka" }' /tmp/ton.wav
run pw-play -P '{ "application.name": "Gra", "media.name": "Efekty" }' /tmp/ton.wav
run pw-record -P '{ "application.name": "Rozmowa" }' /tmp/n.wav
sleep 1.5
P
    # klawisz wyciszenia mikrofonu: QEMU go nie ma, więc klawiatura przez uinput
    vssh "cat > /tmp/micmute.py" <<'P'
import fcntl, os, struct, time
f = os.open('/dev/uinput', os.O_WRONLY)
fcntl.ioctl(f, 0x40045564, 1)                       # UI_SET_EVBIT EV_KEY
for k in list(range(1, 60)) + [248]: fcntl.ioctl(f, 0x40045565, k)
os.write(f, struct.pack('80sHHHHi', b'klawisze', 3, 1, 1, 1, 0) + bytes(4 * 64 * 4))
fcntl.ioctl(f, 0x5501); time.sleep(1.5)
for v in (1, 0): os.write(f, struct.pack('llHHi', 0, 0, 1, 248, v) + struct.pack('llHHi', 0, 0, 0, 0, 0)); time.sleep(0.05)
time.sleep(0.5)
P
    vssh "rm -rf ~/.local/state/wireplumber; systemctl --user restart wireplumber pipewire; sleep 1; bash /tmp/dzwieki.sh"
    session
    local out="$V/audio"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local got; for _ in $(seq "${4:-15}"); do got="$(vssh "$2" 2>/dev/null)"; [[ "$got" == $3 ]] && { ok "$1"; return; }; sleep 0.3; done; bad "$1 (jest: $got, oczekiwano: $3)"; }
    # wyrażenie na stanie Kafla: a = audio, n(nazwa) = wpis, s = całość
    kf() { echo "python3 -c 'import json; s=json.load(open(\"/tmp/kafel-wm.json\")); a=s[\"audio\"]; n=lambda x: next((v for v in a[\"items\"].values() if v[\"name\"]==x), {}); print($1)'"; }
    # głośność programu wg wpctl
    vol() { echo "wpctl get-volume \$(pw-cli ls Node | awk '/^\tid/{i=\$2} /application.name = \"$1\"/{print i}' | tr -d , | head -1)"; }
    is "urządzenia i programy" "$(kf 'len(a["sinks"]), len(a["streams"]), len(a["cards"]), n("Gra")["detail"]')" "2 2 1 Efekty"
    # klawisze
    vssh "wpctl set-volume @DEFAULT_AUDIO_SINK@ 0.40"; is "zmiana z innego programu widoczna od razu" "$(kf 'round(a["items"][str(a["sink"])]["volume"],2)')" 0.4 4
    key volumeup; is "klawisz głośniej" "wpctl get-volume @DEFAULT_AUDIO_SINK@" "Volume: 0.45"; is "…wskaźnik na ekranie" "$(kf 's["osd"]')" volume 2
    key audiomute; is "klawisz wyciszenia" "wpctl get-volume @DEFAULT_AUDIO_SINK@" "Volume: 0.45 ?MUTED?"; key volumedown; is "ciszej zdejmuje wyciszenie" "wpctl get-volume @DEFAULT_AUDIO_SINK@" "Volume: 0.40"
    vssh "sudo python3 /tmp/micmute.py"; shot "$out/1-mikrofon.png"; is "klawisz mikrofonu" "wpctl get-volume @DEFAULT_AUDIO_SOURCE@" "*MUTED*"; vssh "sudo python3 /tmp/micmute.py"; is "…i z powrotem" "wpctl get-volume @DEFAULT_AUDIO_SOURCE@" "Volume: 1.00"
    # strona Dźwięk
    key esc; key meta_l-r; sleep 0.8; typetext "/opt/kafel/kafel-settings --page sound"; key ret; sleep 2.5; key meta_l-up; sleep 1; shot "$out/2-strona.png"
    local DEF="wpctl inspect @DEFAULT_AUDIO_SINK@ | grep -c drugie"
    click 600 478; is "wybór wyjścia" "$DEF" 1; click 600 415; is "…i powrót" "$DEF" 0
    # balans i wzmocnienie: głośność kanałów wg PipeWire (port karty), pierwiastek sześcienny jak na suwaku
    local CH="pw-dump | python3 -c 'import json,sys; print(*[round(v**(1/3),2) for o in json.load(sys.stdin) for r in o.get(\"info\",{}).get(\"params\",{}).get(\"Route\",[]) if r[\"direction\"]==\"Output\" for v in r[\"props\"][\"channelVolumes\"]])'"
    is "kanały równo" "$CH" "0.4 0.4"; click 925 288; is "balans w lewo: prawy kanał ciszej, lewy bez zmian" "$CH" "0.4 0.2*"; shot "$out/2b-balans.png"
    key volumeup; is "…zostaje przy zmianie głośności" "$CH" "0.45 0.2*"; click 1122 288; is "…„Środek”" "$CH" "0.45 0.45"
    vssh "wpctl set-volume @DEFAULT_AUDIO_SINK@ 1.0"; sleep 0.4; key volumeup; is "bez wzmocnienia najwyżej 100%" "wpctl get-volume @DEFAULT_AUDIO_SINK@" "Volume: 1.00" 2
    click 1142 352; sleep 0.6; key volumeup; key volumeup; is "wzmocnienie: klawisz ponad 100%" "wpctl get-volume @DEFAULT_AUDIO_SINK@" "Volume: 1.10"; shot "$out/2c-wzmocnienie.png"
    click 1142 352; is "…wyłączone: z powrotem 100%" "wpctl get-volume @DEFAULT_AUDIO_SINK@" "Volume: 1.00"; vssh "wpctl set-volume @DEFAULT_AUDIO_SINK@ 0.40"
    for _ in 1 2 3 4 5 6 7 8; do click 1240 600 wheel-down; done; sleep 0.6
    click 974 312; is "głośność jednego programu" "$(vol Gra)" "Volume: 0.5*"; is "…drugi bez zmian" "$(vol Odtwarzacz)" "Volume: 1.00" 1
    click 1122 376; is "wyciszenie programu" "$(vol Odtwarzacz)" "*MUTED*"; click 1122 376; is "…i włączenie" "$(vol Odtwarzacz)" "Volume: 1.00"
    click 774 312; sleep 0.4; key down; sleep 0.1; key down; sleep 0.1; key ret; is "program na innym wyjściu" "pw-link -l | grep -A1 '^pw-play:output_FL\|^Gra:output_FL' | grep -c drugie" 1; sleep 0.5; shot "$out/3-programy.png"
    # nowe uruchomienie programu pamięta głośność
    vssh "bash /tmp/dzwieki.sh"; is "głośność zapamiętana po ponownym uruchomieniu" "$(vol Gra)" "Volume: 0.5*"
    # profil karty: Off (pierwszy) i z powrotem
    for _ in 1 2 3 4 5 6 7 8; do click 1240 600 wheel-down; done; sleep 0.6; shot "$out/5-profil.png"
    click 1005 680; sleep 0.4; key up; sleep 0.1; key ret; is "profil „wyłączone”: karta znika z wyjść" "$(kf 'n("Built-in Audio")["profile"], n("Line Out")')" "0 {}"
    sleep 0.5; for _ in 1 2 3 4 5 6 7 8; do click 1240 600 wheel-down; done; sleep 0.5
    click 1005 680; sleep 0.4; key down; sleep 0.1; key ret; is "…i wraca" "$(kf 'n("Built-in Audio")["profile"], n("Line Out")["isDefault"]')" "1 True"
    vssh "pkill -x kafel-settings"; sleep 0.5; click 1169 780; sleep 1; shot "$out/4-panel.png"; key esc
    # serwer dźwięku pada i wstaje
    vssh "systemctl --user restart pipewire wireplumber"; is "restart PipeWire: Kafel łączy się od nowa" "$(kf 'n("Line Out")["isDefault"], n("Built-in Audio")["profile"]')" "True 1" 40
    key volumeup; is "…a klawisze działają" "wpctl get-volume @DEFAULT_AUDIO_SINK@" "Volume: 0.45"
    vssh "grep -qE 'TypeError|ReferenceError' ~/.local/state/kafel/session.log" && bad "błędy QML w logu" || ok "log bez błędów QML"
    vssh "bash /tmp/dzwieki.sh; pkill -x pw-play; pkill -x pw-cat; pkill -x pw-cli; true"
    echo "zrzuty: $out/"
    return $fail
}

# Dźwięki powiadomień (src/sounds.*): prawdziwy PipeWire, poziom mierzony na wyjściu karty (monitor)
notes() {
    setup; start; push
    vssh "sudo dnf -y -q install kernel-modules-\$(uname -r) pipewire wireplumber pipewire-alsa pipewire-utils alsa-utils alsa-ucm libnotify sound-theme-freedesktop >/dev/null 2>&1; sudo modprobe snd-hda-intel; grep -q HDA /proc/asound/cards" || { echo "brak karty dźwiękowej w maszynie"; return 1; }
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null; rm -f ~/.config/kafel/system.json; systemctl --user restart wireplumber pipewire; cat > /tmp/slychac.py" <<'P'
import array, json, math, os, subprocess, sys, time, wave
cfg = os.path.expanduser("~/.config/kafel/system.json")
fail = 0
w = wave.open("/tmp/dlugi.wav", "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(22050)
w.writeframes(array.array("h", [int(9000 * math.sin(i / 8)) for i in range(22050 * 2)]).tobytes()); w.close()
def level(*args, wait=2.6):
    """(głośność, długość w s) tego, co poszło na wyjście po notify-send"""
    r = subprocess.Popen(["pw-record", "-P", '{ "stream.capture.sink": "true" }', "--format", "s16", "--rate", "48000", "--channels", "1", "/tmp/w.wav"], stderr=subprocess.DEVNULL)
    time.sleep(0.6)
    if args: subprocess.run(["notify-send", "-a", "Próba", *args])
    time.sleep(wait); r.terminate(); r.wait()
    a = array.array("h", open("/tmp/w.wav", "rb").read()[44:][: (os.path.getsize("/tmp/w.wav") - 44) // 2 * 2])
    loud = [i for i in range(0, len(a) - 480, 480) if max(map(abs, a[i:i + 480])) > 60]
    return max(map(abs, a), default=0), len(loud) / 100
def check(name, ok, detail):
    global fail
    print(("OK    " if ok else "BŁĄD  ") + name, "" if ok else detail, flush=True); fail |= not ok
def conf(**kw):
    c = json.load(open(cfg)); c["notifications"].update(kw)
    json.dump(c, open(cfg + ".n", "w")); os.replace(cfg + ".n", cfg); time.sleep(0.5)
v = level(wait=0.8); check("cisza przed próbą", v[0] < 60, v)
v = level("zwykłe"); check("sygnał powiadomienia słychać", v[0] > 500 and 0.2 < v[1] < 1.2, v); base = v[0]
v = level("-u", "low", "ciche"); check("mało ważne: bez dźwięku", v[0] < 60, v)
v = level("-h", "boolean:suppress-sound:true", "bez"); check("suppress-sound", v[0] < 60, v)
v = level("-h", "string:sound-file:/tmp/dlugi.wav", "wav"); check("własny plik WAV w całości (2 s)", v[0] > 500 and 1.8 < v[1] < 2.2, v)
v = level("-h", "string:sound-file:/usr/share/sounds/freedesktop/stereo/complete.oga", "oga"); check("plik .oga", v[0] > 200, v)
conf(volume=0.4); v = level("ciszej"); check("ustawiona głośność działa", 60 < v[0] < base * 0.5, (v, base))
conf(sounds=False); v = level("wyłączone"); check("dźwięki wyłączone w Ustawieniach", v[0] < 60, v)
conf(sounds=True, volume=0.7, dnd=True); v = level("cisza"); check("„Nie przeszkadzaj”: cisza", v[0] < 60, v)
v = level("-u", "critical", "pilne"); check("pilne słychać mimo to", v[0] > 500, v)
conf(dnd=False)
s = json.load(open("/tmp/kafel-wm.json"))["audio"]
check("dźwięki Kafla nie są na liście programów", not any(x["name"] in ("Kafel", "kafel-sounds") for x in s["items"].values()), s["items"])
sys.exit(fail)
P
    session; sleep 1
    local out="$V/notes" fail=0; mkdir -p "$out"
    vssh "python3 /tmp/slychac.py" || fail=1
    vssh "grep -qE 'TypeError|ReferenceError' ~/.local/state/kafel/session.log" && { echo "BŁĄD  błędy QML w logu"; fail=1; }
    shot "$out/dymki.png"; echo "zrzuty: $out/"
    return $fail
}

# Sieć (src/network.*, strona Sieć w Ustawieniach): prawdziwy NetworkManager i emulowane Wi-Fi (tests/wifi_lab.sh)
network() {   # $1 = wifi | firmowa | certyfikat | vpn
    local part="${1:-wifi}"
    setup; start; push
    vssh "rpm -q hostapd NetworkManager-wifi iw dnsmasq wireguard-tools NetworkManager-openvpn kernel-modules-internal-\$(uname -r) >/dev/null || { sudo dnf -y -q install hostapd NetworkManager-wifi wpa_supplicant iw dnsmasq openssl wireguard-tools NetworkManager-openvpn kernel-modules-internal-\$(uname -r) >/dev/null 2>&1; sudo systemctl restart NetworkManager; }
          for c in Kafel-WPA2 Kafel-WPA3 Kafel-Otwarta Kafel-Ukryta Kafel-Firma praca biuro; do sudo nmcli connection delete \$c >/dev/null 2>&1; done; true"
    vssh "cat > /tmp/wifi_lab.sh; sudo bash /tmp/wifi_lab.sh | tail -1; mkdir -p ~/Downloads; sudo cp /tmp/wifi-lab/{praca.conf,biuro.ovpn,client.p12,ca.pem} ~/Downloads/; sudo chown tester: ~/Downloads/*" < tests/wifi_lab.sh
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null"
    session
    local out="$V/network"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local got; for _ in $(seq "${4:-30}"); do got="$(vssh "$2" 2>/dev/null)"; [[ "$got" == $3 ]] && { ok "$1"; return; }; sleep 0.4; done; bad "$1 (jest: $got, oczekiwano: $3)"; }
    keys() { local k; for k in "$@"; do key "$k"; sleep 0.15; done; }
    # strona od nowa: bez paska z wynikiem wiersze są zawsze w tych samych miejscach
    page() { vssh "pkill -x kafel-settings"; sleep 0.5; key esc; key meta_l-r; sleep 0.8; typetext "/opt/kafel/kafel-settings --page network"; key ret; sleep 2.5; key meta_l-up; sleep 1; }
    local WL="nmcli -t -f DEVICE,STATE,CONNECTION device | grep ^wlan0:" SAVED="nmcli -t -f NAME connection | grep -c ^Kafel-"
    vssh "for i in \$(seq 20); do sudo nmcli device wifi rescan 2>/dev/null; sleep 1; nmcli -t -f SSID device wifi | grep -q Kafel-WPA3 && break; done"
    [ "$part" = vpn ] && vssh "sudo nmcli device wifi connect Kafel-WPA2 password haslo-testowe >/dev/null"
    page; shot "$out/1-strona.png"
    if [ "$part" = wifi ]; then
    # WPA2: złe hasło, dobre hasło
    click 600 506; sleep 0.8; typetext "zle-haslo-xx"; key ret; is "WPA2: łączenie" "$WL" "wlan0:connecting*"; is "złe hasło: brak połączenia" "$WL" "wlan0:disconnected:"
    sleep 1; shot "$out/2-zle-haslo.png"; is "…i sieć nie zostaje w zapisanych" "$SAVED" 0
    typetext "haslo-testowe"; key ret; is "okno pyta od nowa: dobre hasło łączy" "$WL" "wlan0:connected:Kafel-WPA2"
    # ręczny adres bez rozłączania
    page; local since; since="$(vssh "date '+%F %T'")"
    click 1147 378; sleep 0.8; keys tab tab down; keys tab; typetext "192.168.77"; key ret; sleep 0.5; shot "$out/3-zly-adres.png"
    is "błędny adres nie przechodzi" "nmcli -g ipv4.method connection show Kafel-WPA2" auto 1
    typetext ".5/24"; keys tab tab; typetext "192.168.77.1"; key ret
    is "ręczny adres działa" "ip -4 -br addr show wlan0 | awk '{print \$3}'" "192.168.77.5/24"
    is "…i jest zapisany z DNS" "nmcli -g ipv4.method,ipv4.dns connection show Kafel-WPA2 | xargs" "manual 192.168.77.1"
    is "…hasło zostało" "sudo nmcli -s -g 802-11-wireless-security.psk connection show Kafel-WPA2" haslo-testowe 1
    is "…bez rozłączania" "sudo journalctl -u NetworkManager --since '$since' | grep -c 'wlan0.*-> deactivating\|wlan0.*-> disconnected'" 0 1
    # WPA3 i ukryta
    page; click 600 570; sleep 0.8; typetext "haslo-wpa3"; key ret; is "WPA3" "$WL" "wlan0:connected:Kafel-WPA3"
    page; click 600 634; sleep 0.8; typetext "Kafel-Ukryta"; keys tab tab; typetext "haslo-ukryte"; key ret; is "sieć ukryta" "$WL" "wlan0:connected:Kafel-Ukryta"
    elif [ "$part" = firmowa ]; then
    # firmowa: zła domena serwera, potem dobra; certyfikat z pliku
    vssh "mv ~/Downloads/ca.pem /tmp/ca.dobry; openssl req -x509 -newkey rsa:2048 -nodes -days 9 -subj '/CN=Kafel Test CA' -keyout /dev/null -out ~/Downloads/ca.pem 2>/dev/null"
    click 600 378; sleep 0.8; typetext "jan"; key tab; typetext "tajne"; keys tab tab down tab spc; sleep 0.8; shot "$out/4-plik.png"; key ret; sleep 0.4
    key tab; typetext "radius.kafel.test"; key ret; is "802.1X: łączenie" "$WL" "wlan0:connecting*:Kafel-Firma"
    is "obcy urząd certyfikatu: odmowa" "$SAVED" 0 60; vssh "mv /tmp/ca.dobry ~/Downloads/ca.pem"; sleep 1
    key tab; typetext "tajne"; keys tab tab tab tab ctrl-a; typetext "inny.test"; shot "$out/5-firmowa.png"; key ret; is "…druga próba" "$WL" "wlan0:connecting*:Kafel-Firma"
    is "zła domena serwera: odmowa" "$SAVED" 0 60; sleep 1; shot "$out/6-firmowa-blad.png"
    key tab; typetext "tajne"; keys tab tab tab tab ctrl-a; typetext "radius.kafel.test"; key ret; is "802.1X: PEAP z certyfikatem z pliku" "$WL" "wlan0:connected:Kafel-Firma"
    is "certyfikat serwera sprawdzany" "sudo nmcli -g 802-1x.domain-suffix-match connection show Kafel-Firma" radius.kafel.test 1
    elif [ "$part" = certyfikat ]; then
    click 600 442; is "sieć otwarta: jedno kliknięcie" "$WL" "wlan0:connected:Kafel-Otwarta"
    page; click 600 442; sleep 0.8; keys shift-tab down down tab; typetext jan; keys tab spc; sleep 0.8; keys ret; sleep 0.4; key tab; typetext p12haslo
    keys tab tab down tab spc; sleep 0.8; keys ret; sleep 0.4; key tab; shot "$out/7-certyfikat.png"; key ret
    is "802.1X: certyfikat użytkownika (TLS)" "$WL" "wlan0:connected:Kafel-Firma"
    else
    # VPN: plik WireGuard z Ustawień, włączany w panelu sieci na pasku; OpenVPN z hasłem
    bottom() { sleep "${1:-0.8}"; for _ in 1 2 3 4 5 6 7 8; do click 700 600 wheel-down; done; sleep 0.5; }      # „Dodaj VPN” na dole okna
    local ACT="nmcli -t -f NAME,STATE connection show --active | grep"
    bottom; click 600 680; sleep 0.8; shot "$out/2-plik.png"; keys down ret; is "WireGuard: plik dodany" "nmcli -g connection.type connection show praca" wireguard
    bottom; shot "$out/3-dodany.png"; click 1143 616; is "…włączony przełącznikiem" "$ACT praca" "praca:activated"
    is "…ruch idzie przez tunel" "ping -c1 -W2 10.9.0.1 >/dev/null && echo tak" tak 5
    bottom; click 1050 616; sleep 0.8; shot "$out/4-ustawienia.png"; keys tab spc tab tab ret; is "zapis ustawień" "nmcli -g connection.autoconnect connection show praca" yes
    is "…zostawia klucze" "sudo grep -c '^preshared-key=.\\|^private-key=.' /etc/NetworkManager/system-connections/praca.nmconnection" 2 1
    is "…i działające połączenie" "ping -c1 -W2 10.9.0.1 >/dev/null && echo tak" tak 5
    bottom; click 600 680; sleep 0.8; keys ret; is "OpenVPN: plik dodany" "nmcli -g connection.type connection show biuro" vpn
    bottom; click 1143 552; sleep 2; typetext anna; key tab; typetext sekret; keys tab spc; shot "$out/5-logowanie.png"; keys shift-tab ret; is "…pyta o hasło i łączy" "$ACT biuro" "biuro:activated"
    is "…bez przejmowania całego ruchu" "ip route show default | grep -c tun" 0 5
    # serwer stoi w sieci bez bramy, więc NetworkManager szuka go przez kabel – w prawdziwej sieci to nie występuje
    vssh "sudo ip route replace 192.168.77.1 dev wlan0 metric 10"
    is "…serwer odpowiada" "ping -c1 -W2 10.8.0.1 >/dev/null && echo tak" tak 5
    vssh "pkill -x kafel-settings"; sleep 0.6      # ikona sieci: miejsce zależy od tego, czy jest dźwięk
    click "$(vssh "python3 -c 'import json; print(round(json.load(open(\"/tmp/kafel-wm.json\"))[\"traySlots\"][\"network\"]))'")" 780; sleep 1.2; shot "$out/6-panel.png"
    click 1120 672; is "panel na pasku: wyłącza VPN" "$ACT -c praca" 0; sleep 0.6; click 1120 672; is "…i włącza" "$ACT praca" "praca:activated"
    is "…z dymkiem" "python3 -c 'import json; print(json.load(open(\"/tmp/kafel-wm.json\"))[\"toastTexts\"])'" "*Połączono z „praca”*" 8
    fi
    echo "zrzuty: $out/"
    return $fail
}

# Data i czas z prawdziwym systemd-timedated: zmiany z zewnątrz (timedatectl) i z Ustawień
datetime() {
    setup; start; push      # daty późniejsze niż kompilacja systemd w maszynie – starszych nie przyjmuje
    vssh "sudo timedatectl set-ntp false; sudo timedatectl set-timezone Europe/Warsaw; sudo timedatectl set-time '2027-07-01 10:15:20'
          printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null"
    session
    local out="$V/time"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    bar() { vssh "python3 -c 'import json; print(*json.load(open(\"/tmp/kafel-wm.json\"))[\"clock\"], sep=\" | \")'"; }
    shows() { local got; for _ in 1 2 3 4 5 6; do got="$(bar)"; [[ "$got" =~ $2 ]] && { ok "$1 ($got)"; return; }; sleep 0.4; done; bad "$1 (jest: $got, oczekiwano: $2)"; }
    zone() { vssh "timedatectl show -p Timezone --value"; }
    key esc; sleep 0.5
    shows "zegar na starcie" '^10:1[5-7] \| 01.07.2027$'
    vssh "sudo timedatectl set-timezone Asia/Tokyo"
    shows "zmiana strefy z zewnątrz: od razu na pasku" '^17:1[5-7] \| 01.07.2027$'
    vssh "sudo timedatectl set-time '2027-12-22 23:40:05'"
    shows "skok zegara: od razu na pasku" '^23:4[01] \| 22.12.2027$'
    vssh "sudo timedatectl set-timezone Europe/Warsaw"
    vssh "cd ~/.config/kafel && echo '{\"clock\":{\"hours24\":false,\"seconds\":true,\"date\":\"text\",\"weekStart\":7}}' > n.json && mv n.json system.json"
    shows "format z Ustawień: 12 godzin, sekundy, data słownie" '^3:4[01]:[0-9]{2} PM \| śr\.?, 22 gru'
    local a b; a="$(bar)"; sleep 1.3; b="$(bar)"; [ "$a" != "$b" ] && ok "sekundy idą" || bad "sekundy stoją: $a"
    click $(( W - 60 )) $(( H - 20 )); sleep 1; shot "$out/1-kalendarz.png"; key esc; sleep 0.5
    # Ustawienia: najpierw anulowane okno hasła (odmowa), potem hasło; każda zmiana to osobne uprawnienie
    password() { sleep 1; typetext kafel; key ret; sleep 1.5; }
    key meta_l-r; sleep 1; typetext "/opt/kafel/kafel-settings --page datetime"; key ret; sleep 4
    key meta_l-up; sleep 1; shot "$out/2-ustawienia.png"
    setdate() { click 940 599; sleep 0.3; key ctrl-a; typetext 01.02.2028; sleep 0.3; click 1128 599; sleep 1.5; }
    setdate; shot "$out/3-haslo.png"; key esc; sleep 1; shot "$out/3-odmowa.png"
    [ "$(vssh "date +%Y")" = 2027 ] && ok "bez potwierdzenia czas się nie zmienia" || bad "czas zmieniony bez potwierdzenia"
    click 1128 689; password
    shows "data ustawiona w Ustawieniach" '^3:4[0-9]:[0-9]{2} PM \| wt\.?, 1 lut'
    for _ in $(seq 20); do click 700 400 wheel-down; done; sleep 0.5
    click 700 366; typetext tokio; sleep 0.6; click 600 418; sleep 0.6; shot "$out/4-strefa.png"; click 1078 301; password
    [ "$(zone)" = Asia/Tokyo ] && ok "strefa wyszukana i zmieniona w Ustawieniach" || bad "strefa: $(zone)"
    shows "nowa strefa na pasku" '^11:4[0-9]:[0-9]{2} PM \| wt\.?, 1 lut'
    click 1143 113; password
    [ "$(vssh "timedatectl show -p NTP --value")" = yes ] && ok "synchronizacja włączona w Ustawieniach" || bad "synchronizacja nie włączona"
    shot "$out/5-synchronizacja.png"
    key meta_l-l; sleep 1.5; shot "$out/6-blokada.png"
    vssh "sudo timedatectl set-timezone UTC; sudo timedatectl set-ntp true"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; sudo rm -f /etc/profile.d/00-kafel-test.sh" 2>/dev/null
    echo "zrzuty: $out/"
    return $fail
}

# Gra w sesji KMS (tools/pointer-test.c): kliknięcie blokuje wskaźnik, ruch myszy virtio (QMP rel → libinput → KmsInput)
# dociera jako ruch względny, bez zwykłego ruchu; Super zdejmuje blokadę
input() {
    setup; start; push
    tar -C build-host -cf - kafel-pointer-test kafel-uinput-input | vssh "tar -C /opt/kafel -xf -"
    session "" '{"keyboard":{"repeatDelay":300,"repeatRate":30}}'
    local out="$V/input"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0 mark=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    conf() { vssh "cd ~/.config/kafel && cat > n.json && mv n.json system.json" <<< "$1"; sleep 0.5; }
    dev() { mark="$(vssh "wc -l < /tmp/in.out")"; vssh "sudo /opt/kafel/kafel-uinput-input $1" <<< "$2"; sleep 0.2; new="$(vssh "tail -n +$(( mark + 1 )) /tmp/in.out")"; }
    local new=""
    sum() { awk -v k="$1" -v f="$2" '$0 ~ k {s+=$f} END{printf "%.0f", s}' <<< "$new"; }
    is() { [ "$2" = "$3" ] && ok "$1" || bad "$1 (jest: $2, oczekiwano: $3)"; }
    within() { [ "$2" -ge "$3" ] && [ "$2" -le "$4" ] && ok "$1 ($2)" || bad "$1 (jest: $2, oczekiwano $3…$4)"; }
    vssh "ls /dev/uinput >/dev/null 2>&1 || sudo modprobe uinput"
    key esc; sleep 1
    vssh 'K=$(pgrep -x kafel); eval $(tr "\0" "\n" < /proc/$K/environ | grep -E "^XDG_RUNTIME_DIR=" | sed "s/^/export /")
          export WAYLAND_DISPLAY=$(grep -o "gniazdo Wayland kafel-[0-9]*" ~/.local/state/kafel/session.log | tail -1 | cut -d" " -f3)
          KAFEL_TEST_KEYBOARDS=1 nohup /opt/kafel/kafel-pointer-test free Wejscie 150 > /tmp/in.out 2>&1 &'
    sleep 2; click $(( W / 2 )) $(( H / 2 )); sleep 0.5
    vssh "grep -qx 'repeat 30 300' /tmp/in.out" && ok "nowy program dostaje powtarzanie z Ustawień (30/s po 300 ms)" || bad "powtarzanie na starcie: $(vssh 'grep repeat /tmp/in.out' | tr '\n' ' ')"

    local moves=$'rel 20 0\nsleep 10\nrel 20 0\nsleep 10\nrel 20 0\nsleep 10\nrel -20 0\nsleep 10\nrel -20 0\nsleep 10\nrel -20 0'
    dev mouse $'wheel -1\nsleep 50\nbutton left 1\nsleep 60\nbutton left 0'
    is "kółko w dół: jeden ząbek" "$(sum '^axis 0' 3)" 10
    { grep -qx "source 0" <<< "$new" && grep -qx "discrete 0 1" <<< "$new"; } && ok "kółko: źródło i ząbki (Blender, GTK)" || bad "opis kółka: $new"
    grep -qx "button 272 1" <<< "$new" && ok "lewy przycisk" || bad "lewy przycisk: $new"

    conf '{"keyboard":{"repeatDelay":250,"repeatRate":50},"mouse":{"speed":-0.5,"acceleration":false,"natural":true,"leftHanded":true,"scrollSpeed":2}}'
    is "nowe powtarzanie u działającego programu" "$(vssh 'grep ^repeat /tmp/in.out | tail -1')" "repeat 50 250"
    dev mouse $'rel 20 0\nsleep 10\nrel 20 0\nsleep 10\nrel 20 0\nsleep 10\nwheel -1\nsleep 50\nbutton left 1\nsleep 60\nbutton left 0'
    is "szybkość -50% bez przyspieszenia: 60 → 30" "$(sum '^rel' 2)" 30
    is "przewijanie naturalne × 2" "$(sum '^axis 0' 3)" -20
    grep -qx "button 273 1" <<< "$new" && ok "zamienione przyciski: lewy działa jak prawy" || bad "zamiana przycisków: $new"
    conf '{"mouse":{"scrollSpeed":0.25}}'
    dev mouse $'rel -30 0\nwheel -1\nsleep 40\nwheel -1\nsleep 40\nwheel -1\nsleep 40\nwheel -1'
    is "wolne kółko × 0,25: cztery ząbki = jeden" "$(sum '^axis 0' 3)" 10

    dev touchpad $'tap\nsleep 400\nscroll 30'
    grep -qx "button 272 1" <<< "$new" && ok "gładzik: stuknięcie klika" || bad "stuknięcie: $new"
    local full; full="$(sum '^axis 0' 3)"
    [ "${full#-}" -gt 20 ] && ok "gładzik: przewijanie dwoma palcami ($full)" || bad "przewijanie gładzikiem: $full"
    awk '/^axis 0/ && $3 != int($3) {f=1} END{exit !f}' <<< "$new" && ok "gładzik: ruch z ułamkiem, bez zaokrąglania do całych jednostek" || bad "gładzik: same liczby całkowite"
    { grep -qx "source 1" <<< "$new" && grep -qx "stop 0" <<< "$new" && ! grep -q "^discrete" <<< "$new"; } \
        && ok "gładzik: źródło „palce” i koniec przewijania" || bad "opis przewijania gładzikiem: $new"
    dev touchpad $'pinch 2.0\nsleep 300'
    { grep -qx "pinch-begin 2" <<< "$new" && grep -qx "pinch-end 0" <<< "$new"; } && ok "gładzik: szczypanie dociera do programu" || bad "szczypanie: $new"
    within "gładzik: rozsuwanie palców przybliża (skala × 100)" "$(awk '/^pinch [0-9]/ {s=$2} END{printf "%.0f", s*100}' <<< "$new")" 130 230
    dev touchpad $'pinch 0.4\nsleep 300'
    within "gładzik: zsuwanie oddala" "$(awk '/^pinch [0-9]/ {s=$2} END{printf "%.0f", s*100}' <<< "$new")" 20 80
    conf '{"gestures":{"touchpad":false}}'
    dev touchpad $'swipe3 30\nsleep 300'
    { grep -qx "swipe-begin 3" <<< "$new" && grep -qx "swipe-end 0" <<< "$new"; } && ok "trzy palce przy wyłączonych gestach Kafla: dla programu" || bad "trzy palce dla programu: $new"
    conf '{"gestures":{"touchpad":true}}'
    dev touchpad $'swipe3 -30\nsleep 1000'       # w lewo = następny pulpit: okno programu znika spod kursora
    { ! grep -q "^swipe" <<< "$new" && grep -qx leave <<< "$new"; } && ok "trzy palce przy włączonych gestach: Kafel zmienia pulpit, program nic nie dostaje" || bad "trzy palce dla Kafla: $new"
    dev touchpad $'swipe3 30\nsleep 1000'        # z powrotem
    click $(( W / 2 + 40 )) $(( H / 2 )); sleep 0.3
    conf '{"touchpad":{"tap":false,"natural":true,"scrollSpeed":0.25}}'
    dev touchpad $'tap\nsleep 400\nscroll 30'
    grep -q "^button" <<< "$new" && bad "stuknięcie mimo wyłączenia: $new" || ok "gładzik: stuknięcie wyłączone"
    local slow; slow="$(sum '^axis 0' 3)"
    within "gładzik: naturalne × 0,25 (pełne: $full) – nic nie ginie w zaokrągleniach" "$(( -slow * 100 / full ))" 20 30

    dev keyboard $'key 30 1\nsleep 50\nkey 30 0\nsleep 50\nkey 48 1\nsleep 50\nkey 48 0'
    { grep -qx "key 30 1" <<< "$new" && grep -qx "key2 30 1" <<< "$new"; } && ok "program z dwiema klawiaturami (Firefox): klawisze do obu" || bad "dwie klawiatury: $new"
    dev keyboard $'key 46 1\nsleep 50\nkey 46 0'
    { grep -qx "key 46 1" <<< "$new" && ! grep -q "^key2" <<< "$new"; } && ok "…po usunięciu jednej pisze druga" || bad "po usunięciu klawiatury: $new"
    dev keyboard $'key 58 1\nsleep 50\nkey 58 0'
    grep -qx "mods 0 2" <<< "$new" && ok "Caps Lock domyślnie" || bad "Caps Lock: $new"
    dev keyboard $'key 58 1\nsleep 50\nkey 58 0'
    conf '{"keyboard":{"capsLock":"ctrl"}}'
    dev keyboard $'key 58 1\nsleep 50\nkey 58 0'
    { grep -qx "mods 4 0" <<< "$new" && ! grep -qx "mods 0 2" <<< "$new"; } && ok "Caps Lock jako Ctrl" || bad "Caps jako Ctrl: $new"

    vssh "pkill -f kafel-pointer-test"
    conf '{"keyboard":{"repeatDelay":200,"repeatRate":5}}'
    key meta_l; sleep 1.5
    vssh "sudo /opt/kafel/kafel-uinput-input keyboard" <<< $'key 30 1\nsleep 1300\nkey 30 0'; shot "$out/powtarzanie.png"
    conf '{"keyboard":{"repeatRate":0}}'
    vssh "sudo /opt/kafel/kafel-uinput-input keyboard" <<< $'key 48 1\nsleep 1000\nkey 48 0'; shot "$out/bez-powtarzania.png"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel"; sleep 2
    echo "zrzuty (w polu wyszukiwania: ok. 6–7 liter „a”, potem jedno „b”): $out/"
    return $fail
}

# Ekran dotykowy: stuknięcie, dwa palce, palce leżące w chwili wygaszenia ekranu i zmiany konsoli. Po każdym program ma
# dostawać zwykłe stuknięcia jednym palcem (dawniej został w nim palec-widmo i dotyk przestawał działać).
touch_screen() {
    setup; start; push
    local out="$V/touch"; mkdir -p "$out"; rm -f "$out"/*.png
    tar -C build-host -cf - kafel-pointer-test kafel-uinput-input | vssh "tar -C /opt/kafel -xf -"
    vssh "echo 'export KAFEL_TEST_MINUTE_MS=1500' | sudo tee /etc/profile.d/kafel-test.sh >/dev/null"
    session "" '{"power":{"lockMinutes":0,"blankMinutes":3}}'
    vssh "sudo rm -f /etc/profile.d/kafel-test.sh; ls /dev/uinput >/dev/null 2>&1 || sudo modprobe uinput"
    local fail=0 new="" mark=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    log() { vssh "cat ~/.local/state/kafel/session.log" 2>/dev/null; }
    # ostatnie stuknięcie ma być całe i jednym palcem
    tapped() { [ "$(tail -2 <<< "$new" | cut -d' ' -f1 | tr '\n' ' ')" = "touch-down touch-up " ] && [ "$(tail -3 <<< "$new" | grep -c touch-down)" = 1 ] && ok "$1" || bad "$1: $(tr '\n' ' ' <<< "$new")"; }
    dev() { mark="$(vssh "wc -l < /tmp/in.out")"; vssh "sudo /opt/kafel/kafel-uinput-input touchscreen" <<< "$1"; sleep 0.3; new="$(vssh "tail -n +$(( mark + 1 )) /tmp/in.out | grep ^touch")"; }
    local tap=$'down 0 500 500\nsleep 100\nup 0\nsleep 300' two=$'down 0 480 500\ndown 1 520 500\nsleep 100'
    client() { vssh 'K=$(pgrep -x kafel); eval $(tr "\0" "\n" < /proc/$K/environ | grep -E "^XDG_RUNTIME_DIR=" | sed "s/^/export /")
          export WAYLAND_DISPLAY=$(grep -o "gniazdo Wayland kafel-[0-9]*" ~/.local/state/kafel/session.log | tail -1 | cut -d" " -f3)
          nohup /opt/kafel/kafel-pointer-test free Dotyk 90 > /tmp/in.out 2>&1 &'; }
    key esc; sleep 1; client; sleep 2
    dev "$tap"; tapped "stuknięcie dociera do programu"
    dev "$two"$'\nup 1\nup 0\nsleep 200\n'"$tap"; tapped "po dwóch palcach"
    dev "$two"$'\nsleep 7000\nup 0\nup 1\nsleep 300\n'"$tap"$'\nsleep 700\n'"$tap"
    log | grep -q "kafel: ekran wygaszony" && ok "ekran zgasł z palcami na ekranie" || bad "ekran nie zgasł"
    tapped "po wygaszeniu z dwoma palcami na ekranie"
    vssh "(sleep 1.8; sudo chvt 2; sleep 1.2; sudo chvt 1) >/dev/null 2>&1 &"
    dev "$two"$'\nsleep 1500\nup 0\nup 1\nsleep 2000\n'"$tap"$'\nsleep 700\n'"$tap"; tapped "po zmianie konsoli z dwoma palcami na ekranie"
    # Klawiatura ekranowa bez trybu tabletu: palec w polu okna Uruchom ją pokazuje, a k, o, t i Enter uruchamiają
    # polecenie „kot”. Na ekranie blokady wystarczy dotknąć kurtyny – inaczej bez klawiatury nie dałoby się wpisać hasła.
    vssh "pkill -x kafel-pointer-t; printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null
          printf '#!/bin/sh\ntouch /tmp/kot-dziala\n' | sudo tee /usr/local/bin/kot >/dev/null; sudo chmod +x /usr/local/bin/kot; rm -f /tmp/kot-dziala"
    session "" '{"power":{"lockMinutes":0,"blankMinutes":0}}'
    st() { sleep 0.4; [ "$(vssh "python3 -c 'import json; s=json.load(open(\"/tmp/kafel-wm.json\")); print($1)'")" = True ] && ok "$2" || bad "$2 (zrzuty: $out)"; }
    fingers() { local p t=''; for p in "$@"; do t+=$'down 0 '"${p/:/ }"$'\nsleep 80\nup 0\nsleep 250\n'; done; dev "$t"$'sleep 700'; }
    local a=89:751 e=218:652 f=348:751 k=695:751 l=782:751 o=738:652 t=392:652 enter=911:751
    key esc; sleep 1; client; sleep 2
    key meta_l-r; sleep 1.2; st 'not s["osk"]["shown"]' "okno Uruchom otwarte klawiszami: bez klawiatury ekranowej"
    fingers 500:330; st 's["osk"]["shown"]' "palec w jego polu: klawiatura ekranowa"
    fingers $k $o $t; shot "$out/1-uruchom.png"; fingers $enter
    vssh "test -e /tmp/kot-dziala" && ok "napisane palcem polecenie uruchomione" || bad "polecenie napisane palcem nie ruszyło (zrzuty: $out)"
    new="$(vssh "grep '^key ' /tmp/in.out | grep -vE '^key (1|19|125) '")"       # 1, 19, 125 = Esc i Super+R z prawdziwej klawiatury
    [ -z "$new" ] && ok "program za oknem Uruchom nie dostał klawiszy" || bad "program za oknem dostał: $(tr '\n' ' ' <<< "$new")"
    key meta_l-l; sleep 1.5; fingers 500:300; st 's["locked"] and s["osk"]["shown"]' "ekran blokady dotknięty palcem: klawiatura ekranowa"
    fingers $k $a $f $e $l; shot "$out/2-blokada.png"; fingers $enter; sleep 1.5; st 'not s["locked"]' "hasło wpisane palcem odblokowuje"
    vssh "sudo rm -f /usr/local/bin/kot /tmp/kot-dziala /etc/profile.d/00-kafel-test.sh"
    vssh "pkill -x kafel-pointer-t; touch /tmp/kafel-stop; pkill -TERM -x kafel"; sleep 2
    return $fail
}

# Czytnik ekranu: prawdziwa Orca (dziennik zamiast głosu) w sesji KMS; klawisze z wirtualnej klawiatury przez libinput
reader() {
    setup; start; push
    vssh "rpm -q orca speech-dispatcher dbus-tools >/dev/null || sudo dnf -y -q install orca speech-dispatcher dbus-tools >/dev/null 2>&1
          printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null
          printf '#!/bin/sh\nexec /usr/bin/orca --debug --debug-file=/tmp/orka.log \"\$@\"\n' | sudo tee /usr/local/bin/orca >/dev/null; sudo chmod +x /usr/local/bin/orca; rm -f /tmp/orka.log"
    session "" '{"accessibility":{"screenReader":true}}'
    local out="$V/reader" fail=0; mkdir -p "$out"
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    # Orca zapisuje dziennik z opóźnieniem: kroki tylko zapamiętują chwilę, oceniamy po wylogowaniu
    local steps=()
    step() { steps+=("$(vssh 'date +%T.%N')|$1|$2|${3:-}"); }          # nazwa | co ma być w dzienniku od tej chwili do następnego kroku | „nie” = nie ma tego być aż do końca
    st() { vssh "python3 -c 'import json; s=json.load(open(\"/tmp/kafel-wm.json\")); print($1)'"; }
    vssh 'for i in $(seq 60); do pgrep -f "[/]usr/bin/orca" >/dev/null && break; sleep 0.5; done'; sleep 5
    key esc; sleep 0.8; step "powłoka mówi przez Orkę" "PresentMessage called with: .Ekran Start"; key meta_l; sleep 1.5
    step "Insert+T: Orca podaje godzinę" "SPEECH OUTPUT: .[0-9]+:[0-9]+"; key insert-t; sleep 1.5
    [ "$(st 's["search"]')" = "" ] && ok "litera polecenia nie trafiła do powłoki" || bad "wyszukiwarka: $(st 's["search"]')"
    key esc; sleep 0.5
    step "Orca czyta okno programu" "SPEECH OUTPUT: .Ustawienia"
    vssh 'K=$(pgrep -x kafel); eval $(tr "\0" "\n" < /proc/$K/environ | grep -E "^(XDG_RUNTIME_DIR|DBUS_SESSION_BUS_ADDRESS)=" | sed "s/^/export /")
          export WAYLAND_DISPLAY=$(grep -o "gniazdo Wayland kafel-[0-9]*" ~/.local/state/kafel/session.log | tail -1 | cut -d" " -f3)
          QT_QPA_PLATFORM=wayland nohup /opt/kafel/kafel-settings --page accessibility > /tmp/ust.out 2>&1 &'
    sleep 4; step "…i kontrolkę po Tab" "SPEECH OUTPUT: .Czytnik ekranu"
    for _ in 1 2 3; do key tab; sleep 0.5; done
    step "menu okna" "PresentMessage called with: .Maksymalizuj"; key alt-spc; sleep 1; key esc; sleep 0.5
    step "blokada" "PresentMessage called with: .Ekran zablokowany"; key meta_l-l; sleep 1.5
    step "hasło nie dochodzi do Orki" "keyval_name=" nie; step "prośba o hasło" "PresentMessage called with: .Wpisz hasło"
    typetext kafel; sleep 0.5; key ret; sleep 2
    [ "$(st 's["locked"]')" = False ] && ok "odblokowane hasłem" || bad "ekran dalej zablokowany"
    step "odblokowanie" "PresentMessage called with: .Odblokowano" wcześniej
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 3; rm -f /tmp/kafel-stop"
    vssh 'pgrep -f "[/]usr/bin/orca" >/dev/null' && bad "Orca została po wylogowaniu" || ok "wylogowanie kończy Orkę"
    vssh "cat /tmp/orka.log" > "$out/orka.log"; vssh "cat ~/.local/state/kafel/session.log" > "$out/session.log"
    vssh "sudo rm -f /usr/local/bin/orca /etc/profile.d/00-kafel-test.sh"
    printf '%s\n' "${steps[@]}" | python3 -c '
import re, sys
bad, last, log = 0, "", []
for l in open(sys.argv[1], errors="replace"):          # wiersze bez czasu należą do poprzedniego
    m = re.match(r"\d\d:\d\d:\d\d\.\d+", l); last = m[0] if m else last; log.append((last, l))
steps = [s.rstrip("\n").split("|", 3) for s in sys.stdin]
for i, (t, name, want, how) in enumerate(steps):
    end = next((s[0] for s in steps[i + 1:] if s[0][:10] > t[:10]), "99")
    if how == "wcześniej": t = steps[i - 1][0]
    if how: end = "99"
    hit = [l for when, l in log if t[:15] <= when < end[:15] and re.search(want, l)]
    good = bool(hit) != (how == "nie"); bad += not good
    print("OK   " if good else "BŁĄD ", name, "" if good else (hit[:2] or "– nie ma w dzienniku"))
sys.exit(bad > 0)' "$out/orka.log" || fail=1
    echo "dziennik Orki: $out/orka.log"; return $fail
}

# Dostępność: lupa (klik trafia tam, gdzie widać), klawisze trwałe, mysz z klawiatury, wysoki kontrast – prawdziwy libinput
access() {
    setup; start; push
    tar -C build-host -cf - kafel-pointer-test kafel-uinput-input | vssh "tar -C /opt/kafel -xf -"
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null; ls /dev/uinput >/dev/null 2>&1 || sudo modprobe uinput"
    session "" '{"accessibility":{"stickyKeys":true,"mouseKeys":true}}'
    local out="$V/access"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0 new="" mark=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { [ "$2" = "$3" ] && ok "$1" || bad "$1 (jest: $2, oczekiwano: $3)"; }
    st() { sleep 0.4; vssh "python3 -c 'import json; s=json.load(open(\"/tmp/kafel-wm.json\")); l=s[\"lens\"]; print($1)'"; }
    conf() { vssh "cd ~/.config/kafel && cat > n.json && mv n.json system.json" <<< "$1"; sleep 0.8; }
    dev() { mark="$(vssh "wc -l < /tmp/in.out")"; vssh "sudo /opt/kafel/kafel-uinput-input $1" <<< "$2"; sleep 0.3; new="$(vssh "tail -n +$(( mark + 1 )) /tmp/in.out")"; }
    tapkeys() { for k in "$@"; do printf 'key %s 1\nsleep 40\nkey %s 0\nsleep 40\n' "$k" "$k"; done; }
    at() { mark="$(vssh "wc -l < /tmp/in.out")"; click "$1" "$2"; sleep 0.4; vssh "tail -n +$(( mark + 1 )) /tmp/in.out" | grep '^motion' | tail -1; }
    key esc; sleep 1
    vssh 'K=$(pgrep -x kafel); eval $(tr "\0" "\n" < /proc/$K/environ | grep -E "^XDG_RUNTIME_DIR=" | sed "s/^/export /")
          export WAYLAND_DISPLAY=$(grep -o "gniazdo Wayland kafel-[0-9]*" ~/.local/state/kafel/session.log | tail -1 | cut -d" " -f3)
          nohup /opt/kafel/kafel-pointer-test free Dostep 150 > /tmp/in.out 2>&1 &'
    sleep 2

    # klawisze trwałe
    local X=$(( W / 2 + 60 )) Y=$(( H / 2 + 40 )) plain zoomed
    plain="$(at $X $Y)"
    dev keyboard "$(tapkeys 42)"
    is "Shift po puszczeniu czeka" "$(st '[h["name"] for h in l["held"]]')" "['Shift']"
    grep -qx "mods 1 0" <<< "$new" && ok "program ma wciśnięty Shift" || bad "mods po Shift: $new"
    shot "$out/1-trwale.png"
    dev keyboard "$(tapkeys 30)"
    is "następny klawisz go zużywa" "$(st 'l["held"]')" "[]"
    grep -qx "mods 0 0" <<< "$new" && ok "program dostał puszczenie" || bad "mods po literze: $new"
    dev keyboard "$(tapkeys 125 125)"
    is "dwa razy Super: ekran Start" "$(st 's["start"]')" True
    dev keyboard "$(tapkeys 125 125)"

    # lupa
    dev keyboard "$(tapkeys 125 13 125 13 125 13)"
    is "Super i + trzy razy: powiększenie" "$(st 'round(l["level"],2)')" 1.95
    zoomed="$(at $X $Y)"
    is "klik przy powiększeniu w to samo miejsce programu" "$zoomed" "$plain"
    click $(( X - 150 )) $(( Y - 90 )); shot "$out/2-lupa.png"
    is "środek lupy pod wskaźnikiem" "$(st '(round(l["x"]), round(l["y"]))')" "($(( X - 150 )), $(( Y - 90 )))"
    sleep 0.6; is "powiększenie zapisane" "$(vssh 'python3 -c "import json,os; print(json.load(open(os.path.expanduser(\"~/.config/kafel/system.json\")))[\"accessibility\"][\"zoom\"])"')" 1.95
    vssh "sudo /opt/kafel/kafel-uinput-input mouse" <<< $'rel 5 5\nsleep 50'
    dev keyboard "$(tapkeys 125 11)"
    is "Super i 0 wyłącza" "$(st 'l["level"]')" 1

    # mysz z klawiatury
    click $X $Y; sleep 0.3
    dev keyboard $'key 77 1\nsleep 700\nkey 77 0\nsleep 50\nkey 76 1\nsleep 60\nkey 76 0'
    [ "$(grep -c '^motion' <<< "$new")" -gt 20 ] && ok "6 na klawiaturze numerycznej rusza wskaźnikiem ($(grep -c '^motion' <<< "$new") kroków)" || bad "ruch z klawiatury: $new"
    { grep -qx "button 272 1" <<< "$new" && grep -qx "button 272 0" <<< "$new"; } && ok "5 klika" || bad "klik z klawiatury: $new"
    dev keyboard "$(tapkeys 125 50 111 1)"
    grep -qx "button 273 1" <<< "$new" && ok "Super i M, Delete: prawy przycisk" || bad "tryb wskaźnika: $new"
    is "Esc kończy tryb wskaźnika" "$(st 'l["pointerMode"]')" False

    # wygląd
    conf '{"accessibility":{"contrast":true,"reduceMotion":true},"appearance":{"scheme":"dark"}}'; shot "$out/3-kontrast.png"
    key meta_l; sleep 1; shot "$out/4-kontrast-start.png"; key esc
    conf '{"accessibility":{"contrast":true},"appearance":{"scheme":"light"}}'
    vssh "pkill -f kafel-pointer-test"; key meta_l-r; sleep 1.5; typetext "/opt/kafel/kafel-settings --page accessibility"; key ret; sleep 5; shot "$out/5-ustawienia.png"
    vssh "cat ~/.local/state/kafel/session.log" > "$out/session.log"
    grep -aE 'ReferenceError|TypeError|Unable to assign|is not defined|Binding loop' "$out/session.log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sudo rm -f /etc/profile.d/00-kafel-test.sh"; sleep 2
    echo "zrzuty: $out/"; return $fail
}

# Przywracanie okien po zalogowaniu: po wylogowaniu, nagłym końcu, awarii i ponownym uruchomieniu maszyny
restore() {
    setup; start; push
    vssh "rpm -q foot >/dev/null || sudo dnf -y -q install foot >/dev/null 2>&1
          printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null
          mkdir -p ~/.local/share/applications; printf '[Desktop Entry]\nType=Application\nName=Ustawienia\nExec=/opt/kafel/kafel-settings\n' > ~/.local/share/applications/kafel-settings.desktop; sync"
    local out="$V/restore"; mkdir -p "$out"; rm -f "$out"/*
    local fail=0 want got file="~/.local/state/kafel/windows.json"
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    snap() { vssh "python3 -c '
import json
s = json.load(open(\"/tmp/kafel-wm.json\"))
for w in sorted(s[\"windows\"], key=lambda w: w[\"z\"] if not w[\"minimized\"] else 0):
    f = w[\"frame\"]; print(w[\"title\"].split(\":\")[0], w[\"mode\"], w[\"zone\"], w[\"workspace\"], \"zminimalizowane\" if w[\"minimized\"] else (f[\"x\"], f[\"y\"], f[\"w\"], f[\"h\"]), \"aktywne\" if w[\"active\"] else \"\")
print(\"pulpit\", s[\"workspace\"], \"start\", s[\"start\"])'" 2>/dev/null; }
    same() { for _ in $(seq 30); do got="$(snap)"; [ "$got" = "$want" ] && { ok "$1"; return; }; sleep 0.5; done; bad "$1"; diff <(echo "$want") <(echo "$got"); }
    login() { vssh "pkill -x foot; pkill -x kafel-settings; rm -f /tmp/kafel-stop /tmp/kafel-wm.json; sudo systemctl restart getty@tty1"; up; }
    up() { for _ in $(seq 60); do vssh "test -s /tmp/kafel-wm.json" && return; sleep 1; done; }
    gone() { for _ in $(seq 20); do vssh "pgrep -x kafel >/dev/null" || return; sleep 0.5; done; }
    open() { key meta_l-r; sleep 0.8; typetext "$1"; key ret; sleep 2; }
    vssh "rm -f $file"; session "" '{"session":{"restoreWindows":true}}'
    key esc; sleep 0.5; open foot; key meta_l-left; sleep 0.5
    open foot; click 640 300; sleep 0.3
    open /opt/kafel/kafel-settings; key meta_l-up; sleep 0.5; key meta_l-down; key meta_l-down; sleep 0.5
    open "foot -T Drugi"; key meta_l-ctrl-shift-right; sleep 3; want="$(snap)"; echo "$want"; shot "$out/1-przed.png"
    [ "$(wc -l <<< "$want")" = 5 ] || bad "przygotowanie okien"
    vssh "stat -c %a $file" | grep -qx 600 && ok "zapis w trakcie sesji, tylko dla właściciela" || bad "brak zapisu"

    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel"; gone; login
    want="${want//Drugi/foot}"; same "po nagłym końcu sesji okna jak przedtem"; shot "$out/2-po.png"
    vssh "test ! -e $file" && ok "zapis zużyty przy przywracaniu" || bad "zapis został"
    # później niż 5 s po starcie (wcześniej skrypt sesji spróbowałby trybu programowego), ale przed końcem uspokajania (20 s)
    sleep 5; vssh "touch /tmp/kafel-stop; pkill -KILL -x 'kafel-guard|kafel'"; gone; login; sleep 4
    [ "$(snap | grep -c "^pulpit")" = 1 ] && [ "$(snap | wc -l)" = 1 ] && ok "awaria zaraz po przywróceniu: następne logowanie bez programów" || bad "awaria zaraz po przywróceniu: $(snap)"

    # od nowa: trzy okna; wylogowanie z prośbą o zamknięcie okien
    key esc; open foot; key meta_l-right; sleep 0.5; open foot; sleep 0.5; key meta_l-r; sleep 0.8; typetext /opt/kafel/kafel-settings; key ret; sleep 22; want="$(snap)"; echo "$want"
    vssh "touch /tmp/kafel-stop"; hmp system_powerdown; sleep 1.2; shot "$out/3-menu.png"
    local i; i="$(vssh "python3 -c 'import json; p=json.load(open(\"/tmp/kafel-wm.json\"))[\"power\"]; print(p[\"items\"].index(\"logout\")-p[\"items\"].index(p[\"current\"]) if p[\"current\"] in p[\"items\"] else p[\"items\"].index(\"logout\")-int(p[\"current\"]))'")"
    while [ "${i:-0}" -gt 0 ]; do key down; sleep 0.3; i=$((i - 1)); done; while [ "${i:-0}" -lt 0 ]; do key up; sleep 0.3; i=$((i + 1)); done
    shot "$out/3a-wybor.png"; key ret; sleep 1.5; shot "$out/3b-wylogowanie.png"; gone; vssh "cat ~/.local/state/kafel/session.log" > "$out/wylogowanie.log"; vssh "pgrep -ax foot; pgrep -ax kafel" | sed "s/^/   został: /"; vssh "pgrep -x foot" >/dev/null && bad "programy nie zamknięte" || ok "wylogowanie z menu"
    login; same "po wylogowaniu z menu okna jak przedtem"; shot "$out/4-po.png"

    # ponowne uruchomienie komputera z terminala, gdy przywracanie już się uspokoiło
    sleep 22; vssh "rm -f /tmp/kafel-stop; sudo systemctl reboot" ; sleep 8
    for _ in $(seq 60); do vssh true && break; sleep 1; done; up; same "po ponownym uruchomieniu komputera okna jak przedtem"; shot "$out/5-po.png"

    # wyłączone: nic nie wraca i nic nie zostaje na dysku
    vssh "echo '{\"session\":{\"restoreWindows\":false}}' > ~/.config/kafel/n.json; mv ~/.config/kafel/n.json ~/.config/kafel/system.json"; sleep 1
    vssh "test ! -e $file" && ok "wyłączenie usuwa zapis" || bad "zapis został po wyłączeniu"
    vssh "cat ~/.local/state/kafel/session.log" > "$out/session.log"
    grep -aE 'ReferenceError|TypeError|Unable to assign|is not defined|Binding loop' "$out/session.log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sudo rm -f /etc/profile.d/00-kafel-test.sh; rm -f ~/.local/share/applications/kafel-settings.desktop"
    echo "zrzuty: $out/"; return $fail
}

# Awaria Kafla na prawdziwej karcie (kafel-guard): karta i wejście wracają od logind, program Qt zostaje, inne startują od nowa
crash() {
    setup; start; push
    vssh "rpm -q foot >/dev/null || sudo dnf -y -q install foot >/dev/null 2>&1
          printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null; rm -f /tmp/kafel-wm.json
          mkdir -p ~/.local/share/applications; printf '[Desktop Entry]\nType=Application\nName=Ustawienia\nExec=/opt/kafel/kafel-settings\n' > ~/.local/share/applications/kafel-settings.desktop"
    local out="$V/crash"; mkdir -p "$out"; rm -f "$out"/*; local fail=0 want qt k log="~/.local/state/kafel/session.log"
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-30}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.4; done; bad "$1"; shot "$out/blad-$SECONDS.png"; }
    st() { echo "python3 -c 'import json,sys; s=json.load(open(\"/tmp/kafel-wm.json\")); sys.exit(not ($1))'"; }
    snap() { vssh "python3 -c 'import json; print(sorted((w[\"title\"].split(\":\")[0].split(\" –\")[0], w[\"mode\"], w[\"zone\"], sorted(w[\"frame\"].items())) for w in json.load(open(\"/tmp/kafel-wm.json\"))[\"windows\"]))'"; }
    die() { k="$(vssh 'pgrep -x kafel')"; vssh "rm -f /tmp/kafel-wm.json; pkill -$1 -x kafel"; is "po awarii ($1) Kafel wstaje sam" "test -s /tmp/kafel-wm.json && pgrep -x kafel | grep -vqx '$k'" 50; }
    session
    key esc; sleep 0.5; key meta_l-r; sleep 0.8; typetext foot; key ret; sleep 2; key meta_l-left; sleep 0.5
    key meta_l-r; sleep 0.8; typetext /opt/kafel/kafel-settings; key ret; sleep 3; key meta_l-right; sleep 1.5
    want="$(snap)"; qt="$(vssh 'pgrep -x kafel-settings')"; echo "      $want"; shot "$out/1-przed.png"
    [ "$(grep -o tiled <<< "$want" | wc -l)" = 2 ] || bad "przygotowanie okien"
    die KILL
    for _ in $(seq 25); do [ "$(snap)" = "$want" ] && break; sleep 0.5; done; [ "$(snap)" = "$want" ] && ok "okna na dawnych miejscach" || bad "okna: $(snap)"
    [ "$(vssh 'pgrep -x kafel-settings')" = "$qt" ] && ok "program Qt to ten sam proces" || bad "program Qt uruchomiony od nowa"
    is "terminal uruchomiony od nowa, jeden" "[ \$(pgrep -cx foot) = 1 ]"; shot "$out/2-po.png"
    is "ta sama karta, nie tryb programowy" "[ \$(grep -c 'tryb programowy' $log) = 0 ]" 1
    key meta_l-r; sleep 1; is "klawiatura działa" "$(st 's["runDialog"]')"; key esc
    key ctrl-alt-f2; sleep 2; key ctrl-alt-f1; sleep 2; key meta_l-r; is "przełączanie konsol działa" "$(st 's["runDialog"]')"; key esc; sleep 0.5
    key meta_l-l; is "ekran zablokowany" "$(st 's["locked"]')"; sleep 1
    die SEGV; is "po awarii dalej zablokowany" "$(st 's["locked"]')" 1; sleep 1; shot "$out/3-blokada.png"
    key spc; sleep 0.8; key backspace; typetext kafel; key ret; is "odblokowanie hasłem" "$(st 'not s["locked"]')"; sleep 1; shot "$out/4-odblokowany.png"
    vssh "cat $log" > "$out/session.log"
    grep -aE 'ReferenceError|TypeError|Unable to assign|is not defined|Binding loop' "$out/session.log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel"; is "wylogowanie kończy sesję razem ze strażnikiem" "! pgrep -x 'kafel|kafel-guard'"
    vssh "sudo rm -f /etc/profile.d/00-kafel-test.sh; rm -f ~/.local/share/applications/kafel-settings.desktop"
    echo "zrzuty: $out/"; return $fail
}

pointer() {
    setup; start; push
    vssh "cat > /opt/kafel/kafel-pointer-test && chmod +x /opt/kafel/kafel-pointer-test" < build-host/kafel-pointer-test
    session
    local out="$V/pointer"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    # ruch względny trafia do myszy virtio (mysz PS/2 to VMMouse – jądro przełącza ją na ruch bezwzględny);
    # bez "device" w input-send-event – QEMU 10 z nim się wywraca
    rel() { qmp "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[{\"type\":\"rel\",\"data\":{\"axis\":\"x\",\"value\":$1}},{\"type\":\"rel\",\"data\":{\"axis\":\"y\",\"value\":$2}}]}}" >/dev/null; sleep 0.03; }
    key esc; sleep 1           # ekran Start po zalogowaniu
    vssh 'K=$(pgrep -x kafel); eval $(tr "\0" "\n" < /proc/$K/environ | grep -E "^XDG_RUNTIME_DIR=" | sed "s/^/export /")
          # gniazdo tej sesji z dziennika (w katalogu runtime zostają gniazda poprzednich sesji)
          export WAYLAND_DISPLAY=$(grep -o "gniazdo Wayland kafel-[0-9]*" ~/.local/state/kafel/session.log | tail -1 | cut -d" " -f3)
          nohup /opt/kafel/kafel-pointer-test lock Gra 120 > /tmp/ptr.out 2>&1 &'
    sleep 3
    vssh "grep -qx ready /tmp/ptr.out" && ok "gra widzi zwp_pointer_constraints_v1 i zwp_relative_pointer_manager_v1" || bad "gra: $(vssh 'cat /tmp/ptr.out' | head -3 | tr '\n' ' ')"
    click $(( W / 2 )) $(( H / 2 )); sleep 1
    vssh "grep -qx locked /tmp/ptr.out" && ok "kliknięcie w okno blokuje wskaźnik" || bad "brak locked: $(vssh 'tail -3 /tmp/ptr.out' | tr '\n' ' ')"
    local mark; mark="$(vssh "wc -l < /tmp/ptr.out")"      # gra pisze do pliku sama – znacznika nie dopiszemy
    for _ in $(seq 20); do rel 10 5; done; sleep 1
    local after; after="$(vssh "tail -n +$(( mark + 1 )) /tmp/ptr.out")"
    local n; n="$(grep -c '^rel ' <<< "$after")"
    [ "$n" -gt 5 ] && ok "ruch myszy dociera do gry jako ruch względny ($n zdarzeń)" || bad "ruch względny: $n zdarzeń"
    { [ "$n" -gt 0 ] && ! grep -q '^motion' <<< "$after"; } && ok "przy blokadzie gra nie dostaje zwykłego ruchu (kursor stoi)" \
        || bad "przy blokadzie gra dostała zwykły ruch (albo żadnego)"
    awk '/^rel /{x+=$4; y+=$5} END{exit !(x>150 && y>70)}' <<< "$after" && ok "ruch bez przyspieszenia zgodny z myszą (200, 100)" \
        || bad "suma ruchu surowego: $(awk '/^rel /{x+=$4; y+=$5} END{print x, y}' <<< "$after")"
    shot "$out/1-zablokowany.png"
    hmp "sendkey meta_l"; sleep 1.5
    vssh "grep -qx unlocked /tmp/ptr.out" && ok "Super (ekran Start) zdejmuje blokadę" || bad "brak unlocked po Super"
    shot "$out/2-start.png"
    vssh "pkill -f kafel-pointer-test"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel"; sleep 3
    echo "zrzuty: $out/"
    return $fail
}

# Rysik w sesji KMS: wirtualny rysik (tools/uinput-pen.c, uinput) -> libinput -> KmsInput -> zwp_tablet_v2 w programie
# testowym (tools/tablet-test.c). Nad oknem programu rysik idzie jako rysik (bez wl_pointer), nad powłoką – jak mysz.
# Kursor zmiany rozmiaru po dotyku: stuknięcie palcem w krawędź okna (uchwyt zmiany rozmiaru) nie może zostawić
# kursora strzałek – po ruchu myszy nad oknem i pulpitem kursor powłoki ma być zwykły (stan z KAFEL_WM_STATE).
# Czas wyświetlenia klatek (wp_presentation) w sesji KMS: program rysuje co klatkę i prosi o czas każdej
# (tools/presentation-test.c); Kafel podaje czas i numer vblank z page flip karty (integracja kafel_kms).
presentation() {
    setup; start; push
    vssh "cat > /opt/kafel/kafel-presentation-test && chmod +x /opt/kafel/kafel-presentation-test" < build-host/kafel-presentation-test
    session
    local out="$V/presentation"; mkdir -p "$out"
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    key esc; sleep 1
    vssh 'K=$(pgrep -x kafel); eval $(tr "\0" "\n" < /proc/$K/environ | grep -E "^XDG_RUNTIME_DIR=" | sed "s/^/export /")
          export WAYLAND_DISPLAY=$(grep -o "gniazdo Wayland kafel-[0-9]*" ~/.local/state/kafel/session.log | tail -1 | cut -d" " -f3)
          timeout 40 /opt/kafel/kafel-presentation-test Wideo 120 > /tmp/pres.out 2>&1' 
    local r; r="$(vssh 'cat /tmp/pres.out')"
    echo "$r" > "$out/zdarzenia.txt"
    grep -qx "clock 1" <<< "$r" && ok "zegar CLOCK_MONOTONIC" || bad "zegar: $(grep '^clock' <<< "$r")"
    grep -q '^summary' <<< "$r" && ok "$(grep '^summary' <<< "$r")" || bad "program nie skończył: $(tail -2 <<< "$r" | tr '\n' ' ')"
    grep -qx discarded <<< "$r" && ok "treść zastąpiona przed wyświetleniem: discarded" || bad "brak discarded"
    local n; n=$(grep -c '^presented' <<< "$r")
    [ "$n" -ge 110 ] && ok "czasy wyświetlenia dla $n klatek" || bad "tylko $n klatek z czasem"
    awk '/^presented/{ if ($6 != 7) bad++ } END{ exit bad > 0 }' <<< "$r" && ok "flagi vsync | hw_clock | hw_completion (czas z page flip karty)" \
        || bad "flagi: $(grep '^presented' <<< "$r" | awk '{print $6}' | sort | uniq -c | tr '\n' ' ')"
    awk '/^presented/{ t = $2 * 1e9 + $3; if (n && (t <= pt || $5 <= ps)) bad++; pt = t; ps = $5; n++ } END{ exit bad > 0 }' <<< "$r" \
        && ok "czas i numer vblank rosną z klatki na klatkę" || bad "czasy nie rosną"
    # czas zgodny z numerem vblank: odstęp między klatkami = krok numeru × okres odświeżania (dla każdej pary klatek)
    awk '/^presented/{ t = $2 * 1e9 + $3; if (n) { d = t - pt; e = ($5 - ps) * $4; if (d < e * 0.9 || d > e * 1.1) bad++ } pt = t; ps = $5; n++ }
         END{ exit bad > 0 }' <<< "$r" && ok "odstęp czasu = krok numeru vblank × okres odświeżania (czas z karty)" \
        || bad "czas niezgodny z numerem vblank"
    ok "tempo w tej maszynie: $(awk '/^presented/{ t = $2 * 1e9 + $3; if (!n) f = t; l = t; n++ } END{ printf "%.1f", (n - 1) * 1e9 / (l - f) }' <<< "$r") kl./s przy $(awk '/^presented/{ r = $4 } END{ printf "%.1f", 1e9 / r }' <<< "$r") Hz"
    # klatki wysłane naprzód (wp_fifo_v1, wp_commit_timing_v1): po jednej na vblank, nie przed czasem
    vssh "cat > /opt/kafel/kafel-fifo-test && chmod +x /opt/kafel/kafel-fifo-test" < build-host/kafel-fifo-test
    vssh 'K=$(pgrep -x kafel); eval $(tr "\0" "\n" < /proc/$K/environ | grep -E "^XDG_RUNTIME_DIR=" | sed "s/^/export /")
          export WAYLAND_DISPLAY=$(grep -o "gniazdo Wayland kafel-[0-9]*" ~/.local/state/kafel/session.log | tail -1 | cut -d" " -f3)
          timeout 40 /opt/kafel/kafel-fifo-test Klatki > /tmp/fifo.out 2>&1'
    r="$(vssh 'cat /tmp/fifo.out')"; echo "$r" > "$out/fifo.txt"
    local v; v() { grep "^$1 " <<< "$r" | grep -o " $2=[^ ]*" | cut -d= -f2; }
    [ "$(v fifo shown)/$(v fifo dropped)/$(v fifo order)/$(v fifo same)" = 30/0/1/0 ] && ok "wp_fifo: 30 klatek naraz pokazanych po kolei, każda osobno" \
        || bad "wp_fifo: $(grep '^fifo' <<< "$r")"
    awk "BEGIN{ exit !($(v fifo seq || echo 0)+0 >= 29) }" && ok "…najwyżej jedna na vblank (29 przejść w $(v fifo seq) vblankach)" || bad "…vblanki: $(v fifo seq)"
    awk "BEGIN{ exit !($(v timing late_ms)+0 >= -1 && $(v timing late_ms)+0 < 60 && $(v timing next_ms)+0 > 0) }" \
        && ok "wp_commit_timing: $(v timing late_ms) ms po podanym czasie, następna po niej" || bad "wp_commit_timing: $(grep '^timing' <<< "$r")"
    [ "$(v empty all)" = 1 ] && [ "$(v hidden released)" -ge 3 ] && ok "pusty commit i niewidoczna powierzchnia nie zatrzymują programu" \
        || bad "postęp: $(grep -E '^(empty|hidden)' <<< "$r" | tr '\n' ' ')"
    sleep 1
    vssh 'pgrep -x kafel >/dev/null' && ok "Kafel działa" || bad "Kafel padł"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel"; sleep 3
    return $fail
}

cursor() {
    setup; start; push
    vssh "cat > /opt/kafel/kafel-tablet-test && chmod +x /opt/kafel/kafel-tablet-test" < build-host/kafel-tablet-test
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null"
    session
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    cur() { vssh "grep -o '\"cursor\":-\\?[0-9]\\+' /tmp/kafel-wm.json | head -1 | cut -d: -f2"; }
    mt() { qmp "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[$1]}}" >/dev/null; }
    tap() {   # $1 $2 – punkt na ekranie
        local x=$(( $1 * 32767 / W )) y=$(( $2 * 32767 / H ))
        mt "{\"type\":\"mtt\",\"data\":{\"type\":\"begin\",\"slot\":0,\"tracking-id\":1,\"axis\":\"x\",\"value\":$x}},{\"type\":\"mtt\",\"data\":{\"type\":\"data\",\"slot\":0,\"tracking-id\":1,\"axis\":\"x\",\"value\":$x}},{\"type\":\"mtt\",\"data\":{\"type\":\"data\",\"slot\":0,\"tracking-id\":1,\"axis\":\"y\",\"value\":$y}},{\"type\":\"btn\",\"data\":{\"down\":true,\"button\":\"touch\"}}"
        sleep 0.15
        mt "{\"type\":\"mtt\",\"data\":{\"type\":\"end\",\"slot\":0,\"tracking-id\":-1,\"axis\":\"x\",\"value\":$x}},{\"type\":\"btn\",\"data\":{\"down\":false,\"button\":\"touch\"}}"
        sleep 0.4
    }
    mouse() { qmp "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[$(abs "$1" "$2")]}}" >/dev/null; sleep 0.1; }
    key esc; sleep 1
    vssh 'K=$(pgrep -x kafel); eval $(tr "\0" "\n" < /proc/$K/environ | grep -E "^XDG_RUNTIME_DIR=" | sed "s/^/export /")
          export WAYLAND_DISPLAY=$(grep -o "gniazdo Wayland kafel-[0-9]*" ~/.local/state/kafel/session.log | tail -1 | cut -d" " -f3)
          nohup /opt/kafel/kafel-tablet-test Okno 120 mouse > /tmp/tab.out 2>&1 &'
    sleep 3
    local f; f="$(vssh "grep -o '\"frame\":{[^}]*}' /tmp/kafel-wm.json | head -1")"
    local fx fy fh; fx=$(grep -o '"x":-\?[0-9]*' <<< "$f" | cut -d: -f2); fy=$(grep -o '"y":-\?[0-9]*' <<< "$f" | cut -d: -f2)
    fh=$(grep -o '"h":[0-9]*' <<< "$f" | cut -d: -f2)
    [ -n "$fx" ] && ok "okno: $f" || { bad "brak okna w stanie powłoki"; return 1; }
    local ex=$(( fx - 2 )) ey=$(( fy + fh / 2 ))
    mouse 100 100; mouse 101 101
    [ "$(cur)" = "-1" ] && ok "na początku zwykły kursor" || bad "na początku kursor $(cur)"
    tap "$ex" "$ey"
    echo "      po stuknięciu w krawędź: kursor $(cur)"
    mouse $(( fx + 100 )) $(( fy + 100 )); mouse $(( fx + 120 )) $(( fy + 110 )); sleep 0.3
    [ "$(cur)" = "-1" ] && ok "po dotyku krawędzi i ruchu myszy nad oknem – zwykły kursor" || bad "po dotyku krawędzi kursor powłoki $(cur) nad oknem"
    mouse 200 150; mouse 210 160; sleep 0.3
    [ "$(cur)" = "-1" ] && ok "…i nad pulpitem" || bad "nad pulpitem kursor $(cur)"
    # zwykła mysz nad krawędzią: kursor strzałek jest, po zjechaniu znika
    mouse $(( ex + 1 )) "$ey"; mouse "$ex" "$ey"; sleep 0.3
    [ "$(cur)" != "-1" ] && ok "mysz nad krawędzią: kursor zmiany rozmiaru ($(cur))" || bad "mysz nad krawędzią: brak kursora zmiany rozmiaru"
    mouse 200 150; mouse 210 160; sleep 0.3
    [ "$(cur)" = "-1" ] && ok "mysz z krawędzi na pulpit: zwykły kursor" || bad "mysz z krawędzi: kursor $(cur)"
    # kursor faktycznie ustawiony na ekranie (sprzętowy kursor eglfs), nie tylko stan powłoki
    appl() { vssh "grep -o '\"applied\":-\\?[0-9]*' /tmp/kafel-wm.json | head -1 | cut -d: -f2"; }
    mouse $(( ex + 1 )) "$ey"; mouse "$ex" "$ey"; sleep 0.3
    [ "$(appl)" = "$(cur)" ] && ok "na ekranie kursor zmiany rozmiaru ($(appl))" || bad "na ekranie kursor $(appl), stan $(cur)"
    mouse 200 150; mouse 210 160; sleep 0.3
    case "$(appl)" in -1|0) ok "na ekranie zwykły kursor po zejściu z krawędzi" ;; *) bad "na ekranie zostaje kursor $(appl)" ;; esac
    vssh "pkill -f kafel-tablet-test"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 3; sudo rm -f /etc/profile.d/00-kafel-test.sh" 2>/dev/null
    return $fail
}

tablet() {
    setup; start; push
    vssh "cat > /opt/kafel/kafel-tablet-test && chmod +x /opt/kafel/kafel-tablet-test" < build-host/kafel-tablet-test
    vssh "cat > /opt/kafel/kafel-uinput-pen && chmod +x /opt/kafel/kafel-uinput-pen" < build-host/kafel-uinput-pen
    session
    local out="$V/tablet"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    key esc; sleep 1           # ekran Start po zalogowaniu
    vssh 'K=$(pgrep -x kafel); eval $(tr "\0" "\n" < /proc/$K/environ | grep -E "^XDG_RUNTIME_DIR=" | sed "s/^/export /")
          export WAYLAND_DISPLAY=$(grep -o "gniazdo Wayland kafel-[0-9]*" ~/.local/state/kafel/session.log | tail -1 | cut -d" " -f3)
          nohup /opt/kafel/kafel-tablet-test Rysunek 120 > /tmp/tab.out 2>&1 &'
    sleep 3
    vssh "grep -qx ready /tmp/tab.out" && ok "program widzi zwp_tablet_manager_v2" || bad "program: $(vssh 'cat /tmp/tab.out' | head -3 | tr '\n' ' ')"
    local mark; mark="$(vssh "wc -l < /tmp/tab.out")"
    # okno 400×300 na środku ekranu; pasek zadań na dole (powłoka)
    vssh "sudo /opt/kafel/kafel-uinput-pen" > /dev/null <<'PEN'
in 0.5 0.5
move 0.51 0.5
move 0.52 0.51 0 10 -5
sleep 200
down 0.6
move 0.53 0.52 0.8 20 10
move 0.54 0.53 0.8 20 10
up
button 1
button 0
sleep 300
move 0.5 0.995
sleep 300
move 0.5 0.5
sleep 300
out
PEN
    sleep 1
    local after; after="$(vssh "tail -n +$(( mark + 1 )) /tmp/tab.out")"
    echo "$after" > "$out/zdarzenia.txt"
    grep -qx "tablet Kafel Test Pen" <<< "$after" && ok "nowy tablet ogłoszony programowi (tablet_added, name)" || bad "brak tabletu"
    { grep -qx "tool 140" <<< "$after" && grep -qx "cap 2" <<< "$after" && grep -qx "cap 1" <<< "$after"; } \
        && ok "narzędzie: rysik z naciskiem i nachyleniem" || bad "opis narzędzia: $(grep -E '^(tool|cap)' <<< "$after" | tr '\n' ' ')"
    grep -qx "prox_in" <<< "$after" && ok "rysik nad oknem: proximity_in" || bad "brak proximity_in"
    grep -q "^motion " <<< "$after" && ok "ruch rysika w układzie okna ($(grep -m1 '^motion ' <<< "$after"))" || bad "brak ruchu rysika"
    awk '/^pressure /{ if ($2 > 30000) f=1 } END{exit !f}' <<< "$after" && ok "nacisk dociera ($(grep '^pressure ' <<< "$after" | sort -t' ' -k2 -n | tail -1))" || bad "brak nacisku"
    grep -q "^tilt [1-9]" <<< "$after" && ok "nachylenie ($(grep '^tilt [1-9]' <<< "$after" | tail -1))" || bad "brak nachylenia: $(grep '^tilt' <<< "$after" | tr '\n' ' ')"
    { grep -qx down <<< "$after" && grep -qx up <<< "$after"; } && ok "dociśnięcie i podniesienie (down/up)" || bad "brak down/up"
    { grep -qx "button 331 1" <<< "$after" && grep -qx "button 331 0" <<< "$after"; } && ok "przycisk rysika (BTN_STYLUS)" || bad "brak przycisku rysika"
    [ "$(grep -cx prox_out <<< "$after")" -ge 2 ] && [ "$(grep -cx prox_in <<< "$after")" -ge 2 ] \
        && ok "nad paskiem zadań rysik wychodzi z okna, wraca nad okno (proximity_out/in)" || bad "proximity: $(grep -cx prox_in <<< "$after") in, $(grep -cx prox_out <<< "$after") out"
    grep -q "^pointer_\(button\|motion\)" <<< "$after" && bad "program dostał też zdarzenia wl_pointer: $(grep -m3 '^pointer_' <<< "$after" | tr '\n' ' ')" \
        || ok "bez podwójnego wejścia: rysik nie przychodzi jako wl_pointer"
    grep -qx frame <<< "$after" && ok "ramki (frame)" || bad "brak frame"
    shot "$out/1-po-rysiku.png"
    # program bez rysika (nie prosi o zwp_tablet_seat_v2): rysik przychodzi jako mysz – jak dotąd
    vssh "pkill -f kafel-tablet-test"; sleep 1
    vssh 'K=$(pgrep -x kafel); eval $(tr "\0" "\n" < /proc/$K/environ | grep -E "^XDG_RUNTIME_DIR=" | sed "s/^/export /")
          export WAYLAND_DISPLAY=$(grep -o "gniazdo Wayland kafel-[0-9]*" ~/.local/state/kafel/session.log | tail -1 | cut -d" " -f3)
          nohup /opt/kafel/kafel-tablet-test Mysz 120 mouse > /tmp/tab.out 2>&1 &'
    sleep 3
    vssh "sudo /opt/kafel/kafel-uinput-pen" > /dev/null <<'PEN'
in 0.5 0.5
move 0.51 0.5
down 0.6
move 0.52 0.51 0.8
up
out
PEN
    sleep 1
    after="$(vssh "cat /tmp/tab.out")"
    echo "$after" > "$out/zdarzenia-mysz.txt"
    { grep -q "^pointer_motion" <<< "$after" && grep -qx "pointer_button 272 1" <<< "$after" && grep -qx "pointer_button 272 0" <<< "$after"; } \
        && ok "program bez rysika: rysik jako mysz (ruch, lewy przycisk)" || bad "program bez rysika: $(grep -v '^ready' <<< "$after" | head -5 | tr '\n' ' ')"
    grep -q "^prox_in\|^tablet " <<< "$after" && bad "program bez rysika dostał zdarzenia rysika" || ok "program bez rysika nie dostaje zdarzeń rysika"
    # rysik nad powłoką działa jak mysz: stuknięcie w przycisk Start otwiera ekran Start
    vssh "sudo /opt/kafel/kafel-uinput-pen" > /dev/null <<'PEN'
in 0.02 0.985
move 0.021 0.985
down 0.5
up
out
PEN
    sleep 1.5; shot "$out/2-start-rysikiem.png"
    vssh 'pgrep -x kafel >/dev/null' && ok "Kafel działa" || bad "Kafel padł"
    vssh "pkill -f kafel-tablet-test"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel"; sleep 3
    echo "zdarzenia i zrzuty: $out/"
    return $fail
}

portal_packages() {   # portal, PipeWire i GStreamer w maszynie, pliki portalu Kafla
    vssh "rpm -q xdg-desktop-portal pipewire-gstreamer python3-gobject wireplumber >/dev/null" || vssh "sudo dnf -y -q install \
        xdg-desktop-portal xdg-desktop-portal-gtk pipewire wireplumber python3-gobject \
        pipewire-gstreamer gstreamer1-plugins-base gstreamer1-plugins-good >/dev/null"
    vssh "sudo dnf -y -q remove xdg-desktop-portal-wlr >/dev/null 2>&1; true"     # Kafel go nie potrzebuje
    vssh "sudo mkdir -p /usr/local/share/xdg-desktop-portal && sudo tee /usr/local/share/xdg-desktop-portal/kafel-portals.conf >/dev/null" < data/kafel-portals.conf
    vssh "sudo tee /usr/share/xdg-desktop-portal/portals/kafel.portal >/dev/null" < data/kafel.portal
    vssh "cat > /tmp/sc.py" < tests/screencast-client.py
}

terminal() {   # kafel-terminal z ../Kafel-Pliki: prawdziwa klawiatura, vim, mysz, schowek, skala 150%
    setup; start; push
    local bin=../Kafel-Pliki/build-host/kafel-terminal
    [ -x $bin ] || { echo "brak $bin – najpierw scripts/build.sh w Kafel-Pliki"; exit 1; }
    vssh "rpm -q vim-enhanced htop mc >/dev/null || sudo dnf -y -q install --setopt=install_weak_deps=False vim-enhanced htop mc >/dev/null"
    vssh "pkill -x kafel-terminal; rm -f /opt/kafel/kafel-terminal; cat > /opt/kafel/kafel-terminal && chmod +x /opt/kafel/kafel-terminal" < $bin
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null; rm -f /tmp/t-*"
    session
    local out="$V/terminal" fail=0; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-20}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; shot "$out/blad-$SECONDS.png"; }
    key esc; key meta_l-r; sleep 0.8; typetext /opt/kafel/kafel-terminal; key ret
    is "terminal działa" "pgrep -x kafel-terminal && pgrep -P \$(pgrep -xo kafel-terminal) bash" 30; sleep 1; key meta_l-up; sleep 1.2
    typetext "tty > /tmp/t-a"; key ret; is "pisanie klawiaturą trafia do powłoki" "grep -q /dev/pts /tmp/t-a"
    typetext "stty size > /tmp/t-b"; key ret; is "powłoka zna wielkość okna" "awk '{exit !(\$1 > 20 && \$2 > 80)}' /tmp/t-b"
    typetext "ls --color /etc"; key ret; sleep 0.7; shot "$out/1-ls.png"
    typetext "vim /tmp/t-c"; key ret; is "vim" "pgrep -x vim"; sleep 0.5; typetext i; typetext "pierwszy"; key ret; typetext "drugi"; key up; key home; typetext "x"; sleep 0.3; shot "$out/2-vim.png"
    key esc; sleep 0.3; typetext ":wq"; key ret; is "strzałki, Home i Esc w vimie" "printf 'xpierwszy\ndrugi\n' | cmp - /tmp/t-c"
    typetext htop; key ret; is "htop" "pgrep -x htop"; sleep 1.5; shot "$out/3-htop.png"; key f10; is "F10 kończy htop" "! pgrep -x htop"
    typetext mc; key ret; is "mc" "pgrep -x mc"; sleep 1; shot "$out/4-mc.png"; key f10; sleep 0.5; key ret; is "F10 kończy mc" "! pgrep -x mc"
    typetext "sleep 99"; key ret; is "program na pierwszym planie" "pgrep -x sleep"; key ctrl-c; is "Ctrl+C przerywa" "! pgrep -x sleep"
    key ctrl-shift-t; sleep 1; typetext "tty > /tmp/t-d"; key ret; is "druga karta to osobny terminal" "test -s /tmp/t-d && ! cmp -s /tmp/t-a /tmp/t-d"
    typetext exit; key ret; sleep 0.7; typetext "tty > /tmp/t-e"; key ret; is "po exit wraca pierwsza" "cmp /tmp/t-a /tmp/t-e"
    # skala na żywo: litery ostre, wielkość dla programów zmieniona
    vssh "python3 -c \"import json,os; p=os.path.expanduser('~/.config/kafel/system.json'); d=json.load(open(p)) if os.path.exists(p) else {}; d.setdefault('display',{})['scale']=1.5; json.dump(d,open(p+'.t','w')); os.replace(p+'.t',p)\""
    sleep 2.5; typetext "clear"; key ret; typetext "stty size > /tmp/t-f"; key ret; is "skala 150%: mniej kolumn" "awk 'NR==FNR {c=\$2; next} {exit !(\$2 < c)}' /tmp/t-b /tmp/t-f"; typetext "ls --color /etc"; key ret; sleep 0.7; shot "$out/5-skala.png"
    typetext "seq 3000000"; key ret; sleep 1; key ctrl-c; typetext "echo a > /tmp/t-g"; key ret; is "Ctrl+C działa też przy powodzi tekstu" "test -s /tmp/t-g" 12
    typetext exit; key ret; is "exit zamyka okno" "! pgrep -x kafel-terminal"
    vssh "grep -i 'kafel-terminal.*error\|protocol error' ~/.local/state/kafel/session.log" && bad "błędy w dzienniku" || ok "dziennik czysty"
    vssh "sudo rm -f /etc/profile.d/00-kafel-test.sh"
    echo "zrzuty: $out/"
    return $fail
}

screencast() {
    setup; start; portal_packages
    push; session
    local out="$V/screencast"; mkdir -p "$out"; rm -f "$out"/*.png
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    vssh 'systemctl --user is-active graphical-session.target' | grep -qx active && ok "graphical-session.target aktywny (portale mogą wystartować)" || bad "graphical-session.target nieaktywny"
    # klient jak OBS; Start czeka na wybór w oknie Kafla
    vssh 'rm -f /tmp/sc.node /tmp/frame.png; K=$(pgrep -x kafel); eval $(tr "\0" "\n" < /proc/$K/environ | grep -E "^(DBUS_SESSION_BUS_ADDRESS|XDG_RUNTIME_DIR|WAYLAND_DISPLAY|XDG_CURRENT_DESKTOP)=" | sed "s/^/export /")
          nohup python3 /tmp/sc.py 40 40 > /tmp/sc.out 2>&1 &'
    sleep 4; shot "$out/1-wybor.png"
    click 413 466; sleep 2      # „Udostępnij” (domyślnie zaznaczony „Cały ekran”)
    vssh 'K=$(pgrep -x kafel); eval $(tr "\0" "\n" < /proc/$K/environ | grep -E "^(XDG_RUNTIME_DIR)=" | sed "s/^/export /")
          for i in $(seq 30); do [ -s /tmp/sc.node ] && break; sleep 0.5; done
          nohup timeout 30 gst-launch-1.0 -q pipewiresrc path=$(cat /tmp/sc.node) num-buffers=3 ! videoconvert ! pngenc snapshot=true ! filesink location=/tmp/frame.png > /tmp/gst.out 2>&1 &'
    vssh "grep -q '^Start: odpowiedź 0' /tmp/sc.out" && ok "portal: CreateSession, SelectSources, wybór w Kaflu, Start → strumień PipeWire" || { bad "portal: $(vssh 'tail -3 /tmp/sc.out' | tr '\n' ' ')"; }
    sleep 6
    vssh "test -s /tmp/frame.png" && { vssh "cat /tmp/frame.png" > "$out/2-klatka.png"; ok "klatka ekranu Kafla odebrana ze strumienia ($out/2-klatka.png)"; } || bad "brak klatki ze strumienia"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel"; sleep 5
    [ "$(vssh 'systemctl --user is-active graphical-session.target xdg-desktop-portal' | tr '\n' ' ')" = "inactive inactive " ] \
        && ok "wylogowanie: graphical-session.target i portal zatrzymane" || bad "po wylogowaniu sesja graficzna dalej aktywna"
    return $fail
}

# Zdalne sterowanie: portal RemoteDesktop z prawdziwą zgodą w oknie, klawisze i mysz przez KmsInput, z obrazem i bez, blokada ekranu
remote() {
    setup; start; portal_packages; push
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null"
    vssh "cat > /tmp/zdalnie.py" < tests/remote-client.py
    session
    local out="$V/remote" fail=0; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-20}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; shot "$out/blad-$SECONDS.png"; }
    st() { echo "python3 -c \"import json; s=json.load(open('/tmp/kafel-wm.json')); assert $1\""; }
    spot() { vssh "python3 -c \"import json; r=json.load(open('/tmp/kafel-wm.json'))$1; print(int(r['x']+$2), int(r['y']+$3))\""; }
    vssh "cat > /tmp/polacz.sh" <<'SH'
pkill -f '^python3 /tmp/zdalnie'; sleep 0.5; rm -f /tmp/zdalnie.fifo /tmp/z.out; mkfifo /tmp/zdalnie.fifo
eval $(tr '\0' '\n' < /proc/$(pgrep -x kafel)/environ | grep -E '^(DBUS_SESSION_BUS_ADDRESS|XDG_RUNTIME_DIR|XDG_CURRENT_DESKTOP)=' | sed 's/^/export /')
nohup python3 /tmp/zdalnie.py "$@" > /tmp/z.out 2>&1 < /dev/null &
SH
    connect() { vssh "bash /tmp/polacz.sh $*"; }
    far() { vssh "timeout 5 tee /tmp/zdalnie.fifo >/dev/null" <<< "$1"; }
    done_() { is "zdalnie: $1" "grep -qxF 'zrobione: $1' /tmp/z.out" 30; }
    key esc; sleep 0.5
    connect; is "pytanie o sterowanie" "$(st "s['share']['open'] and s['share']['control']")" 40; sleep 0.5; shot "$out/1-pytanie.png"
    [ $fail = 0 ] || { vssh 'tail -5 /tmp/z.out'; return 1; }
    click $(spot "['share']['remember']" 20 10); sleep 0.3
    click $(spot "['share']['rect']" 60 "r['h']-45"); is "zgoda dana kliknięciem" "grep -q '^start: 0' /tmp/z.out"
    vssh "grep -q restore_token /tmp/z.out && grep -q remoteControl ~/.config/kafel/system.json" && ok "zapamiętana zgoda" || bad "zgoda niezapamiętana: $(vssh 'head -c 300 /tmp/z.out')"
    far "klawisz Super+r"; is "Super+R z daleka otwiera „Uruchom”" "$(st "s['runDialog']")"
    far "tekst touch /tmp/zażółć_🙂A1"; done_ "tekst touch /tmp/zażółć_🙂A1"; shot "$out/2-tekst.png"
    far "klawisz Return"; is "tekst z polskimi znakami, Shiftem i Enterem" "test -e /tmp/zażółć_🙂A1"
    far "ruch -3000 -3000"; far "ruch 200 100"; done_ "ruch 200 100"; is "wskaźnik zdalnego sterowania" "$(st "len(s['controllers']) == 1")"; shot "$out/3-wskaznik.png"
    key meta_l-l; is "ekran zablokowany" "$(st "s['locked']")"
    far "tekst zdalne"; done_ "tekst zdalne"; sleep 0.5; shot "$out/4-blokada.png"
    vssh "$(st "s.get('lockTyped', 0) == 0")" && ok "na ekranie blokady zdalna klawiatura milczy" || bad "zdalny tekst trafił do pola hasła"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel"; sleep 3; session
    # z obrazem: mysz według położenia na strumieniu
    key esc; sleep 0.5
    connect ekran; is "pytanie z wyborem ekranu" "$(st "s['share']['open'] and s['share']['control']")" 40; sleep 0.5; shot "$out/5-ekran.png"
    click $(spot "['share']['rect']" 60 "r['h']-45"); is "obraz i sterowanie w jednej sesji" "grep -q \"^start: 0.*devices': 3.*streams\" /tmp/z.out || grep -q \"^start: 0.*streams.*devices': 3\" /tmp/z.out"
    far "klik 24 780"; is "kliknięcie w miejsce na obrazie otwiera Start" "$(st "s['start']")"; shot "$out/6-start.png"
    far "koniec"; is "rozłączenie gasi wskaźnik" "$(st "s['controllers'] == []")"
    vssh "grep -E 'TypeError|ReferenceError' ~/.local/state/kafel/session.log" && bad "błędy QML" || ok "brak błędów QML"
    echo "zrzuty: $out"
    return $fail
}

# Prawdziwy KDE Connect: „telefon” (drugi egzemplarz w osobnej sieci) steruje myszą i pisze przez ConnectToEIS
kdeconnect() {
    setup; start; portal_packages; push
    vssh "rpm -q kde-connect >/dev/null" || vssh "sudo dnf -y -q install --setopt=install_weak_deps=False kde-connect kdeconnectd >/dev/null"
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null"
    vssh "cat > /tmp/telefon.sh" < tests/kdeconnect-phone.sh
    # bez autostartu: w tej próbie uruchamia go telefon.sh, a innym próbom w tej maszynie przeszkadzałby powiadomieniami
    vssh "mkdir -p ~/.config/autostart; printf '[Desktop Entry]\nType=Application\nName=KDE Connect\nHidden=true\n' > ~/.config/autostart/org.kde.kdeconnect.daemon.desktop"
    session
    local out="$V/kdeconnect" fail=0; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-20}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; shot "$out/blad-$SECONDS.png"; }
    st() { echo "python3 -c \"import json; s=json.load(open('/tmp/kafel-wm.json')); assert $1\""; }
    spot() { vssh "python3 -c \"import json; r=json.load(open('/tmp/kafel-wm.json'))$1; print(int(r['x']+$2), int(r['y']+$3))\""; }
    phone() { vssh "bash /tmp/telefon.sh wyslij '$1' >/dev/null"; sleep 0.15; }
    key esc; sleep 0.5
    [ "$(vssh 'bash /tmp/telefon.sh start 2>/dev/null' | tail -n 1)" = sparowane ] && ok "telefon sparowany" || { bad "parowanie"; return 1; }
    phone '{"dx": <5.0>, "dy": <5.0>}'; is "pierwszy ruch: pytanie o zgodę" "$(st "s['share']['open'] and s['share']['control']")"; sleep 0.5; shot "$out/1-pytanie.png"
    vssh "$(st "s['share']['text'].startswith('„KDE Connect”')")" && ok "nazwa programu w pytaniu" || bad "nazwa programu w pytaniu"
    click $(spot "['share']['remember']" 20 10); sleep 0.3; click $(spot "['share']['rect']" 60 "r['h']-45")
    is "zgoda zapamiętana" "grep -q remoteControl ~/.config/kafel/system.json && grep -q 'RestoreToken=.' ~/.local/state/kdeconnect.daemonstaterc"; sleep 0.5
    phone '{"key": <"r">, "super": <true>}'; is "Super+R z telefonu" "$(st "s['runDialog']")"
    phone '{"key": <"touch /tmp/żółw_1">}'; sleep 0.6; shot "$out/2-tekst.png"; phone '{"specialKey": <12>}'; is "tekst i Enter z telefonu" "test -e /tmp/żółw_1"
    phone '{"dx": <-3000.0>, "dy": <3000.0>}'; phone '{"dx": <24.0>, "dy": <-20.0>}'; phone '{"singleclick": <true>}'; is "ruch i kliknięcie otwierają Start" "$(st "s['start']")"
    phone '{"specialKey": <11>}'; key esc; sleep 0.5
    vssh "bash /tmp/telefon.sh od-nowa" >/dev/null && ok "KDE Connect uruchomiony ponownie" || bad "KDE Connect po ponownym uruchomieniu"
    phone '{"dx": <1.0>, "dy": <0.0>}'; sleep 2; phone '{"key": <"r">, "super": <true>}'
    is "po ponownym uruchomieniu steruje bez pytania" "$(st "s['runDialog'] and not s['share']['open']")"; shot "$out/3-bez-pytania.png"
    vssh "bash /tmp/telefon.sh stop"
    vssh "grep -E 'TypeError|ReferenceError|połączenie EI' ~/.local/state/kafel/session.log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    echo "zrzuty: $out"
    return $fail
}

# Wspólna mysz i klawiatura: prawdziwy Input Leap, portal InputCapture, prawdziwe urządzenia (libinput) i Xvfb jako drugi komputer
capture() {   # $1 = deskflow: Deskflow zamiast Input Leap (nowsza wersja portalu, zapamiętana zgoda)
    local program="${1:-}"
    setup; start; portal_packages; push
    vssh "rpm -q input-leap $program xdotool xterm xorg-x11-server-Xvfb >/dev/null" || vssh "sudo dnf -y -q install --setopt=install_weak_deps=False input-leap $program xdotool xterm xorg-x11-server-Xvfb >/dev/null"
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null"
    vssh "cat > /tmp/drugi.sh; chmod +x /tmp/drugi.sh" < tests/second-computer.sh
    session
    local out="$V/capture" fail=0; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-20}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; shot "$out/blad-$SECONDS.png"; }
    st() { echo "python3 -c \"import json; s=json.load(open('/tmp/kafel-wm.json')); assert $1\""; }
    spot() { vssh "python3 -c \"import json; r=json.load(open('/tmp/kafel-wm.json'))$1; print(int(r['x']+$2), int(r['y']+$3))\""; }
    # ruch względny myszy virtio, jak w pointer()
    rel() { local i; for i in $(seq "${3:-1}"); do qmp "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[{\"type\":\"rel\",\"data\":{\"axis\":\"x\",\"value\":$1}},{\"type\":\"rel\",\"data\":{\"axis\":\"y\",\"value\":$2}}]}}" >/dev/null; sleep 0.02; done; }
    btn() { qmp "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[{\"type\":\"btn\",\"data\":{\"down\":$1,\"button\":\"left\"}}]}}" >/dev/null; sleep 0.1; }
    local gone="$(st "s['capture']['active']")" home="$(st "not s['capture']['active']")"
    key esc; sleep 0.5
    vssh "/tmp/drugi.sh start $program"; is "pytanie o wspólną mysz i klawiaturę" "$(st "s['share']['open'] and 'krawędź' in s['share']['text']")" 40; sleep 0.5; shot "$out/1-pytanie.png"
    [ $fail = 0 ] || { vssh 'tail -n 15 /tmp/drugi/serwer.log'; return 1; }
    # Deskflow bez portalowego schowka pyta za pierwszym razem dwa razy
    local n; for n in 1 2; do
        [ -z "$program" ] || { click $(spot "['share']['remember']" 20 10); sleep 0.3; }
        click $(spot "['share']['rect']" 60 "r['h']-45"); sleep 2
        vssh "$(st "s['share']['open']")" 2>/dev/null || break
    done
    is "program ma zgodę i bariery" "$(st "len(s['capture']['programs']) == 1")" 40
    is "drugi komputer połączony" "grep -q 'connected to server' /tmp/drugi/klient.log" 40
    click 640 400; rel -40 0 3; rel 0 10 2; vssh "$home" && ok "zwykły ruch zostaje tutaj" || bad "zwykły ruch oddał mysz"
    # z wciśniętym przyciskiem (przeciąganie) krawędź nie oddaje myszy
    btn true; rel 60 0 25; vssh "$home" && ok "przeciąganie do krawędzi zostaje tutaj" || bad "przeciąganie oddało mysz"; btn false; rel -60 0 3
    rel 60 0 25; is "prawa krawędź oddaje mysz" "$gone"; sleep 0.5; shot "$out/2-oddana.png"
    rel 20 10 10; sleep 0.5; local at; at="$(vssh '/tmp/drugi.sh wskaznik')"; [[ "$at" =~ x:([0-9]+)\ y:([0-9]+) ]] && [ "${BASH_REMATCH[1]}" -gt 100 ] && [ "${BASH_REMATCH[2]}" -gt 50 ] && ok "wskaźnik chodzi po drugim komputerze ($at)" || bad "wskaźnik na drugim komputerze: $at"
    btn true; btn false; typetext "Kafel dwa.3"; key ret; is "klawiatura pisze na drugim komputerze" "grep -qx 'Kafel dwa.3' /tmp/drugi/tekst"
    [ -n "$program" ] || qmp '{"execute":"input-send-event","arguments":{"events":[{"type":"btn","data":{"down":true,"button":"wheel-down"}}]}}' >/dev/null
    [ -n "$program" ] || is "kółko dochodzi do programu" "grep -qi 'scroll' /tmp/drugi/serwer.log" 6
    key meta_l-r; sleep 0.6; vssh "$(st "not s['runDialog']")" && ok "skróty Kafla też idą na drugi komputer" || bad "Super+R zadziałał tutaj"
    rel -60 0 40; is "powrót przez lewą krawędź" "$home"; key meta_l-r; is "klawiatura znowu tutaj" "$(st "s['runDialog']")"; key esc
    rel 60 0 40; is "drugi raz na drugi komputer" "$gone"; key meta_l-esc; is "Super+Esc odbiera mysz i klawiaturę" "$home"
    key meta_l-r; is "po Super+Esc żaden klawisz nie utknął" "$(st "s['runDialog']")"; key esc; sleep 0.3
    if [ -n "$program" ]; then
        vssh "pkill -x deskflow-core"; is "zamknięty program nie trzyma barier" "$(st "s['capture']['programs'] == []")"; vssh "/tmp/drugi.sh serwer $program"
        is "uruchomiony ponownie nie pyta" "$(st "len(s['capture']['programs']) == 1 and not s['share']['open']")" 40
        is "drugi komputer połączony ponownie" "ss -tn | grep -q 'ESTAB.*:24800'" 40; sleep 1
    fi
    rel 60 0 40; is "trzeci raz" "$gone"; vssh "sudo loginctl lock-sessions"; is "blokada ekranu odbiera mysz i klawiaturę" "$(st "s['locked'] and not s['capture']['active']")"
    rel -30 0 5; rel 60 0 40; vssh "$home" && ok "na ekranie blokady krawędź nic nie oddaje" || bad "krawędź działa na ekranie blokady"; shot "$out/3-blokada.png"
    vssh "/tmp/drugi.sh stop"; is "koniec programu zdejmuje bariery" "$(st "s['capture']['programs'] == []")"
    vssh "grep -E 'TypeError|ReferenceError|połączenie EI' ~/.local/state/kafel/session.log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    echo "zrzuty: $out"
    return $fail
}

# Zmiana rozdzielczości bez wylogowania (prawdziwy KMS na virtio-gpu): przez Ustawienia i przez D-Bus
resolution() {
    setup; start; push
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null"
    session
    local out="$V/resolution"; mkdir -p "$out"; rm -f "$out"/*; local fail=0 log='~/.local/state/kafel/session.log'
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-15}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; shot "$out/blad-$SECONDS.png"; }
    local call='XDG_RUNTIME_DIR=/run/user/$(id -u) DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/$(id -u)/bus gdbus call --session -d org.kafel.Shell -o /org/kafel/Output -m org.kafel.Output'
    hz() { vssh "$call.Describe" | grep -o "\"h\":$2,\"hz\":[0-9.]*,\"preferred\":[a-z]*,\"w\":$1}" | head -1 | grep -o '"hz":[0-9.]*' | cut -d: -f2; }
    crtc() { echo "sudo sh -c 'cat /sys/kernel/debug/dri/*/state' | grep -q 'crtc-pos=$1x$2+0+0'"; }
    area() { echo "python3 -c \"import json; s=json.load(open('/tmp/kafel-wm.json')); assert (s['screen']['w'],s['screen']['h'])==($1,$2)\""; }
    local pid head big small; pid="$(vssh 'pgrep -x kafel')"; head="$(vssh "$call.Describe" | grep -o '"name":"[^"]*"' | head -1 | cut -d'"' -f4)"
    small="$(hz 1024 768)"; big="$(hz 1920 1080)"; echo "      $head, 1024x768@$small, 1920x1080@$big"
    [ -n "$small" ] && [ -n "$big" ] || { bad "karta nie podaje trybów do testu"; return 1; }
    key esc; key meta_l-r; sleep 0.8; typetext "/opt/kafel/kafel-settings --page display"; key ret; sleep 3; key meta_l-up; sleep 1; shot "$out/1-przed.png"
    # z okna Ustawień: następna na liście (1280×768), Zastosuj, potem Zachowaj
    click 1075 224; sleep 0.6; key down; key ret; sleep 0.4; click 362 288; is "Zastosuj w Ustawieniach zmienia od razu" "$(crtc 1280 768)"; sleep 1; shot "$out/1-pytanie.png"
    H=768; click 1018 187; is "Zachowaj zapisuje" "grep -q '\"h\": 768' ~/.config/kafel/system.json"; H=800
    is "powrót do 1280x800" "$call.SetMode $head 1280 800 $(hz 1280 800) false | grep -q true"
    is "mniejsza rozdzielczość przyjęta" "$call.SetMode $head 1024 768 $small false | grep -q true"
    is "karta pokazuje 1024x768" "$(crtc 1024 768)"; is "powłoka ma nowy rozmiar" "$(area 1024 768)"
    is "zmaksymalizowane okno dopasowane" "python3 -c \"import json; w=[w for w in json.load(open('/tmp/kafel-wm.json'))['windows'] if w['mode']=='maximized'][0]; assert w['frame']['w']==1024\""
    sleep 1; shot "$out/2-1024.png"
    is "niepotwierdzona nie trafia do ustawień" "! grep -q '\"w\": 1024' ~/.config/kafel/system.json" 1
    is "bez potwierdzenia wraca poprzednia" "$(crtc 1280 800)" 80; is "powłoka też" "$(area 1280 800)"; sleep 0.5; shot "$out/3-powrot.png"
    is "większa rozdzielczość przyjęta" "$call.SetMode $head 1920 1080 $big false | grep -q true"; is "karta pokazuje 1920x1080" "$(crtc 1920 1080)"; is "powłoka 1920x1080" "$(area 1920 1080)"
    vssh "$call.Confirm" >/dev/null; is "potwierdzona zapisana" "grep -q '\"w\": 1920' ~/.config/kafel/system.json"; sleep 0.5; shot "$out/4-1920.png"
    key ctrl-alt-f2; sleep 2; key ctrl-alt-f1; sleep 2; is "po zmianie konsoli dalej 1920x1080" "$(crtc 1920 1080)"
    is "nieistniejący tryb odrzucony" "$call.SetMode $head 1111 777 60 false | grep -q false" 1
    is "dziesięć zmian z rzędu" "for i in 1 2 3 4 5; do $call.SetMode $head 1024 768 $small false | grep -q true || exit 1; $call.SetMode $head 1920 1080 $big false | grep -q true || exit 1; done" 1
    vssh "$call.Confirm" >/dev/null; sleep 0.5; shot "$out/5-po-serii.png"
    [ "$(vssh 'pgrep -x kafel')" = "$pid" ] && ok "ta sama sesja przez cały czas" || bad "Kafel uruchomił się ponownie"
    # skala 150% i zapisany tryb: po zalogowaniu, a potem zmiana na mniejszy z kursorem poza nowym ekranem
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; rm -f /tmp/kafel-stop; sed -i 's/^KAFEL_SCALE=.*/KAFEL_SCALE=1.50/' ~/.config/kafel/session.env; sed -i 's/\"scale\": 1,/\"scale\": 1.5,/' ~/.config/kafel/system.json; rm -f $log; sudo systemctl restart getty@tty1"
    is "po zalogowaniu zapisane 1920x1080" "grep -q 'gniazdo Wayland' $log && $(crtc 1920 1080)" 60; sleep 3; is "powłoka w skali 150%" "$(area 1280 720)"
    W=1920 H=1080; click 1900 1000
    is "mysz przy 150% trafia w to, co wskazuje" "sudo sh -c 'cat /sys/kernel/debug/dri/*/state' | grep 'crtc-pos=64x64' | grep -qE '\+18[89][0-9]\+9[89][0-9]'"
    # palec w zegar na pasku: otwiera kalendarz (zrzut przed i po musi się różnić w miejscu kalendarza)
    key esc; sleep 0.5; shot "$out/6-przed-dotykiem.png"
    local tx=$((1800*32767/W)) ty=$((1050*32767/H)); mt() { qmp "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[$1]}}" >/dev/null; }
    mt "{\"type\":\"mtt\",\"data\":{\"type\":\"begin\",\"slot\":0,\"tracking-id\":1,\"axis\":\"x\",\"value\":$tx}},{\"type\":\"mtt\",\"data\":{\"type\":\"data\",\"slot\":0,\"tracking-id\":1,\"axis\":\"x\",\"value\":$tx}},{\"type\":\"mtt\",\"data\":{\"type\":\"data\",\"slot\":0,\"tracking-id\":1,\"axis\":\"y\",\"value\":$ty}},{\"type\":\"btn\",\"data\":{\"down\":true,\"button\":\"touch\"}}"; sleep 0.15
    mt "{\"type\":\"mtt\",\"data\":{\"type\":\"end\",\"slot\":0,\"tracking-id\":-1,\"axis\":\"x\",\"value\":$tx}},{\"type\":\"btn\",\"data\":{\"down\":false,\"button\":\"touch\"}}"; sleep 1; shot "$out/6-dotyk.png"
    python3 -c "from PIL import Image,ImageChops; import sys; a,b=[Image.open(f).convert('RGB').crop((1400,500,1850,900)) for f in sys.argv[1:]]; sys.exit(0 if ImageChops.difference(a,b).getbbox() else 1)" "$out/6-przed-dotykiem.png" "$out/6-dotyk.png" && ok "dotyk przy 150% trafia w zegar" || bad "dotyk przy 150% nie trafił w zegar"
    key esc; click 1900 1000; W=1280 H=800
    is "mniejsza rozdzielczość w skali 150%" "$call.SetMode $head 1024 768 $small false | grep -q true"; is "powłoka 1024x768 w skali 150%" "$(area 683 512)"; sleep 0.5; shot "$out/6-skala.png"
    is "kursor wrócił na ekran" "sudo sh -c 'cat /sys/kernel/debug/dri/*/state' | grep 'crtc-pos=64x64' | grep -qE '\+(9[5-9][0-9]|10[0-2][0-9])\+(6|7)[0-9][0-9]'"
    vssh "grep -aE 'ReferenceError|TypeError|Unable to assign|Could not|nie udało się utworzyć pow' $log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; sudo rm -f /etc/profile.d/00-kafel-test.sh" 2>/dev/null
    echo "zrzuty: $out/"; return $fail
}

vkms_card() {   # wirtualna karta z dwoma wyjściami; wypisuje /dev/dri/cardN
    vssh 'set -e
        mountpoint -q /sys/kernel/config || sudo mount -t configfs none /sys/kernel/config
        D=/sys/kernel/config/vkms/kafel
        if [ "$(cat $D/enabled 2>/dev/null)" != 1 ]; then
        lsmod | grep -q "^vkms" || sudo modprobe vkms create_default_dev=0
        sudo mkdir -p $D
        for i in 0 1; do
            sudo mkdir -p $D/crtcs/c$i $D/planes/p$i $D/planes/k$i $D/encoders/e$i $D/connectors/n$i
            echo 1 | sudo tee $D/planes/p$i/type >/dev/null; echo 2 | sudo tee $D/planes/k$i/type >/dev/null
            sudo ln -sf $D/crtcs/c$i $D/planes/p$i/possible_crtcs/
            sudo ln -sf $D/crtcs/c$i $D/planes/k$i/possible_crtcs/
            sudo ln -sf $D/crtcs/c$i $D/encoders/e$i/possible_crtcs/
            sudo ln -sf $D/encoders/e$i $D/connectors/n$i/possible_encoders/
            echo 1 | sudo tee $D/connectors/n$i/status >/dev/null
        done
        echo 1 | sudo tee $D/enabled >/dev/null
        fi
        for i in 0 1; do echo 1 | sudo tee $D/connectors/n$i/status >/dev/null; done
        sleep 1
        for c in /sys/class/drm/card[0-9]; do [ "$(readlink -f $c/device)" = /sys/devices/faux/kafel ] && echo /dev/dri/${c##*/}; done' | tail -1
}

# Dwa monitory w prawdziwej sesji KMS. virtio-gpu pokazuje drugie wyjście dopiero z interfejsem QEMU, więc Kafel
# rysuje tu na wirtualnej karcie vkms (jądro: configfs), która ma dwa wyjścia 1024×768 i daje się „odłączać”.
multi() {
    setup; start; push
    local out="$V/multi"; mkdir -p "$out"; rm -f "$out"/*
    local fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    log() { vssh "cat ~/.local/state/kafel/session.log" 2>/dev/null; }
    st() { vssh "cat /tmp/kafel-wm.json" 2>/dev/null; }
    local card
    card="$(vkms_card)"
    [ -n "$card" ] && ok "karta vkms z dwoma wyjściami: $card" || { bad "nie udało się utworzyć karty vkms"; return 1; }
    vssh "printf 'export KAFEL_KMS_CARD=$card KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null"
    session
    log | grep -q "kafel: KMS: karta $card" && ok "Kafel rysuje na karcie vkms" || bad "Kafel nie wybrał karty vkms"
    log | grep -E "kafel: ekrany: .*\(główny\), " && ok "dwa ekrany w trybie KMS" || bad "Kafel nie widzi dwóch ekranów: $(log | grep 'kafel: ekrany')"
    log | grep -q "gniazdo Wayland .*platforma eglfs" && ok "Kafel działa na eglfs" || bad "Kafel nie wystartował na eglfs"
    st | grep -q '"screens":\[{[^]]*},{' && ok "powłoka ma okno na każdym ekranie" || bad "powłoka: $(st | grep -o '"screens":[^]]*]')"
    # program: uruchomienie (Super+R) – otwiera się na ekranie z kursorem
    key esc; sleep 1
    key meta_l-r; sleep 1.5; typetext /opt/kafel/kafel-settings; key ret; sleep 6
    log | grep -q "okno zmapowane: kafel-settings" && ok "program otwarty" || bad "program się nie otworzył"
    # okno na drugi ekran i z powrotem (Super+Shift+→/←)
    key meta_l-shift-right; sleep 2
    local second; second=$(log | grep -o 'kafel: ekran dodatkowy [^ ]*' | head -1 | awk '{print $4}')
    st | grep -q "\"screen\":\"$second\"" && ok "Super+Shift+→: okno na drugim ekranie ($second)" || bad "okno nie przeszło na drugi ekran: $(st | grep -o '"screen":"[^"]*"' | tr '\n' ' ')"
    # zmiana rozdzielczości: sąsiedni ekran przesuwa się, a potwierdzony tryb przetrwa odłączenie monitora
    local call='XDG_RUNTIME_DIR=/run/user/$(id -u) DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/$(id -u)/bus gdbus call --session -d org.kafel.Shell -o /org/kafel/Output -m org.kafel.Output' first
    first=$(log | grep -o 'kafel: ekrany: [^ ]*' | head -1 | awk '{print $3}')
    layout() { vssh "$call.Describe" | grep -o '"name":"[^"]*"\|"x":[0-9]*\|"current":{[^}]*}' | tr '\n' ' '; }
    is() { for _ in $(seq 15); do layout | grep -q "$2" && { ok "$1"; return; }; sleep 0.3; done; bad "$1: $(layout)"; }
    vssh "$call.SetMode $first 800 600 60 false" | grep -q true && ok "pierwszy ekran 800x600" || bad "zmiana trybu pierwszego ekranu"
    is "drugi ekran przysunięty do pierwszego" "\"name\":\"$second\" \"x\":800"
    vssh "$call.SetMode $second 1280 720 60 false" | grep -q true && ok "drugi ekran 1280x720" || bad "zmiana trybu drugiego ekranu"
    vssh "$call.Confirm" >/dev/null; sleep 1
    st | grep -q "\"screen\":\"$second\"" && ok "okno zostało na drugim ekranie" || bad "okno zmieniło ekran"
    # odłączenie monitora: okna wracają na ekran główny
    vssh 'echo 2 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null'; sleep 4
    log | grep -q "kafel: ekran .* odłączony" && ok "odłączenie monitora wykryte" || bad "Kafel nie zauważył odłączenia"
    vssh 'pgrep -x kafel >/dev/null' && ok "Kafel działa po odłączeniu monitora" || bad "Kafel padł po odłączeniu monitora"
    st | grep -q "\"screen\":\"$second\"" && bad "okno zostało na odłączonym ekranie" || ok "okna wróciły na ekran główny"
    vssh 'echo 1 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null'; sleep 4
    [ "$(log | grep -c "kafel: ekran dodatkowy $second")" -ge 2 ] && ok "ponowne podłączenie: drugi ekran wraca" || bad "drugi ekran nie wrócił po podłączeniu"
    is "podłączony ponownie ma potwierdzoną rozdzielczość" "\"h\":720,\"hz\":[0-9.]*,\"w\":1280} \"name\":\"$second\""
    key ctrl-alt-f2; sleep 3; key ctrl-alt-f1; sleep 3
    [ "$(log | grep "kafel: konsola" | tail -1)" = "kafel: konsola aktywna" ] && ok "przełączenie VT z dwoma ekranami" || bad "przełączanie VT"
    vssh 'pgrep -x kafel >/dev/null' && ok "Kafel działa po zmianie konsoli" || bad "Kafel padł po zmianie konsoli"
    log > "$out/session.log"
    # mały ekran główny obok większego, skala 150%: powłoka ma wstać na swoim ekranie (dawniej qFatal w eglfs), a sesja się zamknąć
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; rm -f /tmp/kafel-stop; sed -i 's/^KAFEL_SCALE=.*/KAFEL_SCALE=1.50/' ~/.config/kafel/session.env
          python3 -c \"import json,os; p=os.path.expanduser('~/.config/kafel/system.json'); d=json.load(open(p)); d['display']['heads']={'$first':{'w':800,'h':600,'hz':60},'$second':{'w':1280,'h':720,'hz':60}}; json.dump(d,open(p,'w'))\"
          sudo systemctl restart getty@tty1; sleep 8"
    log | grep -q "ekrany: $first 533x400+0+0 (główny), $second 853x480+800+0" && ok "start w skali 150% z małym ekranem głównym" || bad "start w skali 150%: $(log | grep 'kafel: ekrany')"
    log | grep -q "platforma eglfs" && ok "dalej na karcie graficznej (nie w trybie awaryjnym)" || bad "Kafel wrócił w trybie awaryjnym"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 3; sudo rm -f /etc/profile.d/00-kafel-test.sh" 2>/dev/null
    echo "dziennik: $out/session.log"
    return $fail
}

# Udostępnianie wybranego monitora na dwóch wyjściach vkms (GPU, osobny wątek i kontekst każdego okna): drugi
# monitor, okno przenoszone między monitorami w trakcie, zamiana głównego, odłączenie. Wybór: KAFEL_SCREENCAST_AUTO.
share_screen() {
    setup; start; portal_packages; push
    local out="$V/share-screen" fail=0 card L='~/.local/state/kafel/session.log'; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-20}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; }
    two_screens || return 1
    session
    local a b; a="$(vssh "grep -o 'kafel: ekrany: [^ ]*' $L" | head -1 | cut -d' ' -f3)"; b="$(vssh "grep -o 'ekran dodatkowy [^ ]*' $L" | head -1 | cut -d' ' -f3)"
    echo "      główny $a, drugi $b"; [ -n "$a" ] && [ -n "$b" ] || { bad "brak dwóch ekranów"; return 1; }
    # nazwy znamy dopiero teraz: druga sesja z wyborami i innym rozmiarem drugiego monitora (rozpoznanie po klatce)
    vssh "echo 'export KAFEL_SCREENCAST_AUTO=\"screen:$b;kafel-settings;screen:$b;screen:$b\"' | sudo tee -a /etc/profile.d/00-kafel-test.sh >/dev/null"
    session
    local call='XDG_RUNTIME_DIR=/run/user/$(id -u) DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/$(id -u)/bus gdbus call --session -d org.kafel.Shell -o /org/kafel/Output -m org.kafel.Output'
    vssh "$call.SetMode $b 1280 720 60 false; $call.Confirm" >/dev/null; sleep 1
    vssh "cat > /tmp/udost.sh" <<'SH'
eval $(tr '\0' '\n' < /proc/$(pgrep -x kafel)/environ | grep -E '^(DBUS_SESSION_BUS_ADDRESS|XDG_RUNTIME_DIR|XDG_CURRENT_DESKTOP)=' | sed 's/^/export /')
case $1 in
    start) pkill -f /tmp/sc.py; sleep 1; rm -f /tmp/sc.node; SC_TYPES=$2 SC_CURSOR=2 nohup python3 /tmp/sc.py 30 90 > /tmp/sc.out 2>&1 < /dev/null &
           for i in $(seq 40); do [ -s /tmp/sc.node ] && exit 0; sleep 0.3; done; exit 1 ;;
    klatka) rm -f /tmp/k.png; timeout 8 gst-launch-1.0 -q pipewiresrc path=$(cat /tmp/sc.node) num-buffers=3 ! videoconvert ! pngenc snapshot=true ! filesink location=/tmp/k.png; [ -s /tmp/k.png ] ;;
esac
SH
    frame() { vssh "bash /tmp/udost.sh klatka" >/dev/null 2>&1; vssh "cat /tmp/k.png 2>/dev/null" > "$out/$1.png"; file -b "$out/$1.png" | grep -o '[0-9]* x [0-9]*' | head -1; }
    size() { local got; got="$(frame "$1")"; [ "$got" = "$2" ] && ok "$3" || bad "$3 – klatka „$got”, miało być „$2”"; }
    key esc; sleep 0.5; key meta_l-r; sleep 1; typetext /opt/kafel/kafel-settings; key ret; sleep 4
    vssh "bash /tmp/udost.sh start 1" && ok "Start: monitor $b" || bad "Start: $(vssh 'tail -2 /tmp/sc.out' | tr '\n' ' ')"
    size 1-drugi "1280 x 720" "klatka z nieruchomego drugiego monitora"
    vssh "grep -q \"position': (1024, 0)\" /tmp/sc.out" && ok "położenie 1024,0" || bad "położenie: $(vssh 'grep strumienie /tmp/sc.out')"
    # zamiana głównego: okna powłoki zamieniają się monitorami, strumień zostaje przy swoim
    vssh "python3 /tmp/ekrany.py set $a,$b $b; python3 /tmp/ekrany.py confirm"; sleep 2
    size 2-po-zamianie "1280 x 720" "po zamianie głównego dalej ten sam monitor"
    vssh "python3 /tmp/ekrany.py set $a,$b $a; python3 /tmp/ekrany.py confirm"; sleep 2
    # okno programu: na głównym, przeniesione w trakcie na drugi i z powrotem
    vssh "bash /tmp/udost.sh start 2" && ok "Start: okno Ustawień" || bad "Start okna: $(vssh 'tail -2 /tmp/sc.out' | tr '\n' ' ')"
    local w; w="$(frame 3-okno)"; [ -n "$w" ] && ok "klatka okna ($w)" || bad "brak klatki okna"
    key meta_l-shift-right; is "okno na drugim monitorze" "grep -q '\"screen\":\"$b\"' /tmp/kafel-wm.json"; sleep 1
    size 4-okno-na-drugim "$w" "okno na drugim monitorze dalej w strumieniu"
    key meta_l-shift-left; sleep 1.5; size 5-okno-wrocilo "$w" "…i po powrocie na główny"
    # odłączenie na chwilę: strumień wraca; na dłużej: koniec udostępniania
    vssh "bash /tmp/udost.sh start 1" || bad "trzeci Start"
    vssh 'echo 2 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null; sleep 1.5; echo 1 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null'; sleep 5
    vssh "grep -q 'udostępniany ekran $b odłączony' $L" && bad "chwilowe odłączenie skończyło udostępnianie" || size 6-po-powrocie "1280 x 720" "monitor odłączony na chwilę: strumień wraca"
    vssh 'echo 2 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null'
    is "monitor odłączony na dłużej: udostępnianie zakończone" "grep -q 'udostępniany ekran $b odłączony' $L" 40
    vssh 'echo 1 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null'
    vssh 'pgrep -x kafel >/dev/null' && ok "Kafel działa" || bad "Kafel padł"
    vssh "cat $L" > "$out/session.log"
    grep -aE 'ReferenceError|TypeError|Unable to assign|wrong thread' "$out/session.log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    vssh "pkill -f /tmp/sc.py; touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 3; sudo rm -f /etc/profile.d/00-kafel-test.sh"
    echo "klatki i dziennik: $out/"; return $fail
}

# Przywracanie okien na dwóch ekranach (vkms): okno z drugiego ekranu wraca na drugi, a bez niego – na główny
restore_screens() {
    setup; start; push
    local out="$V/restore-screens" fail=0; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    two_screens || return 1
    vssh "rpm -q foot >/dev/null || sudo dnf -y -q install foot >/dev/null 2>&1"
    wins() { vssh "python3 -c 'import json; s=json.load(open(\"/tmp/kafel-wm.json\")); p=[x[\"name\"] for x in s[\"screens\"] if x[\"primary\"]][0]
print(*sorted((\"główny\" if w[\"screen\"]==p else \"drugi\", w[\"mode\"], w[\"zone\"], *w[\"frame\"].values()) for w in s[\"windows\"]), sep=chr(10))'" 2>/dev/null; }
    relog() { vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; pkill -x foot; rm -f /tmp/kafel-stop /tmp/kafel-wm.json; sudo systemctl restart getty@tty1"; for _ in $(seq 40); do vssh "test -s /tmp/kafel-wm.json" && break; sleep 0.5; done; sleep 5; }
    session "" '{"session":{"restoreWindows":true}}'
    key esc; sleep 0.5; key meta_l-r; sleep 0.8; typetext foot; key ret; sleep 2; key meta_l-left; sleep 0.5
    key meta_l-r; sleep 0.8; typetext foot; key ret; sleep 2; key meta_l-shift-right; sleep 0.7; key meta_l-right; sleep 3.5
    local want got; want="$(wins)"; echo "$want"
    grep -q "drugi.*tiled" <<< "$want" && grep -q "główny.*tiled" <<< "$want" || bad "przygotowanie: po jednym oknie na ekran"
    relog; got="$(wins)"; [ "$got" = "$want" ] && ok "każde okno wraca na swój ekran" || bad "po zalogowaniu: $got"
    sleep 18; vssh 'echo 2 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null'; sleep 3
    relog; got="$(wins)"; [ "$(grep -c "główny.*tiled" <<< "$got")" = 2 ] && ok "bez drugiego monitora oba okna na głównym" || bad "bez drugiego monitora: $got"
    vssh 'echo 1 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null'
    vssh "grep -aE 'ReferenceError|TypeError|Unable to assign' ~/.local/state/kafel/session.log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; pkill -x foot; sudo rm -f /etc/profile.d/00-kafel-test.sh"
    return $fail
}

# Obracanie ekranu (KMS, GPU): z Ustawień i z czujnika (atrapa net.hadess.SensorProxy na magistrali systemowej; ekran
# maszyny udaje panel laptopa – KAFEL_TEST_PANEL). Zrzut QEMU to „szkło”: po odwróceniu ma być taki jak zrzut Kafla.
rotate() {
    setup; start; push
    local out="$V/rotate" fail=0 L='~/.local/state/kafel/session.log' J='~/.config/kafel/system.json'; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-20}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; }
    vssh "rpm -q python3-gobject >/dev/null || sudo dnf -y -q install python3-gobject >/dev/null"
    vssh "sudo tee /etc/dbus-1/system.d/atrapa-czujnika.conf >/dev/null; sudo systemctl reload dbus-broker 2>/dev/null || sudo systemctl reload dbus" <<'X'
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-BUS Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><policy user="root"><allow own="net.hadess.SensorProxy"/></policy>
<policy context="default"><allow send_destination="net.hadess.SensorProxy"/></policy></busconfig>
X
    vssh "cat > /tmp/czujnik.py" <<'PY'
# położenie z pliku /tmp/polozenie
from gi.repository import Gio, GLib
X = """<node><interface name="net.hadess.SensorProxy"><method name="ClaimAccelerometer"/><method name="ReleaseAccelerometer"/>
<property name="HasAccelerometer" type="b" access="read"/><property name="AccelerometerOrientation" type="s" access="read"/></interface></node>"""
now = "normal"
def call(c, snd, path, iface, m, args, inv): open("/tmp/czujnik.log", "a").write(m + "\n"); inv.return_value(None)
def get(c, snd, path, iface, n): return GLib.Variant("b", True) if n == "HasAccelerometer" else GLib.Variant("s", now)
bus = Gio.bus_get_sync(Gio.BusType.SYSTEM)
bus.register_object("/net/hadess/SensorProxy", Gio.DBusNodeInfo.new_for_xml(X).interfaces[0], call, get, None)
Gio.bus_own_name_on_connection(bus, "net.hadess.SensorProxy", 0, None, None)
def tick():
    global now
    try: v = open("/tmp/polozenie").read().strip()
    except OSError: v = now
    if v and v != now:
        now = v
        bus.emit_signal(None, "/net/hadess/SensorProxy", "org.freedesktop.DBus.Properties", "PropertiesChanged",
                        GLib.Variant("(sa{sv}as)", ("net.hadess.SensorProxy", {"AccelerometerOrientation": GLib.Variant("s", v)}, [])))
    return True
GLib.timeout_add(100, tick); GLib.MainLoop().run()
PY
    vssh "sudo pkill -f [c]zujnik.py; true"
    vssh "sudo rm -f /tmp/czujnik.log /tmp/polozenie; echo normal > /tmp/polozenie; sudo setsid nohup python3 /tmp/czujnik.py > /tmp/czujnik.err 2>&1 < /dev/null &"
    vssh "printf 'export KAFEL_TEST_PANEL=Virtual1 KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null; rm -rf ~/Obrazy/Zrzuty* ~/Pictures/Zrzuty*"
    session; local pid; pid="$(vssh 'pgrep -x kafel')"
    is "czujnik znaleziony" "grep -q 'czujnik położenia – ekran Virtual1' $L"
    area() { echo "python3 -c \"import json; s=json.load(open('/tmp/kafel-wm.json')); assert (s['screen']['w'],s['screen']['h'])==($1,$2)\""; }
    turn() { vssh "python3 -c \"import json,os; p=os.path.expanduser('$J'); d=json.load(open(p)); d.setdefault('display',{}).update($1); json.dump(d,open(p+'.n','w')); os.replace(p+'.n',p)\""; }
    # szkło odwrócone z powrotem = zrzut Kafla (Print); $1 plik, $2 obrót
    glass() {
        vssh "rm -f ~/*/Zrzuty*/*.png"; sleep 0.5; shot "$out/$1-szklo.png"; key print; sleep 1.5
        vssh "cat ~/*/Zrzuty*/*.png" > "$out/$1-kafel.png" 2>/dev/null
        local e; e=$(magick "$out/$1-szklo.png" -rotate -$2 +repage "$out/$1-prosto.png" && compare -metric RMSE "$out/$1-prosto.png" "$out/$1-kafel.png" null: 2>&1 | grep -o '(.*)' | tr -d '()')
        awk "BEGIN{ exit !(\"$e\" != \"\" && ${e:-1} < 0.12) }" && ok "$1: obraz na ekranie obrócony o $2° (różnica $e)" || bad "$1: obraz na ekranie: różnica „$e”"
    }
    # kliknięcie w miejsce obrazu (px,py od lewej góry obrazu) – mysz maszyny wskazuje miejsce na szkle
    tap() { case $1 in 90) click $((1279 - $3)) $2 ;; 180) click $((1279 - $2)) $((799 - $3)) ;; 270) click $3 $((799 - $2)) ;; *) click $2 $3 ;; esac; }
    started() { echo "python3 -c \"import json; assert json.load(open('/tmp/kafel-wm.json'))['start'] is $1\""; }
    key esc; sleep 0.5; key meta_l-r; sleep 1; typetext "/opt/kafel/kafel-settings --page display"; key ret; sleep 4
    local r w h
    for r in 90 180 270 0; do
        w=1280 h=800; [ $((r % 180)) = 0 ] || { w=800 h=1280; }
        turn "{'rotations':{'Virtual1':$r}}"
        is "$r°: powłoka ${w}x$h" "$(area $w $h)"; sleep 1
        glass "obrot-$r" $r
        is "$r°: okno mieści się na ekranie" "python3 -c \"import json; f=[w['frame'] for w in json.load(open('/tmp/kafel-wm.json'))['windows'] if w['title']=='Ustawienia'][0]; assert f['x']>=0 and f['x']+f['w']<=$w and (f['w']>1000)==($w>1000)\""
        tap $r 20 $((h - 18)); is "$r°: kliknięcie w Start trafia" "$(started True)"; tap $r 20 $((h - 18)); is "$r°: …i zamyka" "$(started False)"
    done
    # kursor sprzętowy (nie ma go na zrzucie): przesunięcie obrazu względem punktu na szkle, ze stanu karty.
    # Nad pulpitem zestaw motywu (pole 64×64), nad Ustawieniami własny obraz programu; punkt aktywny obraca się z obrazem.
    spot() { # $1 obrót, $2 $3 punkt obrazu → „dx dy”
        local x=$2 y=$3; case $1 in 90) x=$((1279 - $3)) y=$2 ;; 180) x=$((1279 - $2)) y=$((799 - $3)) ;; 270) x=$3 y=$((799 - $2)) ;; esac
        tap "$1" "$2" "$3"; sleep 0.4
        vssh "sudo cat /sys/kernel/debug/dri/0/state" | sed -nE "s/.*crtc-pos=64x64([+-][0-9]+)([+-][0-9]+).*/\1 \2/p" | head -1 | { read -r a b; echo "$((x - a)) $((y - b))"; }
    }
    local desk0 app0 desk app
    for r in 0 90 180 270; do
        turn "{'rotations':{'Virtual1':$r}}"; sleep 1.2
        app="$(spot $r 300 500)"; if [ $((r % 180)) = 0 ]; then desk="$(spot $r 40 400)"; else desk="$(spot $r 300 1100)"; fi
        [ $r = 0 ] && desk0="$desk" app0="$app"
        python3 -I -c "
r=$r; hx,hy=map(int,'$desk0'.split()); x,y=map(int,'$desk'.split()); ax,ay=map(int,'$app0'.split()); bx,by=map(int,'$app'.split())
near=lambda a,b: abs(a-b)<=2
want={0:(hx,hy),90:(63-hy,hx),180:(63-hx,63-hy),270:(hy,63-hx)}[r]
print('      pulpit',(x,y),'oczekiwane',want,'program',(bx,by))
ok=near(x,want[0]) and near(y,want[1]) and max(hx,hy,ax,ay)<16
ok=ok and {0:True,90:near(by,ax) and bx>ay+8,180:bx>ax+8 and by>ay+8,270:near(bx,ay) and by>ax+8}[r]
raise SystemExit(not ok)" && ok "$r°: kursor sprzętowy obrócony i na miejscu" || bad "$r°: kursor sprzętowy"
    done
    turn "{'rotations':{'Virtual1':0}}"; sleep 1
    # czujnik: laptop otwarty – nie działa; „tryb tabletu” – działa
    vssh "echo left-up > /tmp/polozenie"; sleep 1; is "otwarty laptop: czujnik nie obraca" "$(area 1280 800)" 1
    vssh "python3 -c \"import json,os; p=os.path.expanduser('$J'); d=json.load(open(p)); d['tablet']={'mode':'on'}; json.dump(d,open(p+'.n','w')); os.replace(p+'.n',p)\""
    is "tryb tabletu: obrót według czujnika" "$(area 800 1280)"; sleep 1; glass tablet-lewa 270
    vssh "echo normal > /tmp/polozenie"; is "powrót do poziomu" "$(area 1280 800)"
    vssh "echo right-up > /tmp/polozenie"; is "druga strona" "$(area 800 1280)"; sleep 1; glass tablet-prawa 90
    # zmiana konsoli i wygaszenie przy obróconym ekranie, potem dziesięć obrotów z rzędu
    key ctrl-alt-f2; sleep 2; key ctrl-alt-f1; sleep 2.5; glass po-konsoli 90
    vssh 'for i in 1 2 3 4 5; do echo normal > /tmp/polozenie; sleep 0.6; echo right-up > /tmp/polozenie; sleep 0.6; done'; sleep 1; is "seria obrotów" "$(area 800 1280)"; glass po-serii 90
    vssh "python3 -c \"import json,os; p=os.path.expanduser('$J'); d=json.load(open(p)); d['tablet']={'mode':'auto'}; d['display']['rotations']={'Virtual1':270}; json.dump(d,open(p+'.n','w')); os.replace(p+'.n',p)\""; sleep 2
    vssh "grep -q ReleaseAccelerometer /tmp/czujnik.log" && ok "poza trybem tabletu czujnik zwolniony" || bad "czujnik dalej zajęty"
    [ "$(vssh 'pgrep -x kafel')" = "$pid" ] && ok "ta sama sesja przez cały czas" || bad "Kafel uruchomił się ponownie"
    vssh "cat $L" > "$out/session.log"
    # po ponownym zalogowaniu obrót z ustawień od pierwszej klatki
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; rm -f /tmp/kafel-stop $L; sudo systemctl restart getty@tty1"
    is "po zalogowaniu dalej obrócony" "grep -q 'gniazdo Wayland' $L && $(area 800 1280)" 60; sleep 2; key esc; sleep 1; glass po-zalogowaniu 270
    vssh "cat $L" >> "$out/session.log"
    grep -aE 'ReferenceError|TypeError|Unable to assign|nie przyjęła bufora' "$out/session.log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; sudo rm -f /etc/profile.d/00-kafel-test.sh /etc/dbus-1/system.d/atrapa-czujnika.conf; sudo pkill -f [c]zujnik.py"
    echo "zrzuty: $out/"; return $fail
}

two_screens() {   # sesja testowa na karcie vkms (dwa wyjścia) i /tmp/ekrany.py do sprawdzania układu
    local card
    card="$(vkms_card)"; [ -n "$card" ] || { bad "nie udało się utworzyć karty vkms"; return 1; }
    vssh "printf 'export KAFEL_KMS_CARD=$card KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null"
    vssh "cat > /tmp/ekrany.py" <<'PY'
import json, os, re, subprocess, sys
os.environ['XDG_RUNTIME_DIR'] = r = f'/run/user/{os.getuid()}'; os.environ['DBUS_SESSION_BUS_ADDRESS'] = f'unix:path={r}/bus'
def call(m, *a):
    return subprocess.run(['gdbus', 'call', '--session', '-d', 'org.kafel.Shell', '-o', '/org/kafel/Output', '-m', 'org.kafel.Output.' + m, *a],
                          capture_output=True, text=True).stdout
def outs():
    t = call('Describe'); d = json.loads(t[t.index("'") + 1:t.rindex("'")])
    return d if isinstance(d, list) else d.get('outputs', d)
def lst(x): return '[' + ','.join(f"'{i}'" for i in x.split(',') if i) + ']'
c = sys.argv[1]
if c == 'set':          # kolejność główny wyłączone
    sys.exit(0 if 'true' in call('SetLayout', lst(sys.argv[2]), sys.argv[3], lst(sys.argv[4] if len(sys.argv) > 4 else ""), lst(sys.argv[5] if len(sys.argv) > 5 else "")) else 1)
if c == 'confirm': call('Confirm')
if c == 'mode': sys.exit(0 if 'true' in call('SetMode', sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5], 'false') else 1)
if c == 'copies': assert sorted(x['name'] for x in outs() if x.get('mirror')) == sorted(lst(sys.argv[2])[2:-2].split("','") if sys.argv[2] else [])
if c == 'show': print(json.dumps([{k: o.get(k) for k in ('name', 'x', 'primary', 'enabled')} for o in outs()])); print(open('/tmp/kafel-wm.json').read()[:900])
if c == 'is':           # kolejność główny wyłączone okno_na
    o = {x['name']: x for x in outs()}; s = json.load(open('/tmp/kafel-wm.json')); off = [x for x in sys.argv[4].split(',') if x]
    lit = [n for n in sys.argv[2].split(',') if n not in off]
    assert sorted((n for n in o if o[n].get('enabled')), key=lambda n: o[n]['x']) == lit
    assert o[sys.argv[3]]['primary'] and o[lit[0]]['x'] == 0
    assert sorted(x['name'] for x in s['screens']) == sorted(lit) and [x['name'] for x in s['screens'] if x['primary']] == [sys.argv[3]]
    if len(sys.argv) > 5: assert s['windows'][0]['screen'] == sys.argv[5], s['windows'][0]['screen']
if c == 'lit':          # ile wyjść karty naprawdę świeci
    t = subprocess.run("sudo sh -c 'cat /sys/kernel/debug/dri/*/state'", shell=True, capture_output=True, text=True).stdout
    lit = {n for n, c in re.findall(r'^connector\[\d+\]: (Virtual-[23])\n\s*crtc=(\S+)', t, re.M) if c != '(null)'}      # karta jest w debugfs pod kilkoma nazwami
    assert len(lit) == int(sys.argv[2]), lit
PY
}

# Bezpośrednie wyświetlanie pełnego ekranu (karta vkms): program z buforami dmabuf, a kafel-fb-read odczytuje, jaki bufor
# karta naprawdę wyświetla. Nad oknem coś się pojawia, zrzut, zmiana konsoli, koniec programu, formaty nie do pokazania.
scanout() {
    setup; start; push
    local out="$V/scanout" fail=0 L='~/.local/state/kafel/session.log' f; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-20}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; vssh "$C; tail -3 /tmp/sc.out; grep -a 'wprost\|składanie' $L | tail -4"; }
    two_screens || return 1
    vssh "echo 'export KAFEL_SCANOUT_DEBUG=1' | sudo tee -a /etc/profile.d/00-kafel-test.sh >/dev/null; rm -rf ~/*/Zrzuty*"
    for f in kafel-scanout-test kafel-fb-read; do vssh "cat > /opt/kafel/$f && chmod +x /opt/kafel/$f" < build-host/$f; done
    session; local pid; pid="$(vssh 'pgrep -x kafel')"; key esc; sleep 0.7
    local C; C="sudo /opt/kafel/kafel-fb-read \$(sed -n 's/.*KAFEL_KMS_CARD=\([^ ]*\).*/\1/p' /etc/profile.d/00-kafel-test.sh) 500 300"
    run() { vssh "export XDG_RUNTIME_DIR=/run/user/\$(id -u) WAYLAND_DISPLAY=\$(sed -n 's/.*gniazdo Wayland \([^, ]*\).*/\1/p' $L | tail -1); setsid nohup /opt/kafel/kafel-scanout-test $* > /tmp/sc.out 2>&1 < /dev/null &"; }
    quit() { vssh "pkill -f kafel-scanout-tes[t]"; sleep 0.7; }
    # ostatni wpis dziennika: wprost / składanie; kolor na ekranie
    local direct="grep -a 'KMS: Virtual.*\(pełny ekran wprost\|składanie obrazu\)' $L | tail -1 | grep -q wprost" scene
    scene="! { $direct; }"
    run Obraz XR24 c01040
    is "pełny ekran: bufor programu wprost na ekranie" "$direct && $C | grep -q 'piksel=c01040'"
    is "program zna formaty „na ekran” (feedback)" "grep -q 'tranche=2 scanout=1' /tmp/sc.out" 3
    vssh "$C" | sed 's/^/      /'
    key meta_l; is "Start nad oknem: zwykłe składanie" "$scene && ! $C | grep -q 'piksel=c01040'"
    key esc; is "po zamknięciu znów wprost" "$direct && $C | grep -q 'piksel=c01040'" 30
    key print; sleep 1; vssh "cat ~/*/Zrzuty*/*.png" > "$out/zrzut.png" 2>/dev/null
    [ "$(magick "$out/zrzut.png" -format '%[hex:u.p{500,300}]' info: 2>/dev/null | cut -c1-6)" = C01040 ] && ok "zrzut ekranu pokazuje program" || bad "zrzut ekranu: $(magick "$out/zrzut.png" -format '%[hex:u.p{500,300}]' info: 2>&1 | head -1)"
    is "po zrzucie i dymku znów wprost" "$direct" 50
    key ctrl-alt-f2; sleep 1.5; key ctrl-alt-f1; sleep 1.5; is "po zmianie konsoli obraz programu" "$C | grep -q 'piksel=c01040'"
    sleep 2; quit
    is "program zamknięty: pulpit" "$scene && ! $C | grep -q 'piksel=c01040'"
    local n; n="$(vssh 'grep summary /tmp/sc.out')"; echo "      $n"
    [ "$(sed -n 's/.*brak_bufora=\([0-9]*\).*/\1/p' <<< "$n")" -le 5 ] 2>/dev/null && ok "bufory wracają do programu" || bad "program czekał na bufory: $n"
    run Alfa AR24 2060a0 0 opaque; is "AR24 z obszarem nieprzezroczystym: wprost" "$direct && $C | grep -q 'piksel=2060a0'"; quit
    run Alfa AR24 2060a0; sleep 2; is "AR24 bez niego: składanie, obraz poprawny" "$scene && $C | grep -q 'piksel=2060a0'"; quit
    # gra bez synchronizacji: vkms nie umie zmienić obrazu od razu, więc klatki mają iść zwyczajnie (na AMD i Intelu – od razu)
    run Szybka XR24 c01040 0 async; is "gra bez synchronizacji: wprost" "$direct && $C | grep -q 'piksel=c01040'" 40; sleep 2; quit
    n="$(vssh 'grep summary /tmp/sc.out')"; awk '{ sub(/.*fps=/, ""); exit !($1 > 40) }' <<< "$n" && ok "…$n" || bad "…$n"
    run Inny XB24 30a050; sleep 2; is "inny układ kolorów: obraz poprawny" "$C | grep -q '50a030\|30a050'"; vssh "$C" | sed 's/^/      /'; quit
    run Pol XR24 a0a020 0 half; sleep 2; is "bufor mniejszy niż ekran: składanie" "$scene"; quit
    # wideo YUV i inny rozmiar: płaszczyzna karty na czarnym tle
    # „format miejsce macierz zakres” płaszczyzny z filmem
    plane() { vssh "sudo cat /sys/kernel/debug/dri/\$(sed -n 's/.*KAFEL_KMS_CARD=[^ ]*card\([0-9]*\).*/\1/p' /etc/profile.d/00-kafel-test.sh)/state" | awk '
        /^plane/ { f = "" } /format=/ { sub(/.*format=/, ""); f = $1 } /crtc-pos=/ { sub(/.*crtc-pos=/, ""); p = $1 }
        /color-encoding=/ { sub(/.*color-encoding=/, ""); e = $2 } /color-range=/ { sub(/.*color-range=/, ""); if (f == "NV12") { print f, p, e, $2; exit } }'; }
    run Film NV12 c01040 0 buf=1024x768; is "NV12 na cały ekran: wprost" "$direct && $C | grep -q 'format=NV12'" 40
    n="$(plane)"; [ "$n" = "NV12 1024x768+0+0 BT.709 limited" ] && ok "…$n" || bad "…$n"
    key print; sleep 1; vssh "ls -t ~/*/Zrzuty*/*.png | head -1 | tr '\n' '\0' | xargs -0 cat" > "$out/zrzut-nv12.png"
    n="$(magick "$out/zrzut-nv12.png" -format '%[fx:int(255*u.p{500,300}.r+.5)] %[fx:int(255*u.p{500,300}.g+.5)] %[fx:int(255*u.p{500,300}.b+.5)]' info: 2>/dev/null)"
    awk '{ exit !(($1-192)^2 <= 9 && ($2-16)^2 <= 9 && ($3-64)^2 <= 9) }' <<< "$n" && ok "zrzut NV12 ma dobre kolory ($n)" || bad "zrzut NV12: $n"
    quit
    run Film NV12 c01040 0 buf=800x448 dst=112,160,800,448; is "film na czarnym tle: wprost" "$direct && $C | grep -q 'format=NV12'" 50
    n="$(plane)"; [ "$n" = "NV12 800x448+112+160 BT.601 limited" ] && ok "…$n" || bad "…$n"; quit
    run Film NV12 c01040 0 buf=800x448 dst=112,160,800,448 bg=203040; sleep 2; is "film na kolorowym tle: składanie" "$scene && ! $C | grep -q NV12"
    is "…z tłem i filmem na ekranie" "$C | grep -q 'piksel=\(c0\|bf\|c1\|be\)'" 3; quit
    run Gra XR24 30a050 0 buf=512x384 dst=0,0,1024,768; sleep 3; vssh "$C" | sed 's/^/      /'
    is "skalowanie: obraz widać (karta albo składanie)" "$C | grep -q 'piksel=30a050\|512x384'"; quit
    for n in 1 2 3 4 5; do run Seria XR24 c01040 60; sleep 1.6; done; sleep 1; is "pięć programów po kolei, na końcu pulpit" "$scene"
    is "ekran dalej włączony" "$C | grep -q crtc="
    [ "$(vssh 'pgrep -x kafel')" = "$pid" ] && ok "ta sama sesja przez cały czas" || bad "Kafel uruchomił się ponownie"
    vssh "cat $L" > "$out/session.log"
    grep -aE 'ReferenceError|TypeError|Could not queue|nie wyświetla wprost' "$out/session.log" | sort | uniq -c
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; sudo rm -f /etc/profile.d/00-kafel-test.sh"
    vssh "coredumpctl list --since -4min --no-legend 2>/dev/null | grep kafel" && bad "awaria" || ok "bez awarii, także przy końcu sesji"
    echo "dziennik: $out/session.log"; return $fail
}

# Skróty programów w tle przez prawdziwy xdg-desktop-portal (GlobalShortcuts): zgoda, wciśnięcie i puszczenie, zmiana konsoli
global_shortcuts() {
    setup; start; portal_packages; push
    local out="$V/skroty" fail=0 L='~/.local/state/kafel/session.log' pid r; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-20}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; vssh "cat /tmp/gs.out; python3 -c \"import json; print(json.load(open('/tmp/kafel-wm.json'))['shortcutAsk'])\""; }
    st() { echo "python3 -c \"import json; s=json.load(open('/tmp/kafel-wm.json')); a=s['shortcutAsk']; assert $1\""; }
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null
          mkdir -p ~/.local/share/applications; printf '#!/bin/sh\ncat /proc/self/cgroup > /tmp/gs.cg; exec python3 /tmp/gs.py - > /tmp/gs.out 2>&1\n' > /tmp/glos; chmod +x /tmp/glos; rm -f /tmp/gs.out /tmp/gs.cg
          mkdir -p ~/.config/autostart; printf '[Desktop Entry]\nType=Application\nName=Glosownik\nExec=/tmp/glos\n' | tee ~/.local/share/applications/org.test.Glos.desktop > ~/.config/autostart/glos-start.desktop
          python3 - <<'PY'
import json, os
p = os.path.expanduser('~/.config/kafel/system.json')
if os.path.exists(p):
    c = json.load(open(p)); c.pop('shortcuts', None); json.dump(c, open(p, 'w'))
PY"
    vssh "cat > /tmp/gs.py" <<'PY'
import sys
from gi.repository import Gio, GLib
P, O, I = 'org.freedesktop.portal.Desktop', '/org/freedesktop/portal/desktop', 'org.freedesktop.portal.GlobalShortcuts'
b = Gio.bus_get_sync(Gio.BusType.SESSION, None)
def say(*a): print(*a, flush=True)
def request(method, sig, *args):
    loop, out = GLib.MainLoop(), []
    n = len(tokens); tokens.append(n)
    path = f'/org/freedesktop/portal/desktop/request/{b.get_unique_name()[1:].replace(".", "_")}/t{n}'
    s = b.signal_subscribe(P, 'org.freedesktop.portal.Request', 'Response', path, None, 0, lambda *a: (out.append(a[5].unpack()), loop.quit()))
    args[-1]['handle_token'] = GLib.Variant('s', f't{n}')
    b.call_sync(P, O, I, method, GLib.Variant(sig, args), None, 0, 20000, None)
    loop.run(); b.signal_unsubscribe(s); return out[0]
tokens = []
if sys.argv[1] != '-': b.call_sync(P, O, 'org.freedesktop.host.portal.Registry', 'Register', GLib.Variant('(sa{sv})', (sys.argv[1], {})), None, 0, 5000, None)
r = request('CreateSession', '(a{sv})', {'session_handle_token': GLib.Variant('s', 's')}); say('sesja', r[0])
session = r[1]['session_handle']
for name in ('Activated', 'Deactivated'):
    b.signal_subscribe(P, I, name, O, None, 0, lambda c, s, o, i, n, v: say(n, v.unpack()[1], 'token' if v.unpack()[3].get('activation_token') else ''))
r = request('BindShortcuts', '(oa(sa{sv})sa{sv})', session, [('talk', {'description': GLib.Variant('s', 'Naciśnij i mów'), 'preferred_trigger': GLib.Variant('s', 'CTRL+ALT+k')}),
    ('mute', {'description': GLib.Variant('s', 'Wycisz mikrofon')})], '', {})
say('skroty', r[0], {i: p['trigger_description'] for i, p in r[1].get('shortcuts', [])})
GLib.MainLoop().run()
PY
    session; pid="$(vssh 'pgrep -x kafel')"
    run() { vssh "pkill -f /tmp/gs.p[y]; rm -f /tmp/gs.out"; vssh "export XDG_RUNTIME_DIR=/run/user/\$(id -u); eval \$(tr '\0' '\n' < /proc/$pid/environ | grep '^DBUS_SESSION_BUS_ADDRESS=' | sed 's/^/export /'); nohup setsid python3 /tmp/gs.py $1 > /tmp/gs.out 2>&1 < /dev/null &"; }
    # zwykły program z autostartu (plik o innej nazwie), bez rejestracji w portalu: nazwę daje jednostka systemd od Kafla
    is "program we własnej jednostce systemd" "grep -q '/app-Kafel-org.test.Glos-[0-9]*.scope' /tmp/gs.cg"
    is "okno zgody z nazwą programu" "$(st "a['shown'] and a['app']=='org.test.Glos' and a['combos']==['Ctrl+Alt+K','']")" 40
    sleep 0.6; shot "$out/1-okno.png"
    key tab; sleep 0.3; key tab; sleep 0.3; key f8; is "nagrany F8" "$(st "a['combos'][1]=='F8'")"
    r="$(vssh "python3 -c \"import json; r=json.load(open('/tmp/kafel-wm.json'))['shortcutAsk']['rect']; print(r['x']+70, r['y']+r['h']-40)\"")"; click $r
    is "program dostał klawisze" "grep -q \"^skroty 0 {'talk': 'Ctrl+Alt+K', 'mute': 'F8'}\" /tmp/gs.out"
    # QEMU czeka po każdym klawiszu kombinacji: K po 2,4 s, puszczenie po 3,6 s
    hmp "sendkey ctrl-alt-k 1200"; is "wciśnięty: Activated z tokenem" "grep -q '^Activated talk token' /tmp/gs.out" 25
    vssh "grep -q '^Deactivated' /tmp/gs.out" && bad "puszczony za wcześnie" || ok "trzymany – dalej wciśnięty"
    is "puszczony: Deactivated" "[ \$(grep -c '^Activated talk' /tmp/gs.out) = 1 ] && [ \$(grep -c '^Deactivated talk' /tmp/gs.out) = 1 ]"
    # inna konsola przy trzymanym klawiszu: puszczenia Kafel już nie zobaczy
    local vt; vt="$(vssh 'sudo fgconsole')"
    hmp "sendkey f8 6000"; is "F8 trzymany" "grep -q '^Activated mute' /tmp/gs.out" 10; vssh "sudo chvt 5"
    is "zmiana konsoli kończy skrót" "grep -q '^Deactivated mute' /tmp/gs.out" 6; sleep 6; vssh "sudo chvt $vt"; sleep 2
    key f8; is "po powrocie działa dalej" "[ \$(grep -c '^Activated mute' /tmp/gs.out) = 2 ] && [ \$(grep -c '^Deactivated mute' /tmp/gs.out) = 2 ]"
    run org.test.Glos; is "drugie uruchomienie bez pytania" "grep -q '^skroty 0 ' /tmp/gs.out && $(st "not a['shown']")"
    vssh "pkill -f /tmp/gs.p[y]; rm -f /tmp/gs.out"; key meta_l-s; sleep 1; typetext glosownik; sleep 1; key ret; is "uruchomiony z wyszukiwarki: bez pytania" "grep -q '^skroty 0 ' /tmp/gs.out"
    # program z własnej jednostki (poza jednostką sesji) prosi o hasło administratora: okno ma pokazać Kafel
    vssh "export XDG_RUNTIME_DIR=/run/user/\$(id -u) DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/\$(id -u)/bus; nohup setsid systemd-run --user --scope -q --slice=app.slice sh -c 'pkexec /usr/bin/id -u; echo rc=\$?' > /tmp/pk.out 2>&1 < /dev/null &"
    is "hasło administratora dla programu z własnej jednostki" "$(st "s['auth']['shown']")"; key esc; is "…Esc: odmowa" "grep -q rc=126 /tmp/pk.out"
    [ "$(vssh 'pgrep -x kafel')" = "$pid" ] && ok "ta sama sesja" || bad "Kafel uruchomił się ponownie"
    vssh "pkill -f /tmp/gs.p[y]; cat $L" > "$out/session.log"
    grep -aE 'ReferenceError|TypeError|Unable to assign' "$out/session.log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; sudo rm -f /etc/profile.d/00-kafel-test.sh; rm -f ~/.local/share/applications/org.test.Glos.desktop ~/.config/autostart/glos-start.desktop"
    echo "zrzut: $out/1-okno.png"; return $fail
}

# Okno prawdziwego portalu (xdg-desktop-portal-gtk) przypięte do programu, który o nie prosił (xdg_foreign)
portal_parent() {
    setup; start; push
    local out="$V/portal" fail=0 L='~/.local/state/kafel/session.log' pid; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    local W="python3 -c \"import json; print([(w['title'],w['parent'],w['modal'],w['active'],w['frame']) for w in json.load(open('/tmp/kafel-wm.json'))['windows']])\""
    is() { local i; for i in $(seq "${3:-20}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; vssh "$W; cat /tmp/pr.out /tmp/prosba.out"; }
    w() { echo "python3 -c \"import json; s=json.load(open('/tmp/kafel-wm.json')); w=s['windows']; p=[x for x in w if x['title']=='Program']; d=[x for x in w if x['parent']=='Program']; assert $1\""; }
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null"
    tar -C build-host -cf - kafel-proto-test | vssh "tar -C /opt/kafel -xf -"
    session; pid="$(vssh 'pgrep -x kafel')"; key esc; sleep 0.7
    vssh "export XDG_RUNTIME_DIR=/run/user/\$(id -u) WAYLAND_DISPLAY=\$(sed -n 's/.*gniazdo Wayland \([^, ]*\).*/\1/p' $L | tail -1); rm -f /tmp/uchwyt; setsid nohup /opt/kafel/kafel-proto-test foreign-export Program /tmp/uchwyt ${1:-v2} > /tmp/pr.out 2>&1 < /dev/null &"
    is "program oddał uchwyt okna" "[ -s /tmp/uchwyt ]"
    # proces trzyma połączenie, bo portal zamyka okno, gdy proszący się rozłączy
    vssh "cat > /tmp/prosba.py" <<'PY'
import os, time
os.environ['DBUS_SESSION_BUS_ADDRESS'] = f'unix:path=/run/user/{os.getuid()}/bus'
from gi.repository import Gio, GLib
b = Gio.bus_get_sync(Gio.BusType.SESSION, None)
print(b.call_sync('org.freedesktop.portal.Desktop', '/org/freedesktop/portal/desktop', 'org.freedesktop.portal.FileChooser', 'OpenFile',
    GLib.Variant('(ssa{sv})', ('wayland:' + open('/tmp/uchwyt').read(), 'Wybierz plik', {'modal': GLib.Variant('b', True)})), None, 0, 20000, None), flush=True)
time.sleep(60)
PY
    vssh "setsid nohup python3 /tmp/prosba.py > /tmp/prosba.out 2>&1 < /dev/null &"
    is "okno wyboru pliku ma rodzica – program" "$(w "len(d)==1 and d[0]['mapped'] and d[0]['active']")" 50
    sleep 1; shot "$out/okno-pliku.png"
    is "…stoi na nim i nie ma przycisku na pasku" "$(w "s['taskItems']==1 and abs(p[0]['frame']['x']+p[0]['frame']['w']/2-d[0]['frame']['x']-d[0]['frame']['w']/2)<30")" 5
    is "…mieści się nad paskiem zadań" "$(w "d[0]['frame']['y']>=0 and d[0]['frame']['y']+d[0]['frame']['h']<=s['area']['h']")" 5
    vssh "$W"
    key esc; is "Escape zamyka okno, program zostaje aktywny" "$(w "not d and len(w)==1 and p[0]['active']")"
    [ "$(vssh 'pgrep -x kafel')" = "$pid" ] && ok "ta sama sesja" || bad "Kafel uruchomił się ponownie"
    vssh "cat /tmp/prosba.out; pkill -f prosba.p[y]; pkill -f kafel-proto-tes[t]; cat $L" > "$out/session.log"
    grep -aE 'ReferenceError|TypeError|Unable to assign' "$out/session.log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; sudo rm -f /etc/profile.d/00-kafel-test.sh"
    echo "zrzut: $out/okno-pliku.png"; return $fail
}

# Kopia ekranu głównego na drugim (karta vkms): kafel-fb-read czyta z karty, co naprawdę pokazują oba wyjścia
mirror() {
    setup; start; push
    local out="$V/mirror" fail=0 L='~/.local/state/kafel/session.log' a b pid; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-15}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"
        [ -z "$pid" ] || [ "$(vssh 'pgrep -x kafel')" = "$pid" ] || { bad "Kafel nie działa – koniec"; vssh "grep -a kafel: $L | tail -5; coredumpctl list --since -2min --no-legend"; exit 1; }
        vssh "$E show; $(px 500 300); grep -a kafel: $L | tail -5" | cut -c1-300; }
    two_screens || return 1
    vssh "sudo sed -i 's/\$/ KAFEL_TEST_PANEL=Virtual3/' /etc/profile.d/00-kafel-test.sh"        # drugi ekran udaje panel z dotykiem
    local since; since="$(vssh 'date +%s')"
    pid=""; session; local E='python3 /tmp/ekrany.py'; pid="$(vssh 'pgrep -x kafel')"
    px() { echo "sudo /opt/kafel/kafel-fb-read \$(sed -n 's/.*KAFEL_KMS_CARD=\([^ ]*\).*/\1/p' /etc/profile.d/00-kafel-test.sh) $1 $2"; }
    both() { echo "[ \"\$($(px "$1" "$2") | grep -c 'piksel=$3')\" = 2 ]"; }                 # ten sam kolor na obu wyjściach
    same() { echo "[ \"\$($(px "$1" "$2") | sed 's/.*piksel=//' | sort -u | wc -l)\" = 1 ]"; }
    run() { vssh "export XDG_RUNTIME_DIR=/run/user/\$(id -u) WAYLAND_DISPLAY=\$(sed -n 's/.*gniazdo Wayland \([^, ]*\).*/\1/p' $L | tail -1); setsid nohup /opt/kafel/kafel-scanout-test $* > /tmp/sc.out 2>&1 < /dev/null &"; }
    quit() { vssh "pkill -f kafel-scanout-tes[t]"; sleep 0.7; }
    read -r a b < <(vssh "$E show" | head -1 | python3 -c "import json,sys; o=json.load(sys.stdin); o.sort(key=lambda x: x['x']); print(o[0]['name'], o[1]['name'])")
    echo "      ekrany: $a $b"; [ -n "$b" ] || { bad "brak dwóch ekranów"; return 1; }
    key esc; sleep 0.7
    is "odrzucone: główny jako kopia" "! $E set $a,$b $a '' $a" 1
    is "kopia włączona" "$E set $a,$b $a '' $b && $E confirm && $E copies $b && $E lit 2" 3
    is "drugi ekran nie należy do pulpitu" "$E is $a,$b $a '' && false || python3 -c \"import json; assert [x['name'] for x in json.load(open('/tmp/kafel-wm.json'))['screens']] == ['$a']\""
    is "zapisana w ustawieniach" "grep -A3 '\"mirror\"' ~/.config/kafel/system.json | grep -q $b"
    run Obraz XR24 c01040
    is "program na obu ekranach" "$(both 500 300 c01040)"
    key meta_l; sleep 1.2; is "Start na obu ekranach" "$(same 60 60) && $(same 300 400) && ! $(both 500 300 c01040)"; key esc; sleep 0.8
    is "po zamknięciu znów program" "$(both 500 300 c01040)"
    # kursor: na głównym jest osobną płaszczyzną karty, w kopii – częścią obrazu
    W=1024 H=768; click 400 400; sleep 0.6
    is "kursor w kopii" "for y in 403 406 409; do $(px 402 '$y'); done | grep -v 'piksel=c01040' | grep -q piksel="
    click 900 700; sleep 0.6; is "kursor idzie za myszą" "$(both 402 406 c01040)"
    # inne proporcje: pasy po bokach, obraz na środku (1280x720: 960x720 od x=160)
    is "inna rozdzielczość kopii" "$E mode $b 1280 720 60 && $E confirm" 1; sleep 1
    is "obraz na środku" "$(both 700 300 c01040)"
    is "pasy czarne" "$(px 100 300) | grep '1280x720' | grep -q 'piksel=000000'"
    # dotyk na kopii trafia w to, co pod palcem widać: przycisk Start głównego (20,750 -> 179,703 na 1280x720)
    quit; is "przed dotknięciem Start zamknięty" "grep -q '\"start\":false' /tmp/kafel-wm.json"
    mt() { qmp "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[$1]}}" >/dev/null; sleep 0.05; }
    local tx=$(( 179 * 32767 / 1280 )) ty=$(( 703 * 32767 / 720 ))
    mt "{\"type\":\"mtt\",\"data\":{\"type\":\"begin\",\"slot\":0,\"tracking-id\":1,\"axis\":\"x\",\"value\":$tx}},{\"type\":\"mtt\",\"data\":{\"type\":\"data\",\"slot\":0,\"tracking-id\":1,\"axis\":\"x\",\"value\":$tx}},{\"type\":\"mtt\",\"data\":{\"type\":\"data\",\"slot\":0,\"tracking-id\":1,\"axis\":\"y\",\"value\":$ty}},{\"type\":\"btn\",\"data\":{\"down\":true,\"button\":\"touch\"}}"
    mt "{\"type\":\"mtt\",\"data\":{\"type\":\"end\",\"slot\":0,\"tracking-id\":-1,\"axis\":\"x\",\"value\":$tx}},{\"type\":\"btn\",\"data\":{\"down\":false,\"button\":\"touch\"}}"
    is "dotyk na kopii otwiera Start" "grep -q '\"start\":true' /tmp/kafel-wm.json"; key esc; sleep 0.8
    run Obraz XR24 c01040; sleep 1.5
    # kopia obrócona o 90°: panel dalej 1280x720, obraz 720x540 na środku, czyli na panelu 540x720 od x=370
    turn() { vssh "python3 -c \"import json,os; p=os.path.expanduser('~/.config/kafel/system.json'); d=json.load(open(p)); d['display']['rotations']={'$b':$1}; json.dump(d,open(p+'.n','w')); os.replace(p+'.n',p)\""; sleep 2; }
    turn 90; is "kopia obrócona" "$(both 640 300 c01040) && $(px 340 300) | grep 1280x720 | grep -q piksel=000000 && $(px 380 300) | grep 1280x720 | grep -q piksel=c01040"; turn 0
    is "poprzednia rozdzielczość" "$E mode $b 1024 768 60 && $E confirm && sleep 1 && $(both 20 300 c01040)" 1
    key ctrl-alt-f2; sleep 2; key ctrl-alt-f1; sleep 2; is "po zmianie konsoli" "$(both 500 300 c01040) && $E lit 2"
    is "kopia → zwykły ekran: pulpit" "$E set $a,$b $a && sleep 1 && $E is $a,$b $a '' && ! $(both 500 300 c01040) && $E lit 2" 1
    is "zwykły → kopia" "$E set $a,$b $a '' $b && sleep 1 && $(both 500 300 c01040)" 1
    is "zamiana: kopia zostaje głównym" "$E set $a,$b $b '' $a && sleep 1 && $E copies $a && $E lit 2" 1
    is "…obraz na obu" "$(same 60 60) && $(same 500 300)"
    is "kopia → wyłączony" "$E set $a,$b $b $a && sleep 1 && $E lit 1 && $E copies ''" 1
    is "wyłączony → kopia" "$E set $a,$b $b '' $a && sleep 1 && $E lit 2 && $(same 500 300)" 1
    is "seria zmian" "for i in 1 2 3 4 5; do $E set $a,$b $a '' $b && $E set $a,$b $b && $E set $a,$b $b '' $a && $E set $a,$b $a $b || exit 1; done; $E set $a,$b $a '' $b && $E confirm; sleep 1; $E copies $b && $E lit 2 && $(same 500 300)" 1
    vssh 'echo 2 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null'; sleep 3; is "kopia odłączona" "$E is $a $a ''"
    vssh 'echo 1 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null'; sleep 4; is "podłączona znów jest kopią" "$E copies $b && $E lit 2 && $(same 500 300)"
    vssh 'echo 2 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n0/status >/dev/null'; sleep 4; is "odłączony główny: powłoka na dawnej kopii" "$E is $b $b ''"
    vssh 'echo 1 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n0/status >/dev/null'; sleep 4; is "podłączony główny: znów z kopią" "$E copies $b && $E lit 2 && $(same 500 300)"
    [ "$(vssh 'pgrep -x kafel')" = "$pid" ] && ok "ta sama sesja przez cały czas" || bad "Kafel uruchomił się ponownie"
    quit; pid=""; vssh "cat $L" > "$out/session.log"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; rm -f /tmp/kafel-stop $L; sudo systemctl restart getty@tty1"
    is "po zalogowaniu dalej kopia" "grep -q 'gniazdo Wayland' $L && $E copies $b && $E lit 2 && $(same 500 300)" 60
    vssh "$E set $a,$b $a; $E confirm; cat $L" >> "$out/session.log"
    grep -aE 'ReferenceError|TypeError|Unable to assign|Could not|nie udało się utworzyć pow|EGL Error' "$out/session.log" | grep -vE 'page flip.*(Permission denied|Brak uprawnień)' && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; sudo rm -f /etc/profile.d/00-kafel-test.sh"
    vssh "coredumpctl list --since @$since --no-legend 2>/dev/null | grep /kafel" && bad "awaria" || ok "bez awarii, także przy końcu sesji"
    echo "dziennik: $out/session.log"; return $fail
}

# Zamknięta pokrywa z drugim monitorem (karta vkms, pierwszy ekran udaje panel laptopa): panel gaśnie, pulpit przechodzi na
# monitor, po otwarciu wszystko wraca, a zapisany układ ekranów się nie zmienia. Odłączenie monitora: zwykłe działanie pokrywy.
lid_docked() {
    setup; start; push
    local out="$V/lid" fail=0 log='~/.local/state/kafel/session.log' cfg='~/.config/kafel/system.json'; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-15}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; vssh "python3 /tmp/ekrany.py show" | cut -c1-400; }
    two_screens || return 1
    session "" '{"power":{"lockMinutes":0,"blankMinutes":0,"lidAction":"lock"}}'
    local E='python3 /tmp/ekrany.py' a b pid since; since="$(vssh 'date +%s')"
    read -r a b < <(vssh "$E show" | head -1 | python3 -c "import json,sys; o=json.load(sys.stdin); o.sort(key=lambda x: x['x']); print(o[0]['name'], o[1]['name'])")
    echo "      panel: $a, monitor: $b"; [ -n "$b" ] || { bad "brak dwóch ekranów"; return 1; }
    vssh "echo 'export KAFEL_TEST_PANEL=$a' | sudo tee -a /etc/profile.d/00-kafel-test.sh >/dev/null; touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; rm -f /tmp/kafel-stop $log"
    # na innej konsoli pokrywą rządzi logind, a wirtualnych wyjść nie ma za monitor – uśpiłby maszynę (laptop z monitorem: „docked”)
    vssh "sudo mkdir -p /run/systemd/logind.conf.d; printf '[Login]\\nHandleLidSwitch=ignore\\nHandleLidSwitchExternalPower=ignore\\n' | sudo tee /run/systemd/logind.conf.d/kafel-test.conf >/dev/null; sudo systemctl reload systemd-logind"
    lid_device; vssh "sudo systemctl restart getty@tty1"
    is "początek: panel główny, oba świecą" "grep -q 'gniazdo Wayland' $log && $E is $a,$b $a '' && $E lit 2" 60
    pid="$(vssh 'pgrep -x kafel')"
    key esc; sleep 1; key meta_l-r; sleep 1.5; typetext /opt/kafel/kafel-settings; key ret; is "okno na panelu" "$E is $a,$b $a '' $a" 30
    lid 1; is "pokrywa zamknięta: pulpit i okno na monitorze, panel zgaszony" "$E is $b $b '' $b && $E lit 1" 20
    is "…bez blokady i uśpienia" "python3 -c 'import json; s=json.load(open(\"/tmp/kafel-wm.json\")); assert not s[\"locked\"] and not s[\"blanked\"]'" 1
    key meta_l-r; sleep 0.6; is "…skróty dalej działają" "python3 -c 'import json; assert json.load(open(\"/tmp/kafel-wm.json\"))[\"runDialog\"]'" 5; key esc
    key ctrl-alt-f2; sleep 2; key ctrl-alt-f1; sleep 2; is "…po zmianie konsoli panel dalej zgaszony" "$E is $b $b '' $b && $E lit 1"
    is "…w ustawieniach nic się nie zapisało" "! grep -q '\"off\": *\[ *\"\|\"primary\": *\"V' $cfg" 1
    lid 0; is "otwarcie: panel znów główny, okno wraca" "$E is $a,$b $a '' $a && $E lit 2" 20
    # układ zapisany w Ustawieniach: główny monitor; zmieniony i potwierdzony przy zamkniętej pokrywie
    is "monitor główny z Ustawień" "$E set $b,$a $b && $E confirm && sleep 1 && $E is $b,$a $b ''" 3
    lid 1; is "zamknięcie: zostaje sam monitor" "$E is $b $b '' && $E lit 1" 20
    is "układ zmieniony przy zamkniętej pokrywie: panel dalej zgaszony" "$E set $a,$b $a && $E confirm && sleep 1 && $E is $b $b '' && $E lit 1" 1
    is "…a zapisany jest wybrany" "grep -q '\"primary\": \"$a\"' $cfg"
    lid 0; is "…i działa po otwarciu" "$E is $a,$b $a '' && $E lit 2" 20
    # wyłączone w Ustawieniach
    vssh "python3 -c 'import json,os; p=os.path.expanduser(\"$cfg\"); d=json.load(open(p)); d[\"power\"][\"lidScreenOff\"]=False; json.dump(d,open(p,\"w\"))'"; sleep 1
    lid 1; sleep 2; is "wyłącznik w Ustawieniach: panel świeci" "$E is $a,$b $a '' && $E lit 2" 1
    vssh "python3 -c 'import json,os; p=os.path.expanduser(\"$cfg\"); d=json.load(open(p)); d[\"power\"][\"lidScreenOff\"]=True; json.dump(d,open(p,\"w\"))'"
    is "…włączony przy zamkniętej pokrywie działa od razu" "$E is $b $b '' && $E lit 1" 20
    # monitor odłączony przy zamkniętej pokrywie: jak bez monitora (tu: blokada i wygaszenie)
    vssh 'echo 2 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null'
    is "odłączony monitor: blokada i wygaszenie" "python3 -c 'import json; s=json.load(open(\"/tmp/kafel-wm.json\")); assert s[\"locked\"] and s[\"blanked\"]'" 25
    lid 0; is "otwarcie: panel świeci" "$E is $a $a '' && $E lit 1" 20
    vssh 'echo 1 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null'; is "monitor podłączony ponownie" "$E is $a,$b $a '' && $E lit 2" 25
    [ "$(vssh 'pgrep -x kafel')" = "$pid" ] && ok "ta sama sesja przez cały czas" || bad "Kafel uruchomił się ponownie"
    vssh "grep -aE 'ReferenceError|TypeError|Unable to assign|Could not|nie udało się utworzyć pow' $log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    vssh "cat $log" > "$out/session.log"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 3; sudo pkill -f /tmp/[l]id.py; sudo rm -f /run/systemd/logind.conf.d/kafel-test.conf; sudo systemctl reload systemd-logind; sudo rm -f /etc/profile.d/00-kafel-test.sh; rm -f $cfg; ! sudo coredumpctl list --since @$since kafel 2>/dev/null | grep -q kafel" && ok "bez awarii" || bad "awaria Kafla (coredumpctl)"
    echo "dziennik: $out/session.log"; return $fail
}

# Kliknięcie w treść okna na drugim ekranie (karta vkms, dwa okna Qt): klawiatura ma trafić do klikniętego programu od
# razu, bez Alt+Tab. Program potwierdza aktywację z opóźnieniem – stare okno nie może w tym czasie odebrać klawiatury.
screens_focus() {
    setup; start; push
    local out="$V/focus" fail=0 L='~/.local/state/kafel/session.log' W=2048 H=768 t; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    two_screens || return 1
    tar -C build-host -cf - kafel-proto-test | vssh "tar -C /opt/kafel -xf -"
    session; key esc; sleep 0.7
    vssh "cat > /tmp/okna.py" <<'PY'
import json, sys
s = json.load(open('/tmp/kafel-wm.json')); w = {x['title']: x for x in s['windows']}
if len(sys.argv) > 1: f = w[sys.argv[2]]['frame']; print(f['gx'] + 60, f['gy'] + 70)
else: print(' '.join(f"{t}:{x['screen']}{'*' if x['active'] else ''}" for t, x in w.items()))
PY
    program() {   # tytuł x y klawisze – okno otwiera się na ekranie z kursorem
        click "$2" "$3"; sleep 0.3
        vssh "export XDG_RUNTIME_DIR=/run/user/\$(id -u) WAYLAND_DISPLAY=\$(sed -n 's/.*gniazdo Wayland \([^, ]*\).*/\1/p' $L | tail -1); setsid nohup /opt/kafel/kafel-proto-test keys $1 > /tmp/$1.out 2>&1 < /dev/null &"
        for _ in $(seq 20); do vssh "python3 /tmp/okna.py at $1" >/dev/null 2>&1 && break; sleep 0.2; done; sleep 0.4
        [ -z "${4:-}" ] || { key "$4"; sleep 0.6; }
    }
    program Lewe 500 700; program Prawe1 1500 700 meta_l-left; program Prawe2 1500 700 meta_l-right
    echo "      $(vssh 'python3 /tmp/okna.py')"
    local -A at; for t in Lewe Prawe1 Prawe2; do at[$t]="$(vssh "python3 /tmp/okna.py at $t")"; done
    hit() {       # opis tytuł: klawisz „a” po kliknięciu dostaje tylko kliknięty program
        vssh "for t in Lewe Prawe1 Prawe2; do : > /tmp/\$t.out; done"
        click ${at[$2]}; sleep 0.35; key a; sleep 0.25
        local got; got="$(vssh "grep -l '^key 30 1' /tmp/Lewe.out /tmp/Prawe1.out /tmp/Prawe2.out | xargs -rn1 basename -s .out | tr '\n' ' '; python3 /tmp/okna.py")"
        [[ "$got" == "$2 "* && "$got" == *"$2:"*"*"* ]] && ok "$1" || bad "$1 – klawisz dostał: $got"
    }
    for t in 1 2 3; do
        hit "($t) okno na głównym" Lewe
        hit "($t) z głównego na drugi ekran" Prawe1
        hit "($t) z drugiego na główny" Lewe
        hit "($t) z głównego na inne okno drugiego ekranu" Prawe2
        hit "($t) między oknami drugiego ekranu" Prawe1
    done
    # po kliknięciu w pusty pulpit głównego ekranu okno drugiego też dostaje klawiaturę od razu
    click 900 650; sleep 0.4; hit "z pustego pulpitu na drugi ekran" Prawe2
    vssh "cat $L" > "$out/session.log"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; sudo rm -f /etc/profile.d/00-kafel-test.sh"
    return $fail
}

# Układ dwóch ekranów (kolejność, główny, wyłączony) na działającej sesji, karta vkms jak w multi
screens_layout() {
    setup; start; push
    local out="$V/layout" fail=0 card log='~/.local/state/kafel/session.log'; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-15}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; vssh "python3 /tmp/ekrany.py show" | cut -c1-400; }
    two_screens || return 1
    session
    local since; since="$(vssh 'date +%s')"
    local E='python3 /tmp/ekrany.py' a b pid; pid="$(vssh 'pgrep -x kafel')"
    read -r a b < <(vssh "$E show" | head -1 | python3 -c "import json,sys; o=json.load(sys.stdin); o.sort(key=lambda x: x['x']); print(o[0]['name'], o[1]['name'])")
    echo "      ekrany: $a $b"; [ -n "$b" ] || { bad "brak dwóch ekranów"; return 1; }
    is "początek: $a główny" "$E is $a,$b $a '' && $E lit 2"
    key esc; sleep 1; key meta_l-r; sleep 1.5; typetext /opt/kafel/kafel-settings; key ret; sleep 5; key meta_l-shift-right
    is "okno na drugim ekranie" "$E is $a,$b $a '' $b"
    is "kolejność odwrócona" "$E set $b,$a $a && $E is $b,$a $a '' $b" 3
    is "drugi ekran główny, okno zostaje na swoim" "$E set $b,$a $b && sleep 1 && $E is $b,$a $b '' $b && $E lit 2" 3
    is "niepotwierdzony układ nie jest zapisany" "! grep -q '\"primary\": \"$b\"' ~/.config/kafel/system.json" 1
    vssh "$E confirm"; is "potwierdzony zapisany" "grep -q '\"primary\": \"$b\"' ~/.config/kafel/system.json"
    is "okno na ekranie głównym zostaje przy zamianie z powrotem" "$E set $a,$b $a && sleep 1 && $E is $a,$b $a '' $b" 1
    is "bez potwierdzenia wraca poprzedni układ" "$E is $b,$a $b '' $b" 85
    is "drugi ekran wyłączony" "$E set $b,$a $b $a && sleep 1 && $E is $b,$a $b $a $b && $E lit 1" 3
    is "z powrotem włączony" "$E set $b,$a $b && sleep 1 && $E is $b,$a $b '' $b && $E lit 2" 3
    is "wyłączenie ekranu z oknem: okno na główny" "$E set $a,$b $a $b && sleep 1 && $E is $a,$b $a $b $a && $E lit 1" 1
    vssh "$E confirm"; key ctrl-alt-f2; sleep 2; key ctrl-alt-f1; sleep 2
    is "po zmianie konsoli dalej wyłączony" "$E is $a,$b $a $b $a && $E lit 1"
    is "odrzucone: wyłączony główny, nieznany ekran" "! $E set $a,$b $a $a && ! $E set $a,$b Brak-1" 1
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; rm -f /tmp/kafel-stop $log; sudo systemctl restart getty@tty1"
    is "po zalogowaniu układ zapisany" "grep -q 'gniazdo Wayland' $log && $E is $a,$b $a $b && $E lit 1" 60
    pid="$(vssh 'pgrep -x kafel')"
    is "włączenie po zalogowaniu" "$E set $a,$b $a && sleep 1 && $E is $a,$b $a '' && $E lit 2" 3
    is "seria zmian" "for i in 1 2 3 4 5 6; do $E set $b,$a $b && $E set $a,$b $a $b && $E set $a,$b $a || exit 1; done; sleep 1; $E is $a,$b $a '' && $E lit 2" 1
    # to samo z Ustawień: kafelek drugiego ekranu, „Ekran główny”, Zastosuj, Zachowaj (współrzędne w układzie obu ekranów)
    vssh "$E confirm"; key esc; sleep 0.5; W=2048 H=768; click 500 600; sleep 0.5; key esc      # okno otworzy się na ekranie z kursorem
    key meta_l-r; sleep 1; typetext "/opt/kafel/kafel-settings --page display"; key ret; sleep 3; key meta_l-up; sleep 1
    click 712 360; sleep 0.6; click 952 552; sleep 0.6
    for _ in 1 2 3; do click 600 640 wheel-down; done; sleep 0.6; click 382 546        # po zastosowaniu strona wraca na górę, do pytania
    is "Zastosuj układ w Ustawieniach działa od razu" "$E is $a,$b $b '' $a" 10
    sleep 1; click 830 190; sleep 0.5; is "Zachowaj zapisuje układ" "grep -q '\"primary\": \"$b\"' ~/.config/kafel/system.json"
    W=1280 H=800
    # odłączenie ekranu głównego: powłoka przechodzi na drugi; ponowne podłączenie nie kończy sesji
    is "główny na złączu n1" "$E set $a,$b $b && $E confirm && sleep 1 && $E is $a,$b $b ''" 3
    vssh 'echo 2 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null'; sleep 4
    is "odłączony główny: powłoka na pozostałym" "$E is $a $a ''"
    vssh 'echo 1 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null'; sleep 4
    is "podłączony ponownie: dwa ekrany świecą" "$E lit 2 && $E show | grep -q $b"
    is "zapisany ekran główny wraca" "$E is $a,$b $b ''"
    # to samo z ekranem, który był główny przy zalogowaniu (Qt sam robi go głównym po podłączeniu)
    vssh 'echo 2 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n0/status >/dev/null'; sleep 4; is "odłączony drugi: zostaje główny" "$E is $b $b ''"
    vssh 'echo 1 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n0/status >/dev/null'; sleep 4; is "podłączony wraca na swoje miejsce" "$E is $a,$b $b '' && $E lit 2"
    [ "$(vssh 'pgrep -x kafel')" = "$pid" ] && ok "ta sama sesja przez cały czas" || bad "Kafel uruchomił się ponownie"
    vssh "grep -aE 'ReferenceError|TypeError|Unable to assign|Could not|nie udało się utworzyć pow' $log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    vssh "cat $log" > "$out/session.log"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 3; sudo rm -f /etc/profile.d/00-kafel-test.sh; ! sudo coredumpctl list --since @$since kafel 2>/dev/null | grep -q kafel" && ok "bez awarii" || bad "awaria Kafla (coredumpctl)"
    echo "dziennik: $out/session.log"; return $fail
}

# Skala interfejsu na działającej sesji, jeden ekran
live_scale() {
    setup; start; push
    vssh "printf 'export KAFEL_WM_STATE=/tmp/kafel-wm.json\n' | sudo tee /etc/profile.d/00-kafel-test.sh >/dev/null"
    session
    local out="$V/scale" fail=0 log='~/.local/state/kafel/session.log' pid; mkdir -p "$out"; rm -f "$out"/*; pid="$(vssh 'pgrep -x kafel')"
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-15}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; shot "$out/blad-$SECONDS.png"; }
    area() { echo "python3 -c \"import json; s=json.load(open('/tmp/kafel-wm.json')); assert abs(s['screen']['w']-$1)<2 and abs(s['screen']['h']-$2)<2; w=[w for w in s['windows'] if w['mode']=='maximized']; assert not w or abs(w[0]['frame']['w']-$1)<2\""; }
    # tak zapisują Ustawienia: podmiana system.json
    setscale() { vssh "python3 -c \"import json,os; p=os.path.expanduser('~/.config/kafel/system.json'); d=json.load(open(p)) if os.path.exists(p) else {}; d.setdefault('display',{})['scale']=$1; json.dump(d,open(p+'.t','w')); os.replace(p+'.t',p)\"; sed -i 's/^KAFEL_SCALE=.*/KAFEL_SCALE=$1/' ~/.config/kafel/session.env"; }
    key esc; key meta_l-r; sleep 0.8; typetext "/opt/kafel/kafel-settings --page display"; key ret; sleep 3; key meta_l-up; sleep 1; shot "$out/1-100.png"
    is "początek 100%" "$(area 1280 800)"
    setscale 1.5; is "150% od razu, okno zmaksymalizowane dopasowane" "$(area 853 533)"; sleep 1; shot "$out/2-150.png"
    click 1200 700; is "mysz przy 150% tam, gdzie wskazuje" "sudo sh -c 'cat /sys/kernel/debug/dri/*/state' | grep 'crtc-pos=64x64' | grep -qE '\+(1[12][0-9][0-9])\+(6[89][0-9]|70[0-9])'"
    setscale 1.25; is "125%" "$(area 1024 640)"; sleep 1; shot "$out/3-125.png"
    setscale 2.0; is "200%" "$(area 640 400)"; sleep 1; shot "$out/4-200.png"
    setscale 1.0; is "powrót do 100%" "$(area 1280 800)"; sleep 1; click 640 795; sleep 0.3; shot "$out/5-100.png"
    python3 -c "from PIL import Image,ImageChops; import sys; a,b=[Image.open(f).convert('RGB').crop((0,60,1280,700)) for f in sys.argv[1:]]; d=ImageChops.difference(a,b).convert('L').point(lambda v: 255*(v>40)); n=sum(1 for v in d.getdata() if v); print('      różne piksele:',n); sys.exit(0 if n<20000 else 1)" "$out/1-100.png" "$out/5-100.png" && ok "obraz po powrocie jak na początku" || bad "obraz po powrocie inny"
    setscale 1.5; is "ponownie 150%" "$(area 853 533)"
    key meta_l-r; sleep 0.8; typetext "/opt/kafel/kafel-settings --page sound"; key ret; sleep 2; shot "$out/6-nowe.png"
    key ctrl-alt-f2; sleep 2; key ctrl-alt-f1; sleep 2; is "po zmianie konsoli 150%" "$(area 853 533)"
    for s in 1.0 1.75 1.25 2.0 1.0 1.5; do setscale $s; sleep 0.4; done; is "po serii 150%" "$(area 853 533)"
    [ "$(vssh 'pgrep -x kafel')" = "$pid" ] && ok "ta sama sesja przez cały czas" || bad "Kafel uruchomił się ponownie"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; rm -f /tmp/kafel-stop; cp $log /tmp/przed.log; rm -f $log; sudo systemctl restart getty@tty1"
    is "po zalogowaniu 150%" "grep -q 'gniazdo Wayland' $log && $(area 853 533)" 60; sleep 2; shot "$out/7-po-zalogowaniu.png"
    vssh "cat /tmp/przed.log $log | grep -aE 'ReferenceError|TypeError|Unable to assign|Could not|nie udało się utworzyć pow'" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; sudo rm -f /etc/profile.d/00-kafel-test.sh" 2>/dev/null
    echo "zrzuty: $out/"; return $fail
}

# Osobna skala każdego ekranu na działającej sesji (dwa ekrany 1024×768, karta vkms)
screen_scale() {
    setup; start; push
    local out="$V/screen-scale" fail=0 log='~/.local/state/kafel/session.log'; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    is() { local i; for i in $(seq "${3:-15}"); do vssh "$2" >/dev/null 2>&1 && { ok "$1"; return; }; sleep 0.3; done; bad "$1"; vssh "python3 /tmp/skale.py show; grep -a 'skala:\|kursory' $log | tail -3" | cut -c1-500; }
    two_screens || return 1
    vssh "cat > /tmp/skale.py" <<'PY'
import json, os, re, sys
p = os.path.expanduser('~/.config/kafel/system.json'); c = sys.argv[1]
st = lambda: json.load(open('/tmp/kafel-wm.json'))
if c == 'set':          # EKRAN=skala … (tak zapisują Ustawienia: podmiana pliku)
    d = json.load(open(p)) if os.path.exists(p) else {}
    d.setdefault('display', {}).setdefault('scales', {}).update({a.split('=')[0]: float(a.split('=')[1]) for a in sys.argv[2:]})
    json.dump(d, open(p + '.t', 'w')); os.replace(p + '.t', p)
if c == 'is':           # EKRAN=skala … : rozmiar logiczny 1024×768 / skala
    s = {x['name']: x for x in st()['screens']}
    for a in sys.argv[2:]:
        n, k = a.split('='); assert abs(s[n]['w'] - 1024 / float(k)) < 1.5 and abs(s[n]['h'] - 768 / float(k)) < 1.5, s
if c == 'win':          # ekran i szerokość zmaksymalizowanego okna
    w = st()['windows'][0]; assert w['screen'] == sys.argv[2] and abs(w['frame']['w'] - 1024 / float(sys.argv[3])) < 1.5, w
if c == 'pref':         # ostatnia skala ułamkowa podana programowi (×120)
    v = re.findall(r'preferred_scale\((\d+)\)', open('/tmp/klient.log').read()); assert v and v[-1] == str(round(float(sys.argv[2]) * 120)), v
if c == 'cur':          # rozmiar kursora sprzętowego
    v = re.findall(r'kursor w skali (\d+)%', open(os.path.expanduser('~/.local/state/kafel/session.log'), errors='replace').read()); assert v[-1] == sys.argv[2], v
if c == 'show': print({x['name']: (x['w'], x['h']) for x in st()['screens']}, [(w['screen'], w['mode'], w['frame']) for w in st()['windows']])
PY
    session
    local since pid a b E='python3 /tmp/ekrany.py' S='python3 /tmp/skale.py'; since="$(vssh 'date +%s')"; pid="$(vssh 'pgrep -x kafel')"
    read -r a b < <(vssh "$E show" | head -1 | python3 -c "import json,sys; o=json.load(sys.stdin); o.sort(key=lambda x: x['x']); print(o[0]['name'], o[1]['name'])")
    echo "      ekrany: $a $b"; [ -n "$b" ] || { bad "brak dwóch ekranów"; return 1; }
    W=2048 H=768
    is "drugi ekran 150%, pierwszy 100%" "$S set $b=1.5 && sleep 0.7 && $S is $a=1 $b=1.5" 3
    key esc; sleep 0.5; click 500 400; sleep 0.3; key esc
    vssh "export XDG_RUNTIME_DIR=/run/user/\$(id -u) WAYLAND_DISPLAY=\$(sed -n 's/.*gniazdo Wayland \([^, ]*\).*/\1/p' ~/.local/state/kafel/session.log | tail -1) WAYLAND_DEBUG=1 QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/\$(id -u)/bus; setsid nohup /opt/kafel/kafel-settings --page display >/tmp/klient.log 2>&1 </dev/null &"; sleep 3
    key meta_l-up; is "okno na pierwszym w 100%" "$S win $a 1 && $S pref 1"
    key meta_l-shift-right; is "na drugim ekranie: rozmiar i skala programu 150%" "$S win $b 1.5 && $S pref 1.5"
    click 1700 500; sleep 0.3; is "kursor sprzętowy w skali 150%" "$S cur 150"
    is "kursor na drugim ekranie tam, gdzie wskazuje" "sudo sh -c 'cat /sys/kernel/debug/dri/1/state' | grep crtc-pos | grep -qE '\+6[5-7][0-9]\+(4[89][0-9]|50[0-9])'"
    click 500 700; is "z powrotem na pierwszym: 100%" "$S cur 100"
    is "oba ekrany zmienione naraz" "$S set $a=1.5 $b=1.25 && sleep 0.7 && $S is $a=1.5 $b=1.25 && $S win $b 1.25 && $S pref 1.25" 3
    key meta_l-shift-left; is "okno z powrotem na pierwszym w 150%" "$S win $a 1.5 && $S pref 1.5"
    is "zamiana ekranu głównego zachowuje skale i okno" "$E set $a,$b $b && sleep 1 && $S is $a=1.5 $b=1.25 && $S win $a 1.5" 1
    vssh "$E confirm"; is "wyłączony i włączony ekran zachowuje skalę" "$E set $a,$b $b $a && sleep 1 && $S is $b=1.25 && $S win $b 1.25 && $E set $a,$b $b && sleep 1 && $S is $a=1.5 $b=1.25" 1
    vssh "$E confirm; echo 2 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null"; sleep 3; is "odłączony główny: pozostały w swojej skali" "$S is $a=1.5 && $S win $a 1.5"
    vssh 'echo 1 | sudo tee /sys/kernel/config/vkms/kafel/connectors/n1/status >/dev/null'; sleep 4; is "podłączony wraca ze swoją skalą" "$S is $a=1.5 $b=1.25 && $E is $a,$b $b ''"
    [ "$(vssh 'pgrep -x kafel')" = "$pid" ] && ok "ta sama sesja przez cały czas" || bad "Kafel uruchomił się ponownie"
    vssh "cat $log" > "$out/session.log"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; rm -f /tmp/kafel-stop $log; sudo systemctl restart getty@tty1"
    is "po zalogowaniu te same skale" "grep -q 'gniazdo Wayland' $log && $S is $a=1.5 $b=1.25" 60
    vssh "cat $log" >> "$out/session.log"
    grep -aE 'ReferenceError|TypeError|Unable to assign|Could not|nie udało się utworzyć pow' "$out/session.log" && bad "błędy w dzienniku" || ok "dziennik bez błędów"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 3; sudo rm -f /etc/profile.d/00-kafel-test.sh; ! sudo coredumpctl list --since @$since kafel 2>/dev/null | grep -q kafel" && ok "bez awarii" || bad "awaria Kafla (coredumpctl)"
    W=1280 H=800; echo "dziennik: $out/session.log"; return $fail
}

# Monitor odłączony w czasie snu: po wybudzeniu zapalenie ekranu i odłączenie przychodzą naraz. Tu zamiast snu SIGSTOP
# Kafla przy wygaszonym ekranie; na zmianę z odłączaniem świecącego. Żadna klatka nie może trafić na zwolnioną powierzchnię,
# a program na pełnym ekranie ma potem dostawać bufory z powrotem (zawieszony Firefox po wybudzeniu).
unplug() {
    setup; start; push
    local out="$V/unplug" fail=0 L='~/.local/state/kafel/session.log' N=/sys/kernel/config/vkms/kafel/connectors/n1/status i; mkdir -p "$out"; rm -f "$out"/*
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    two_screens || return 1
    vssh "echo 'export KAFEL_TEST_MINUTE_MS=1000' | sudo tee /etc/profile.d/kafel-test.sh >/dev/null"
    session "" '{"power": {"lockMinutes": 0, "blankMinutes": 4}}'
    vssh "sudo rm -f /etc/profile.d/kafel-test.sh"
    local pid n; pid="$(vssh 'pgrep -x kafel')"
    vssh "cat > /opt/kafel/kafel-scanout-test && chmod +x /opt/kafel/kafel-scanout-test" < build-host/kafel-scanout-test
    run() { vssh "export XDG_RUNTIME_DIR=/run/user/\$(id -u) WAYLAND_DISPLAY=\$(sed -n 's/.*gniazdo Wayland \([^, ]*\).*/\1/p' $L | tail -1); setsid nohup /opt/kafel/kafel-scanout-test $* > /tmp/sc.out 2>&1 < /dev/null &"; }
    # bufory wracają: program na głównym ekranie wprost, przez 3 s rysuje i nie czeka
    returns() {
        run Glowny XR24 c01040; sleep 3; vssh "pkill -f kafel-scanout-tes[t]"; sleep 0.5; n="$(vssh 'grep summary /tmp/sc.out')"
        awk '{ sub(/.*klatki=/, ""); f = $1; sub(/.*brak_bufora=/, ""); exit !(f > 60 && $1 <= 5) }' <<< "$n" && ok "$1: $n" || bad "$1: $n"
    }
    key esc; sleep 0.7; returns "przed odłączaniem program dostaje bufory"
    run Drugi XR24 2060a0; sleep 1.5; key meta_l-shift-right; sleep 1        # pełny ekran na odłączanym monitorze
    count() { vssh "grep -c '$1' $L"; }
    until_count() { for _ in $(seq 40); do [ "$(count "$1")" -ge "$2" ] && return 0; sleep 0.3; done; bad "brak w dzienniku ($2×): $1"; return 1; }
    for i in 1 2 3 4; do
        until_count "kafel: ekran wygaszony" $i || break
        vssh "kill -STOP $pid"; key shift; vssh "echo 2 | sudo tee $N >/dev/null; sleep 0.7; kill -CONT $pid"
        until_count "odłączony" $((2 * i - 1)) || break
        sleep 0.5; vssh "echo 1 | sudo tee $N >/dev/null"; key shift; sleep 1.5
        vssh "echo 2 | sudo tee $N >/dev/null"; until_count "odłączony" $((2 * i)) || break
        vssh "echo 1 | sudo tee $N >/dev/null"; sleep 1
    done
    vssh "pkill -f kafel-scanout-tes[t]; echo 2 | sudo tee $N >/dev/null"; key shift; sleep 2; returns "po odłączaniu dalej dostaje bufory"
    vssh "echo 1 | sudo tee $N >/dev/null; cat $L" > "$out/session.log"
    [ "$(grep -c odłączony "$out/session.log")" -ge 8 ] && ok "osiem odłączeń, połowa razem z wybudzeniem" || bad "za mało odłączeń"
    grep -aE 'eglMakeCurrent failed|make context current|Failed to start frame|eglSwapBuffers failed' "$out/session.log" | sort | uniq -c | grep . && bad "klatka na zwolnionej powierzchni" || ok "żadnej klatki na zwolnionej powierzchni"
    [ "$(vssh 'pgrep -x kafel')" = "$pid" ] && ok "ta sama sesja przez cały czas" || bad "Kafel uruchomił się ponownie"
    vssh "touch /tmp/kafel-stop; pkill -TERM -x kafel; sleep 2; sudo rm -f /etc/profile.d/00-kafel-test.sh"
    echo "dziennik: $out/session.log"; return $fail
}

case "${1:-}" in
    setup) setup ;;  start) setup; start ;;  push) push ;;  session) session "${2:-}" ;;  smoke) smoke ;;  smoke-soft) smoke software ;;  sleep) sleep_lock ;;  poweroff) poweroff_lock ;;  power) power_buttons ;;  users) users ;;  wallet) wallet ;;  keys) keys ;;  printers) printers ;;  privacy) privacy ;;  system) system_pages ;;  resolution) resolution ;;  record) record ;;
    stop) "$ENGINE" rm -f kafel-vm >/dev/null ;;
    screencast) screencast ;;  terminal) terminal ;;  remote) remote ;;  kdeconnect) kdeconnect ;;  capture) capture "${2:-}" ;;  rotate) rotate ;;  scanout) scanout ;;  share-screen) share_screen ;;  pointer) pointer ;;  input) input ;;  touch) touch_screen ;;  access) access ;;  reader) reader ;;  restore) restore ;;  crash) crash ;;  restore-screens) restore_screens ;;  time) datetime ;;  polkit) polkit ;;  disks) disks ;;  phone) phone ;;  bluetooth) bluetooth ;;  audio) audio ;;  notes) notes ;;  network) network "${2:-}" ;;  tablet) tablet ;;  cursor) cursor ;;  presentation) presentation ;;  screenshot) screenshot ;;  multi) multi ;;  layout) screens_layout ;;  focus) screens_focus ;;  unplug) unplug ;;  lid) lid_docked ;;  mirror) mirror ;;  global-shortcuts) global_shortcuts ;;  portal-parent) portal_parent "${2:-}" ;;  screen-scale) screen_scale ;;  scale) live_scale ;;  blank) blank "${2:-}" ;;  night) night "${2:-}" ;;
    wheel) for _ in $(seq "${4:-1}"); do click "$2" "$3" wheel-down; done ;;
    shot) shot "$2" ;;  key) key "$2" ;;  type) typetext "$2" ;;  click) click "$2" "$3" ;;  rclick) click "$2" "$3" right ;;
    ssh) shift; vssh "$@" ;;  log) vssh "cat ~/.local/state/kafel/session.log" ;;
    *) sed -n '2,10p' "$0"; exit 2 ;;
esac
