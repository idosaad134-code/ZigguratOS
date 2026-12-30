#!/bin/bash
# Puts several screenshot areas on one page: sheet.sh out.png  file:WxH+X+Y ...
out=$1; shift; i=0; args=()
for a in "$@"; do convert /src/shots/${a%%:*}.png -crop ${a#*:} +repage /tmp/c$i.png; args+=(/tmp/c$i.png); i=$((i+1)); done
montage "${args[@]}" -tile ${TILE:-2x} -geometry +8+8 -background '#444' /src/shots/$out
