#!/bin/bash
# Turns every folder in market/src into a package and writes the list that the Tablet Market shows.
# Runs inside the tools folder:  ./run.sh bash /src/market/build.sh
set -e
cd "$(dirname "$(realpath "$0")")"
rm -f ./*.zpk; { echo "release: ${1:-2.0}"; echo "note: $(cat release-note.txt 2>/dev/null)"; echo; } > index.txt
for d in src/*/; do
    n=$(sed -n 's/^name: //p' $d/pkg.txt); v=$(sed -n 's/^version: //p' $d/pkg.txt); f=$n-$v.zpk
    find $d -exec touch -d '2026-12-30 12:00 UTC' {} +
    # the same content always gives the same file
    (cd $d && find pkg.txt files -type f | LC_ALL=C sort | tar --format=ustar --owner=0 --group=0 --numeric-owner --mode=644 --mtime='2026-12-30 12:00 UTC' -cf - -T -) | zstd -19 -q -o $f
    grep -v '^run: ' $d/pkg.txt >> index.txt
    printf 'file: %s\nsha256: %s\nsize: %s\n\n' "$f" "$(sha256sum $f | cut -d' ' -f1)" "$(stat -c%s $f | awk '{ printf ($1 < 1e6 ? "%d KB" : "%.1f MB"), ($1 < 1e6 ? $1 / 1024 + 1 : $1 / 1048576) }')" >> index.txt
done
cat ubuntu.txt >> index.txt
echo "$(grep -c '^name: ' index.txt) things in the market"
