#!/bin/bash
# Przetrwanie awarii (src/guard, src/recovery.*, qml/WindowRestore.qml): prawdziwy kafel-session w trybie headless, w izolacji
# (osobny HOME i XDG_RUNTIME_DIR, prywatny D-Bus) – nie rusza działającego pulpitu. Scenariusze działają równolegle, każdy
# w swoim katalogu; całość trwa ok. pół minuty.
# Użycie: scripts/test-crash.sh [guard|windows|lock|loop|autostart|query …]    (bez nazw: wszystkie)
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
B="$PWD/build-host"
[ -x "$B/kafel-guard" ] && [ -f "$B/kafel-session" ] || { echo "uruchom scripts/build-host.sh"; exit 1; }
if [ "${1:-}" != --one ]; then
    OUT="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-crash.XXXXXX")" || exit 1
    trap '[ -n "${KAFEL_KEEP:-}" ] && cp "$OUT"/* "$KAFEL_KEEP"/; rm -rf "$OUT"' EXIT       # KAFEL_KEEP=katalog: zostaw dzienniki
    [ $# -gt 0 ] || set -- guard windows lock loop autostart query
    for s in "$@"; do "$0" --one "$s" "$OUT/$s.log" > "$OUT/$s.out" 2>&1 & done
    wait
    fail=0
    for s in "$@"; do
        echo "== $s"; cat "$OUT/$s.out"
        grep -q "^OK" "$OUT/$s.out" && ! grep -q "^BŁĄD" "$OUT/$s.out" || { fail=1; echo "--- dziennik sesji"; tail -25 "$OUT/$s.log" 2>/dev/null; }
    done
    exit $fail
fi

S="$2"; KEEP="$3"
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kc.XXXXXX")" || exit 1; chmod 700 "$RUN"
ours() { for p in $(pgrep -u "$(id -u)"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
LOG="$RUN/home/.local/state/kafel/session.log"
cleanup() { cp "$LOG" "$KEEP" 2>/dev/null; kill -9 $(ours) 2>/dev/null; sleep 0.2; rm -rf "$RUN"; }
trap cleanup EXIT
ok() { echo "OK    $1"; }
bad() { echo "BŁĄD  $1"; }
is() { if eval "$2"; then ok "$1"; else bad "$1"; fi; }                        # od razu
soon() { local i; for i in $(seq "${3:-80}"); do eval "$2" && { ok "$1"; return 0; }; sleep 0.1; done; bad "$1"; return 1; }

mkdir -p "$RUN/home/.config/autostart" "$RUN/home/.config/kafel" "$RUN/home/.local/share/applications" "$RUN/xdg"
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" XDG_CONFIG_DIRS="$RUN/xdg"
export KAFEL_SKIP_AGENT=1 KAFEL_SESSION_MODE=headless KAFEL_WM_STATE="$RUN/state.json" KAFEL_XWAYLAND=0
# tryb bezpieczny pomija autostart i migawkę wyglądu – tylko tam, gdzie ich nie sprawdzamy
case "$S" in lock|query) export KAFEL_SAFE_POWER=1 ;; esac
unset PAM_KWALLET5_LOGIN WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS XDG_SESSION_ID XDG_CURRENT_DESKTOP XDG_SESSION_DESKTOP XDG_STATE_HOME XDG_DATA_HOME QT_WAYLAND_RECONNECT

if [ "$S" = guard ]; then       # sam strażnik, z atrapami w miejscu Kafla
    G="$B/kafel-guard"
    "$G" /bin/false; is "pierwszy start pada od razu: kod dla skryptu sesji, bez ponawiania" "[ $? = 1 ]"
    "$G" /bin/true; is "zwykły koniec: kod 0" "[ $? = 0 ]"
    is "po końcu nie zostaje gniazdo, blokada ani stan" "[ -z \"\$(ls -A $RUN | grep '^kafel-')\" ]"
    : > "$RUN/kafel-0.lock"; : > "$RUN/kafel-0"
    "$G" /bin/sh -c 'echo "$KAFEL_SOCKET" > "$XDG_RUNTIME_DIR/name"'; is "gniazdo po zabitym procesie przejęte" "[ \"$(cat "$RUN/name")\" = kafel-0 ]"
    ( flock 9; exec sleep 20 ) 9> "$RUN/kafel-0.lock" & sleep 0.3
    "$G" /bin/sh -c 'echo "$KAFEL_SOCKET" > "$XDG_RUNTIME_DIR/name"'; is "zajęte gniazdo pominięte" "[ \"$(cat "$RUN/name")\" = kafel-1 ]"
    KAFEL_NO_RECOVERY=1 "$G" /bin/sh -c 'echo "[$KAFEL_SOCKET]" > "$XDG_RUNTIME_DIR/name"'; is "KAFEL_NO_RECOVERY=1: Kafel wprost, bez strażnika" "[ \"$(cat "$RUN/name")\" = '[]' ]"
    # prośba o koniec, zanim Kafel ustawił obsługę sygnałów (tu: atrapa bez niej)
    printf '#!/bin/bash\necho x >> "$XDG_RUNTIME_DIR/terms"; sleep 5.3; kill -TERM $$\n' > "$RUN/term.sh"; chmod +x "$RUN/term.sh"
    "$G" "$RUN/term.sh"; is "Kafel zabity SIGTERM-em nie wraca" "[ \$(wc -l < $RUN/terms) = 1 ]"
    # koniec sesji zgłoszony potokiem, potem awaria: bez wznawiania
    printf '#!/bin/bash\necho x >> "$XDG_RUNTIME_DIR/starts"; sleep 5.3; printf E >&"$KAFEL_GUARD_FD"; kill -SEGV $$\n' > "$RUN/end.sh"; chmod +x "$RUN/end.sh"
    "$G" "$RUN/end.sh"; r=$?; is "awaria w trakcie wylogowania: koniec, kod 0" "[ $r = 0 ] && [ \$(wc -l < $RUN/starts) = 1 ]"
    printf '#!/bin/bash\necho $$ > "$XDG_RUNTIME_DIR/child"; exec sleep 30\n' > "$RUN/long.sh"; chmod +x "$RUN/long.sh"
    "$G" "$RUN/long.sh" & g=$!; soon "strażnik uruchamia program" "[ -s $RUN/child ]"; kill -TERM $g; wait $g; r=$?
    is "SIGTERM trafia do Kafla i kończy sesję" "[ $r = 0 ] && ! kill -0 $(cat "$RUN/child") 2>/dev/null"
    "$G" "$RUN/long.sh" & g=$!; sleep 0.5; kill -KILL $g; soon "zabity strażnik: Kafel dostaje SIGTERM" "! kill -0 $(cat "$RUN/child") 2>/dev/null"
    exit
fi

app() { printf '[Desktop Entry]\nType=Application\nName=%s\nExec=%s\n' "$2" "$3" > "$RUN/home/.local/share/applications/$1.desktop"; }
app kafel-settings Ustawienia "$B/kafel-settings"
app zenity Zenity "zenity --info --text=Proba --title=Proba"
sed -e "s|^KAFEL_BIN=.*|KAFEL_BIN=\"$B/kafel\"|" "$B/kafel-session" > "$RUN/kafel-session"; chmod +x "$RUN/kafel-session"
echo '{}' > "$XDG_CONFIG_HOME/kafel/system.json"
st() { python3 -c 'import json,sys; s=json.load(open(sys.argv[1])); W={w["title"].split(":")[0].split(" –")[0]: w for w in s["windows"]}; print(eval(sys.argv[2]))' "$RUN/state.json" "$1" 2>/dev/null; }
pid_of() { for p in $(ours); do [ "$(tr '\0' ' ' < /proc/$p/cmdline 2>/dev/null | cut -d' ' -f1 | sed 's|.*/||')" = "$1" ] && echo "$p"; done; }
kafel() { for p in $(ours); do [ "$(readlink /proc/$p/exe)" = "$B/kafel" ] && [ "$(cut -d' ' -f4 /proc/$p/stat)" = "$GUARDPID" ] && echo "$p"; done; }
begin() {
    ( exec "$RUN/kafel-session" ) >/dev/null 2>&1 & SESSION=$!
    soon "sesja działa" "[ -s $RUN/state.json ]" 150 || exit
    GUARDPID="$(pid_of kafel-guard)"; K="$(kafel)"
}
crash() {       # $1 = sygnał; czeka na następcę
    local old="$K"; rm -f "$RUN/state.json"; kill "-$1" "$old"
    soon "po awarii ($1) Kafel wstaje sam" "[ -s $RUN/state.json ]" 200 || return 1
    K="$(kafel)"; is "to nowy proces na tym samym gnieździe" "[ -n \"$K\" ] && [ '$K' != '$old' ] && [ -S $RUN/kafel-0 ] && [ ! -e $RUN/kafel-1 ]"
}
over() { soon "sesja się kończy" "! kill -0 $SESSION 2>/dev/null" "${1:-100}"; }
qmlok() { grep -E "TypeError|ReferenceError|Cannot assign|Unable to assign|Binding loop" "$LOG" && bad "błędy QML w dzienniku" || ok "dziennik bez błędów QML"; }

case "$S" in
windows)
    export KAFEL_SELFTEST="run:$B/kafel-settings@800;snap:left@7000;run:zenity --info --text=Proba --title=Proba@7600"
    [ -n "$(command -v xwayland-satellite)" ] && export KAFEL_XWAYLAND=1
    begin
    soon "dwa okna: Qt i GTK" "[ \"\$(st 'len([w for w in s[\"windows\"] if w[\"mapped\"]])')\" = 2 ]" 120
    sleep 1.5; cp "$RUN/state.json" "$KEEP.state"
    frame="$(st 'W["Ustawienia"]["frame"], W["Ustawienia"]["zone"]')"; gtk="$(st 'W["Proba"]["frame"]')"; qt="$(pid_of kafel-settings)"; z="$(pid_of zenity)"
    is "położenie obu okien znane" "[ -n \"$frame\" ] && [ -n \"$gtk\" ]"     # puste napisy też byłyby „takie same”
    is "okno Qt przyciągnięte do lewej" "[[ \"$frame\" == *left* ]]"
    grep -q "Proba\|Ustawienia" "$RUN/kafel-0.recovery" && bad "tytuły okien w pliku stanu" || ok "stan bez tytułów okien"
    is "stan tylko dla właściciela" "[ \$(stat -c %a $RUN/kafel-0.recovery) = 600 ]"
    x="$(grep -o 'ekran :[0-9]*' "$LOG" | tail -1)"
    crash KILL || exit
    soon "program Qt przeżył (ten sam proces) i ma okno na dawnym miejscu" "[ \"\$(st 'W[\"Ustawienia\"][\"frame\"], W[\"Ustawienia\"][\"zone\"]')\" = \"$frame\" ] && [ '$(pid_of kafel-settings)' = '$qt' ]"
    soon "program GTK uruchomiony od nowa na dawnym miejscu" "[ \"\$(st 'W[\"Proba\"][\"frame\"]')\" = \"$gtk\" ]" 120
    is "…jeden, w nowym procesie" "[ \$(pid_of zenity | wc -l) = 1 ] && [ \"\$(pid_of zenity)\" != '$z' ]"
    is "ekran nie jest zablokowany" "[ \"\$(st 's[\"locked\"]')\" = False ]"
    is "użytkownik dowiaduje się o awarii" "st 's[\"toastTexts\"]+[n[\"summary\"] for n in s[\"notes\"]]' | grep -q 'po awarii'"
    [ -z "$x" ] || is "programy X11: ten sam ekran ($x)" "[ \"\$(grep -o 'ekran :[0-9]*' $LOG | tail -1)\" = '$x' ]"
    sleep 1; crash ABRT || exit          # druga awaria zaraz po pierwszej
    soon "druga awaria z rzędu: program Qt dalej działa" "[ \"\$(st 'W[\"Ustawienia\"][\"frame\"], W[\"Ustawienia\"][\"zone\"]')\" = \"$frame\" ] && [ '$(pid_of kafel-settings)' = '$qt' ]"
    sleep 3.5; is "…ale zamkniętych programów nie uruchamiamy" "[ -z \"\$(pid_of zenity)\" ]"
    qmlok
    kill -TERM "$K"; over
    is "po wylogowaniu nie zostają programy" "[ -z \"\$(pid_of kafel-settings)\" ]"
    is "…ani gniazdo i stan" "[ -z \"\$(ls $RUN | grep '^kafel-[0-9]')\" ]"
    is "wspólny wygląd przywrócony raz, na końcu" "[ \$(grep -c 'przywrócono ustawienia sprzed sesji' $LOG) = 1 ] && [ ! -e $RUN/home/.local/state/kafel/shared-appearance.json ]" ;;
lock)
    export KAFEL_SELFTEST="do:lock@1000"
    begin; soon "ekran zablokowany" "[ \"\$(st 's[\"locked\"]')\" = True ]"; sleep 5
    crash KILL || exit
    # pierwszy zapisany stan następcy, nie dopiero któryś z kolei: pulpit nie może mignąć
    is "po awarii ekran dalej zablokowany" "[ \"\$(st 's[\"locked\"]')\" = True ]"
    unset KAFEL_SELFTEST; sleep 0.7; is "…i tak zapisany dla następnego" "grep -q '\"locked\":true' $RUN/kafel-0.recovery"
    qmlok; kill -TERM "$K"; over; rm -f "$RUN/state.json"
    begin; sleep 5; is "nowa sesja odblokowana" "[ \"\$(st 's[\"locked\"]')\" = False ]"
    chmod 500 "$RUN"; chmod 700 "$RUN"; echo '{"locked":' > "$RUN/kafel-0.recovery"
    crash KILL || exit
    is "uszkodzony stan: Kafel pyta o hasło" "[ \"\$(st 's[\"locked\"]')\" = True ]"
    kill -TERM "$K"; over ;;
