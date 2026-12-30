#!/bin/sh
# build_vst3.sh - Build Linux x86_64 BBrigadier.vst3 + BBrigadier.clap via clap-wrapper (CMake).
#   sh desktop/build_vst3.sh          -> desktop/build-linux/out/{CLAP,VST3}
#   sh desktop/build_vst3.sh install  -> also installs to ~/.vst3/BBrigadier.vst3
set -eu

D=$(cd "$(dirname "$0")" && pwd)
B="${BUILD_DIR:-$D/build-linux}"
CMAKE="${CMAKE:-$([ -x /usr/bin/cmake ] && echo /usr/bin/cmake || command -v cmake)}"
JOBS=$(nproc 2>/dev/null || echo 4)

"$CMAKE" -S "$D" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release
"$CMAKE" --build "$B" --target bbrigadier_all -j"$JOBS"

echo "Built Linux CLAP: $B/out/CLAP/BBrigadier.clap"
echo "Built Linux VST3: $B/out/VST3/BBrigadier.vst3"

if [ "${1:-}" = "install" ]; then
  mkdir -p "$HOME/.vst3"
  rm -rf "$HOME/.vst3/.BBrigadier.vst3.new"
  cp -a "$B/out/VST3/BBrigadier.vst3" "$HOME/.vst3/.BBrigadier.vst3.new"
  rm -rf "$HOME/.vst3/BBrigadier.vst3"
  mv "$HOME/.vst3/.BBrigadier.vst3.new" "$HOME/.vst3/BBrigadier.vst3"
  echo "Installed Linux VST3 to $HOME/.vst3/BBrigadier.vst3"
fi
