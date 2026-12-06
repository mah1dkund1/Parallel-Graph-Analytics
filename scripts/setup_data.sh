#!/usr/bin/env bash
# Downloads the benchmark graphs and converts them to the binary cache.
#
#   scripts/setup_data.sh [data-dir] [build-dir]
#
# Needs curl, gzip, tar and a built pga_convert. Re-running skips finished steps.
# The downloads are about 750 MB; converting com-Orkut needs about 4 GB of memory.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
data="${1:-$root/data}"
build="${2:-$root/build}"
convert="$build/pga_convert"
[ -x "$convert" ] || { echo "error: $convert is not built" >&2; exit 1; }
mkdir -p "$data/raw"

fetch() {  # url file
  [ -s "$data/raw/$2" ] && gzip -t "$data/raw/$2" 2>/dev/null && return 0
  echo "downloading $2"
  curl -fL -C - --retry 8 --retry-all-errors -o "$data/raw/$2" "$1"
}

convert_snap() {  # name file [flags...]
  local name=$1 file=$2
  shift 2
  [ -s "$data/$name.bin" ] && { echo "$name.bin exists"; return 0; }
  echo "converting $name"
  gzip -dc "$data/raw/$file" > "$data/raw/$name.txt"
  "$convert" "$data/raw/$name.txt" "$data/$name.bin" --compact --random-weights "$@"
  rm -f "$data/raw/$name.txt"
}

snap=https://snap.stanford.edu/data
fetch "$snap/web-Google.txt.gz" web-Google.txt.gz
fetch "$snap/roadNet-CA.txt.gz" roadNet-CA.txt.gz
fetch "$snap/soc-LiveJournal1.txt.gz" soc-LiveJournal1.txt.gz
fetch "$snap/bigdata/communities/com-orkut.ungraph.txt.gz" com-orkut.ungraph.txt.gz

# SNAP lists directed graphs once per arc and undirected ones once per edge,
# except the road network, which lists both directions.
convert_snap web-Google web-Google.txt.gz
convert_snap roadNet-CA roadNet-CA.txt.gz --undirected
convert_snap soc-LiveJournal1 soc-LiveJournal1.txt.gz
convert_snap com-orkut com-orkut.ungraph.txt.gz --undirected

if [ ! -s "$data/chesapeake.bin" ]; then
  echo "downloading and converting chesapeake"
  curl -fL --retry 8 --retry-all-errors \
    -o "$data/raw/chesapeake.tar.gz" https://suitesparse-collection-website.herokuapp.com/MM/DIMACS10/chesapeake.tar.gz
  tar -xzf "$data/raw/chesapeake.tar.gz" -C "$data/raw"
  "$convert" "$data/raw/chesapeake/chesapeake.mtx" "$data/chesapeake.bin" --random-weights
fi
echo "done: $(ls "$data"/*.bin | wc -l) graphs in $data"
