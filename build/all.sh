#!/bin/bash
# The whole build after the downloads: put together, pack, wrap.   all.sh [fast|best] [output]
set -e
bash /src/build/03-compose.sh | tail -1
bash /src/build/03b-initrd.sh & A=$!
bash /src/build/04-squash.sh ${1:-fast} 2>&1 | tail -1 & B=$!
wait $A; wait $B
bash /src/build/05-iso.sh ${2:-/work/ziggurat.iso}