loop)
    begin; sleep 5
    for i in 1 2 3; do crash KILL || exit; done
    kill -KILL "$K"; over
    is "czwarta awaria z rzędu kończy sesję (powrót do ekranu logowania)" "grep -q 'pada w kółko' $LOG && grep -q 'kafel-session: koniec' $LOG"
    is "wspólny wygląd przywrócony" "[ ! -e $RUN/home/.local/state/kafel/shared-appearance.json ]" ;;
autostart)
    e() { printf '[Desktop Entry]\nType=Application\nName=%s\nExec=%s\n' "$1" "$2" > "$RUN/home/.config/autostart/$1.desktop"; }
    printf '#!/bin/sh\necho x >> %s/once\n' "$RUN" > "$RUN/once.sh"; printf '#!/bin/sh\necho x >> %s/daemon; exec sleep 300\n' "$RUN" > "$RUN/daemon.sh"; chmod +x "$RUN"/*.sh
    e once "$RUN/once.sh"; e daemon "$RUN/daemon.sh"; e zenity "zenity --info --text=Proba --title=Proba"
    begin; soon "program z autostartu ma okno" "[ \"\$(st 'len(s[\"windows\"])')\" = 1 ]"; sleep 4
    crash KILL || exit
    soon "program z autostartu, który padł, wraca" "[ \"\$(st 'len(s[\"windows\"])')\" = 1 ]" 100
    sleep 4; is "…tylko raz" "[ \$(pid_of zenity | wc -l) = 1 ] && [ \"\$(st 'len(s[\"windows\"])')\" = 1 ]"
    is "skrypt, który zrobił swoje, nie działa drugi raz" "[ \$(wc -l < $RUN/once) = 1 ]"
    is "program bez okna przeżył i nie ma drugiego" "[ \$(wc -l < $RUN/daemon) = 1 ]"
    kill -TERM "$K"; over
    is "wylogowanie kończy też program sprzed awarii" "[ -z \"\$(pid_of sleep)\" ]" ;;
query)          # portal CreateMonitor przy końcu sesji: zapowiedź, sekunda na odpowiedź, koniec
    export KAFEL_SELFTEST="power:logout@6000"
    begin; pid="$(kafel)"; bus="$(tr '\0' '\n' < /proc/$pid/environ | sed -n 's/^DBUS_SESSION_BUS_ADDRESS=//p')"
    DBUS_SESSION_BUS_ADDRESS="$bus" python3 - <<'PY'
import os, time
from gi.repository import Gio, GLib
F = Gio.DBusConnectionFlags
c = Gio.DBusConnection.new_for_address_sync(os.environ["DBUS_SESSION_BUS_ADDRESS"], F.AUTHENTICATION_CLIENT | F.MESSAGE_BUS_CONNECTION, None, None)
D, P, I = "org.freedesktop.impl.portal.desktop.kafel", "/org/freedesktop/portal/desktop", "org.freedesktop.impl.portal.Inhibit"
s = P + "/session/1_1/koniec"
seen = []
def call(m, sig, a): return c.call_sync(D, P, I, m, GLib.Variant(sig, a), None, 0, 3000, None)
def on(c, snd, p, i, n, args):
    st = args.unpack()[1]["session-state"]; seen.append((st, time.time()))
    if st == 2: GLib.timeout_add(400, lambda: call("QueryEndResponse", "(o)", (s,)) and False)
    if st == 3: loop.quit()
c.signal_subscribe(None, I, "StateChanged", P, None, 0, on)
loop = GLib.MainLoop(); call("CreateMonitor", "(ooss)", (P + "/request/1_1/k", s, "org.test.Koniec", ""))
GLib.timeout_add(12000, loop.quit); loop.run()
order = [x[0] for x in seen]
print(("OK    " if order == [1, 2, 3] else "BŁĄD  ") + f"stany sesji po kolei: trwa, zapowiedź końca, koniec {order}")
gap = seen[-1][1] - seen[-2][1] if len(seen) > 1 else -1
print(("OK    " if 0.35 <= gap <= 0.95 else "BŁĄD  ") + f"Kafel czeka na odpowiedź, ale nie dłużej, niż trzeba ({gap:.2f} s)")
PY
    over; is "wylogowanie to nie awaria" "! grep -q 'awaria Kafla' $LOG" ;;
*) bad "nieznany scenariusz: $S" ;;
esac
