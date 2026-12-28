#!/bin/bash
# „Drugi komputer” do scripts/test-vm.sh capture: Input Leap jako klient na Xvfb, z terminalem zapisującym to, co wpisano.
# Użycie (w maszynie): second-computer.sh start [deskflow] | serwer [deskflow] | wskaznik | tekst | stop
# Z „deskflow” na komputerze z Kaflem działa serwer Deskflow (ten sam protokół barrier), drugi komputer zostaje przy Input Leap.
set -u
P=/tmp/drugi; X=:50
case "$1" in
start)
    "$0" stop; rm -rf $P; mkdir -p $P/k $P/s
    printf 'section: screens\n  komputer:\n  drugi:\nend\nsection: links\n  komputer:\n    right = drugi\n  drugi:\n    left = komputer\nend\n' > $P/conf
    nohup Xvfb $X -screen 0 1000x700x24 > $P/x.log 2>&1 < /dev/null &
    for _ in $(seq 30); do DISPLAY=$X xdotool getmouselocation >/dev/null 2>&1 && break; sleep 0.2; done
    DISPLAY=$X nohup xterm -geometry 200x60+0+0 -e "cat > $P/tekst" > /dev/null 2>&1 < /dev/null &
    [ "${2:-}" = deskflow ] && sed -i '1,/^end$/d' $P/conf        # Deskflow ma ekrany w swoich ustawieniach
    "$0" serwer "${2:-}"
    nohup input-leapc -f --no-tray --use-x11 --display $X --disable-crypto -n drugi --profile-dir $P/k 127.0.0.1 > $P/klient.log 2>&1 < /dev/null & ;;
serwer)       # (ponownie) program na komputerze z Kaflem
    pkill -x input-leaps; pkill -x deskflow-core; sleep 0.5
    (eval "$(tr '\0' '\n' < "/proc/$(pgrep -x kafel)/environ" | grep -E '^(DBUS_SESSION_BUS_ADDRESS|XDG_RUNTIME_DIR|XDG_CURRENT_DESKTOP|XDG_SESSION_TYPE)=' | sed 's/^/export /')"
     export WAYLAND_DISPLAY="$(basename "$(ls -d "$XDG_RUNTIME_DIR"/kafel-? | head -1)")"
     if [ "${2:-}" = deskflow ]; then
         [ -s $P/deskflow.conf ] || printf '[core]\ncoreMode=2\ncomputerName=komputer\ninterface=127.0.0.1\n[log]\nlevel=DEBUG1\n[security]\ntlsEnabled=false\n[server]\nexternalConfig=true\nexternalConfigFile=%s\nprotocol=barrier\n[computer_komputer]\nname=komputer\n[computer_drugi]\nname=drugi\n' $P/conf > $P/deskflow.conf
         exec nohup deskflow-core --new-instance -s $P/deskflow.conf server > $P/serwer.log 2>&1 < /dev/null
     fi
     exec nohup input-leaps -f --no-tray --use-ei --disable-crypto -n komputer -c $P/conf -a 127.0.0.1 -d DEBUG1 --profile-dir $P/s > $P/serwer.log 2>&1 < /dev/null) & ;;
wskaznik) DISPLAY=$X xdotool getmouselocation ;;
tekst) cat $P/tekst ;;
stop) pkill -x input-leaps; pkill -x deskflow-core; pkill -x input-leapc; pkill -f "Xvfb $X"; sleep 0.3 ;;
esac
