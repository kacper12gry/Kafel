#!/bin/bash
# „Telefon” do scripts/test-vm.sh kdeconnect: drugi KDE Connect w osobnej przestrzeni sieci, z własnym HOME i D-Bus.
# Użycie (w maszynie): kdeconnect-phone.sh start | od-nowa | stop | wyslij '{"dx": <5.0>, …}' (słownik GVariant pakietu mousepad)
set -u
P=/tmp/telefon
in_phone() { sudo ip netns exec telefon sudo -u "$USER" env -i PATH="$PATH" HOME=$P USER="$USER" LANG=C.UTF-8 XDG_RUNTIME_DIR=$P/run QT_QPA_PLATFORM=offscreen \
             DBUS_SESSION_BUS_ADDRESS="unix:path=$P/run/bus" "$@"; }
in_pc() { (eval "$(tr '\0' '\n' < "/proc/$(pgrep -x kafel)/environ" | grep -E '^(DBUS_SESSION_BUS_ADDRESS|XDG_RUNTIME_DIR|XDG_CURRENT_DESKTOP|XDG_SESSION_TYPE)=' | sed 's/^/export /')"
           export WAYLAND_DISPLAY="$(basename "$(ls -d "$XDG_RUNTIME_DIR"/kafel-? | head -1)")"; "$@"); }
wait_for() { for _ in $(seq "${2:-40}"); do eval "$1" >/dev/null 2>&1 && return 0; sleep 0.3; done; echo "brak: $1"; return 1; }
case "$1" in
start)
    sudo pkill -x kdeconnectd; wait_for "! pgrep -x kdeconnectd"; sudo systemctl stop firewalld 2>/dev/null
    sudo ip netns del telefon 2>/dev/null; sudo ip link del vkomp 2>/dev/null
    sudo rm -rf "$P"; mkdir -p -m 700 $P/run; rm -rf ~/.config/kdeconnect ~/.local/state/kdeconnect*
    sudo ip netns add telefon; sudo ip link add vkomp type veth peer name vtel netns telefon
    sudo ip addr add 10.77.0.1/24 dev vkomp; sudo ip link set vkomp up
    sudo ip netns exec telefon sh -c 'ip addr add 10.77.0.2/24 dev vtel; ip link set vtel up; ip link set lo up; ip route add default via 10.77.0.1'
    sleep 1
    in_phone nohup dbus-daemon --session --address="unix:path=$P/run/bus" --nofork > $P/dbus.log 2>&1 < /dev/null &
    wait_for "[ -S $P/run/bus ]" || exit 1
    in_pc nohup kdeconnectd > /tmp/kdec-komputer.log 2>&1 < /dev/null &
    in_phone nohup kdeconnectd > $P/kdec.log 2>&1 < /dev/null &
    wait_for "in_pc kdeconnect-cli --id-only -l" ; wait_for "in_phone kdeconnect-cli --id-only -l"
    for _ in $(seq 15); do in_phone kdeconnect-cli --refresh; sleep 1; D="$(in_phone kdeconnect-cli -l --id-only 2>/dev/null | head -n 1)"; [ -n "$D" ] && break; done
    [ -n "$D" ] || { echo "telefon nie widzi komputera"; exit 1; }
    echo "$D" > $P/komputer
    # oba egzemplarze łączą się ze sobą naraz i połączenie bywa zerwane akurat w chwili prośby: ponawiamy
    for _ in $(seq 8); do
        in_phone kdeconnect-cli -d "$D" --pair
        T="$(in_pc kdeconnect-cli -l --id-only 2>/dev/null | head -n 1)"
        if wait_for "in_pc busctl --user get-property org.kde.kdeconnect /modules/kdeconnect/devices/$T org.kde.kdeconnect.device isPairRequestedByPeer | grep -q true" 8; then
            in_pc gdbus call --session -d org.kde.kdeconnect -o "/modules/kdeconnect/devices/$T" -m org.kde.kdeconnect.device.acceptPairing
            wait_for "in_phone kdeconnect-cli -l | grep -q 'paired and reachable'" 10 && break
        fi
        in_phone kdeconnect-cli --refresh; sleep 1
    done
    # wtyczki wczytują się chwilę po sparowaniu, po obu stronach
    wait_for "in_phone busctl --user introspect org.kde.kdeconnect /modules/kdeconnect/devices/$D/remotecontrol | grep -q sendCommand" && sleep 1 && echo sparowane ;;
wyslij)
    in_phone gdbus call --session -d org.kde.kdeconnect -o "/modules/kdeconnect/devices/$(cat $P/komputer)/remotecontrol" \
        -m org.kde.kdeconnect.device.remotecontrol.sendCommand "$2" ;;
od-nowa)     # KDE Connect na komputerze uruchomiony ponownie, jak po zalogowaniu
    in_pc sh -c 'gdbus call --session -d org.freedesktop.DBus -o /org/freedesktop/DBus -m org.freedesktop.DBus.GetConnectionUnixProcessID org.kde.kdeconnect' \
        | grep -o '[0-9]*,' | tr -d , | xargs -r kill; sleep 1
    in_pc nohup kdeconnectd > /tmp/kdec-komputer.log 2>&1 < /dev/null &
    sleep 1; for _ in $(seq 20); do in_phone kdeconnect-cli --refresh; sleep 0.7; in_phone kdeconnect-cli -l | grep -q 'paired and reachable' && sleep 1 && exit 0; done; echo "brak połączenia"; exit 1 ;;
stop) sudo pkill -x kdeconnectd; sudo pkill -f "$P/run/bus"; sudo ip netns del telefon; true ;;
esac
