#!/bin/bash
# Sieci Wi-Fi do testów w maszynie wirtualnej (scripts/test-vm.sh network), jako root: mac80211_hwsim z dwiema kartami –
# pierwszą ma NetworkManager, druga w osobnej przestrzeni sieciowej rozgłasza sieci przez hostapd i daje adresy (dnsmasq).
#   Kafel-WPA2 (haslo-testowe)  Kafel-WPA3 (haslo-wpa3)  Kafel-Otwarta  Kafel-Ukryta (haslo-ukryte)  Kafel-Firma (PEAP/TTLS: jan / tajne, TLS)
# Do tego serwer WireGuard 10.9.0.1 i OpenVPN 10.8.0.1 (anna / sekret) pod adresem 192.168.77.1.
set -e; umask 077
L=/tmp/wifi-lab; mkdir -p $L; cd $L
pkill -x hostapd || true; pkill -F $L/dnsmasq.pid 2>/dev/null || true
ip netns del lab 2>/dev/null || true
modprobe -r mac80211_hwsim 2>/dev/null || true
modprobe mac80211_hwsim radios=2; sleep 1
ip netns add lab
iw phy "$(iw dev wlan1 info | awk '/wiphy/{print "phy"$2}')" set netns name lab
if [ ! -f server.pem ]; then
    openssl req -x509 -newkey rsa:2048 -nodes -days 3650 -subj "/CN=Kafel Test CA" -keyout ca.key -out ca.pem -addext basicConstraints=critical,CA:TRUE 2>/dev/null
    for n in server:radius.kafel.test client:jan; do
        openssl req -newkey rsa:2048 -nodes -subj "/CN=${n#*:}" -keyout "${n%:*}.key" -out r.csr 2>/dev/null
        openssl x509 -req -in r.csr -CA ca.pem -CAkey ca.key -CAcreateserial -days 3650 -out "${n%:*}.pem" -extfile <(echo "subjectAltName=DNS:${n#*:}"; echo "extendedKeyUsage=serverAuth,clientAuth"; echo "keyUsage=digitalSignature,keyEncipherment") 2>/dev/null
    done
    openssl pkcs12 -export -inkey client.key -in client.pem -passout pass:p12haslo -out client.p12
    chmod 644 client.p12 ca.pem
fi
cat > users <<'U'
*   PEAP,TTLS,TLS
"jan"   MSCHAPV2,TTLS-PAP,TTLS-MSCHAPV2   "tajne"   [2]
U
bss() { echo; echo "bss=wlan1_$1"; echo "ssid=$2"; echo "bridge=br0"; }
{ cat <<C
interface=wlan1
driver=nl80211
bridge=br0
hw_mode=g
channel=1
ssid=Kafel-WPA2
wpa=2
wpa_key_mgmt=WPA-PSK
rsn_pairwise=CCMP
wpa_passphrase=haslo-testowe
C
  bss 1 Kafel-WPA3; printf 'wpa=2\nwpa_key_mgmt=SAE\nrsn_pairwise=CCMP\nieee80211w=2\nsae_password=haslo-wpa3\n'
  bss 2 Kafel-Otwarta
  bss 3 Kafel-Ukryta; printf 'ignore_broadcast_ssid=1\nwpa=2\nwpa_key_mgmt=WPA-PSK\nrsn_pairwise=CCMP\nwpa_passphrase=haslo-ukryte\n'
  bss 4 Kafel-Firma; printf 'wpa=2\nwpa_key_mgmt=WPA-EAP\nrsn_pairwise=CCMP\nieee8021x=1\neap_server=1\neap_user_file=%s/users\nca_cert=%s/ca.pem\nserver_cert=%s/server.pem\nprivate_key=%s/server.key\n' $L $L $L $L
} > hostapd.conf
N="ip netns exec lab"
$N ip link set wlan1 down; $N ip link set wlan1 address 02:00:00:00:10:00     # kolejne sieci dostają adresy z tego bloku
$N ip link set lo up; $N ip link add br0 type bridge; $N ip addr add 192.168.77.1/24 dev br0; $N ip link set br0 up
$N hostapd -B hostapd.conf > hostapd.log 2>&1 || { cat hostapd.log; exit 1; }
$N dnsmasq --pid-file=$L/dnsmasq.pid --interface=br0 --bind-interfaces --dhcp-range=192.168.77.50,192.168.77.99,1h --dhcp-option=3 --no-resolv --no-hosts --address=/kafel.test/192.168.77.1
# serwer WireGuard
[ -f wg.server ] || { wg genkey > wg.server; wg genkey > wg.client; wg genpsk > wg.psk; }
$N ip link add wg0 type wireguard
$N wg set wg0 listen-port 51820 private-key wg.server peer "$(wg pubkey < wg.client)" preshared-key wg.psk allowed-ips 10.9.0.2/32
$N ip addr add 10.9.0.1/24 dev wg0; $N ip link set wg0 up
cat > praca.conf <<C
[Interface]
PrivateKey = $(cat wg.client)
Address = 10.9.0.2/32
[Peer]
PublicKey = $(wg pubkey < wg.server)
PresharedKey = $(cat wg.psk)
Endpoint = 192.168.77.1:51820
AllowedIPs = 10.9.0.0/24
C
chmod 644 praca.conf
# serwer OpenVPN: hasło (anna / sekret), bez certyfikatu użytkownika
printf '#!/bin/sh\n[ "$(cat "$1" | tr "\\n" :)" = "anna:sekret:" ]\n' > ovpn-auth; chmod 755 ovpn-auth
pkill -F $L/ovpn.pid 2>/dev/null || true
if command -v openvpn >/dev/null; then
    chcon -t openvpn_unconfined_script_exec_t ovpn-auth 2>/dev/null || true
    $N openvpn --daemon --writepid $L/ovpn.pid --log $L/ovpn.log --dev tun --topology subnet --server 10.8.0.0 255.255.255.0 --ca $L/ca.pem --cert $L/server.pem --key $L/server.key --dh none \
        --verify-client-cert none --username-as-common-name --script-security 2 --auth-user-pass-verify $L/ovpn-auth via-file --tmp-dir $L --keepalive 5 20
fi
{ printf 'client\ndev tun\nproto udp\nremote 192.168.77.1 1194\nauth-user-pass\nremote-cert-tls server\nroute-nopull\n<ca>\n'; cat ca.pem; echo '</ca>'; } > biuro.ovpn
chmod 644 biuro.ovpn
echo gotowe
