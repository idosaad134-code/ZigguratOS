#!/bin/bash
# Stand-ins for nmcli and pactl, so the WiFi and Sound windows can be tried without real hardware.
R=$1
[ "$2" = offline ] && touch $R/etc/fake-offline
cat > $R/usr/local/bin/nmcli <<'S'
#!/bin/bash
D=/tmp/fakenet; mkdir -p $D; on=$(cat $D/on 2>/dev/null); a="$*"
case $a in
*"-f IN-USE,SIGNAL,SECURITY,SSID dev wifi"*) sleep 0.4
  while IFS='|' read -r sig sec name; do u=' '; [ "$name" = "$on" ] && u='*'; echo "$u:$sig:$sec:${name//:/\\:}"; done <<'L'
82|WPA2|HomeNet
61|WPA2 WPA3|Neighbor_5G
44||Cafe-Guest
38|WPA2|הבית של עידו
35|WPA2 802.1X|Office: staff
12|WPA2|very-long-network-name-from-far-away
61||
L
  ;;
*"IN-USE,SIGNAL dev wifi"*) [ "$on" ] && echo "*:82" ;;
*"TYPE,STATE,CONNECTION dev"*) if [ "$on" ]; then echo "wifi:connected:$on"; else echo "wifi:disconnected:"; fi; echo "loopback:connected (externally):lo" ;;
*"TYPE,STATE dev"*) if [ "$on" ]; then echo "wifi:connected"; else echo "wifi:disconnected"; fi ;;
*"TYPE,NAME con show"*) cat $D/saved 2>/dev/null ;;
*"wifi connect"*) sleep 1.2; name=$6; pw=$8
  if [ "$name" = Cafe-Guest ] || [ "$pw" = sunflower9 ]; then echo "$name" > $D/on; echo "802-11-wireless:$name" >> $D/saved; echo "Device 'wlan0' successfully activated."
  else echo "Error: Connection activation failed: Secrets were required, but not provided."; exit 4; fi ;;
*"con up"*) sleep 0.6; echo "$6" > $D/on ;;
*"con down"*) rm -f $D/on ;;
*"con delete"*) rm -f $D/on $D/saved ;;
*"STATE general"*) if [ -e /etc/fake-offline ] && [ -z "$on" ]; then echo disconnected; else echo connected; fi ;;
*"-f TYPE dev"*) echo wifi; echo loopback ;;
esac
S
cat > $R/usr/local/bin/pactl <<'S'
#!/bin/bash
D=/tmp/fakesound; mkdir -p $D; v() { cat $D/$1 2>/dev/null || echo $2; }
dev() { printf '%s #%s\n\tState: RUNNING\n\tName: %s\n\tDescription: %s\n\tMute: %s\n\tVolume: front-left: 45875 /  %s%% / -9.29 dB\n\tMonitor of Sink: n/a\n\n' "$1" "$2" "$3" "$4" "$(v mute-$3 no)" "$(v vol-$3 $5)"; }
case "$*" in
"list sinks") dev Sink 1 usb-front "USB Audio Front Headphones" 70; dev Sink 2 usb-speakers "USB Audio Speakers" 100; dev Sink 3 hdmi "GeForce RTX 5060 Ti Digital Stereo (HDMI)" 40 ;;
"list sources") dev Source 1 webcam "BP-6510 Mono" 55; printf 'Source #2\n\tName: usb-front.monitor\n\tDescription: Monitor of USB\n\tMute: no\n\tVolume: x / 100%% /\n\tMonitor of Sink: usb-front\n' ;;
info) printf 'Default Sink: %s\nDefault Source: %s\n' "$(v sink usb-front)" "$(v source webcam)" ;;
"get-sink-volume"*) echo "Volume: front-left: 45875 /  $(v vol-$(v sink usb-front) 70)% / -9 dB" ;;
"get-sink-mute"*) echo "Mute: $(v mute-$(v sink usb-front) no)" ;;
set-default-sink*) echo $2 > $D/sink ;;
set-*-volume*) echo ${3%\%} > $D/vol-$2 ;;
set-*-mute*) if [ "$3" = toggle ]; then [ "$(v mute-$2 no)" = no ] && echo yes > $D/mute-$2 || echo no > $D/mute-$2; else echo no > $D/mute-$2; fi ;;
esac
S
chmod 755 $R/usr/local/bin/{nmcli,pactl}
