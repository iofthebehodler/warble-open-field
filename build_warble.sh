#!/bin/bash
set -euo pipefail
sdk="${1:?Usage: bash build_warble.sh /path/to/open-field}"
here="$(cd "$(dirname "$0")" && pwd)"
cd "$sdk"
test -f module/build_r6e_card.h
test -f tools/pack_build.py
test -f profiles/op1f-1.7.3.json
dest=examples/warble
out=out/warble.pack
mkdir -p "$dest" out
stage="$(mktemp -d out/.warble-build.XXXXXX)"
trap 'rm -rf "$stage"' EXIT
candidate="$stage/warble.pack"
cp "$here/$dest/"{warble.cpp,sine.h,recipe.json,warble.svg} "$dest/"
python3 -I tools/pack_build.py card --recipe "$dest/recipe.json" --out "$dest/warble_card.s"
python3 -I tools/pack_build.py pictures --recipe "$dest/recipe.json" --out "$dest/warble_pictures.s"
python3 -I tools/pack_build.py build3 --recipe "$dest/recipe.json" --profile profiles/op1f-1.7.3.json --out "$candidate"
report="$(python3 -I tools/pack_build.py check --pack "$candidate")"
printf '%s\n' "$report"
want_line="$(printf '%s\n' "$report" | grep '^wants:' || true)"
reject(){ echo "Unexpected pack dependencies; do not install." >&2; exit 1; }
[[ -n "$want_line" ]] || reject
for symbol in ${want_line#wants:}; do
  symbol="${symbol%,}"
  case "$symbol" in
    op1f_level_10|op1f_level_7|op1f_value_get|op1f_value_set|op1f_paint_line|op1f_node|op1f_show|op1f_param_heard|op1f_picture|op1f_page_stand_in|op1f_text_set|op1f_mask|op1f_unmask) ;;
    *) echo "Unexpected symbol: $symbol" >&2; reject ;;
  esac
done
mv -f "$candidate" "$out"
echo "Built: $(pwd)/$out"
