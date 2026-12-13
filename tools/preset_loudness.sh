#!/bin/sh
# Print preset number, master dB, integrated LUFS, dBTP and name.
set -eu
cd "$(dirname "$0")/.."
mkdir -p tools/build
target="tools/build/preset_loudness_${1:-mpc}"
flags=""
case "${1:-mpc}" in
  desktop) flags="-DEXCITEBBD_HQ -Idesktop" ;;
  mpc) ;;
  *) exit 2 ;;
esac
${CXX:-g++} $flags -O2 -std=c++20 -fno-math-errno -fno-trapping-math -Isrc -Iexternal/mpc-sdk/framework \
  -isystem external/CloudSeedCore -isystem external/sst-effects/include -isystem external/sst-filters/include \
  -isystem external/sst-basic-blocks/include -isystem external/fmt/include tools/preset_loudness.cpp -lebur128 -o "$target"
export BBRIGADIER_PRESETS="$PWD/Content/Presets"
tmp=$(mktemp)
trap 'rm -f "$tmp"' EXIT
set -- Content/Presets/*.preset
seq "$#" | xargs -P 6 -n 1 "$target" > "$tmp"
sort -n "$tmp"
