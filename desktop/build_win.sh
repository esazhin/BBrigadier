#!/bin/sh
# build_win.sh - Cross-compile Windows x86_64 BBrigadier.vst3 + BBrigadier.clap from Linux
# using MinGW-w64 + clap-wrapper + static Windows Cairo (zero external DLLs).
#   sh desktop/build_win.sh           -> desktop/build-win/out/{CLAP,VST3}
#   sh desktop/build_win.sh dist      -> also packages dist/bbrigadier-0.9.0-win64.zip
set -eu

D=$(cd "$(dirname "$0")" && pwd)
R=$(cd "$D/.." && pwd)
B="$D/build-win"
CMAKE="${CMAKE:-$([ -x /usr/bin/cmake ] && echo /usr/bin/cmake || command -v cmake)}"
JOBS=$(nproc 2>/dev/null || echo 4)

# 1. Ensure static Windows Cairo is built
sh "$D/build_win_cairo.sh"

# 2. Configure & build Windows x86_64 CLAP + VST3 bundle via clap-wrapper
"$CMAKE" -S "$D" -B "$B" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$D/mingw-w64-x86_64.cmake" \
  -DCMAKE_BUILD_TYPE=Release
"$CMAKE" --build "$B" --target bbrigadier_all -j"$JOBS"

VST3_BIN="$B/out/VST3/BBrigadier.vst3/Contents/x86_64-win/BBrigadier.vst3"
CLAP_BIN="$B/out/CLAP/BBrigadier.clap"
echo "Built Windows CLAP: $CLAP_BIN"
echo "Built Windows VST3: $B/out/VST3/BBrigadier.vst3"

echo "==> Checking PE DLL imports (must be standard Windows DLLs only):"
x86_64-w64-mingw32-objdump -p "$VST3_BIN" | grep "DLL Name:" || true

if [ "${1:-}" = "dist" ]; then
  VER="0.9.0"
  STAGE="/tmp/bbrigadier-win64-dist"
  rm -rf "$STAGE"
  mkdir -p "$STAGE/Content/Presets" "$STAGE/Licenses"
  cp -a "$B/out/VST3/BBrigadier.vst3" "$STAGE/"
  cp -a "$CLAP_BIN" "$STAGE/"
  cp -a "$R/Content/Presets/." "$STAGE/Content/Presets/"
  cp "$R/LICENSE-bbd.txt" "$STAGE/Licenses/LICENSE-bbd.txt"
  cp "$R/external/clap-wrapper/LICENSE" "$STAGE/Licenses/LICENSE-clap-wrapper.txt"
  cp "$R/external/vst3sdk/LICENSE.txt" "$STAGE/Licenses/LICENSE-vst3sdk.txt"
  cp "$R/external/CloudSeedCore/LICENSE" "$STAGE/Licenses/LICENSE-CloudSeedCore.txt"
  cp "$R/external/fmt/LICENSE" "$STAGE/Licenses/LICENSE-fmt.txt"
  [ -f "$R/../Sixteen04/LICENSE" ] && cp "$R/../Sixteen04/LICENSE" "$STAGE/Licenses/LICENSE-Sixteen04-SDK.txt"
  [ -f "$R/../Sixteen04/desktop/external/sst-filters/LICENSE" ] && cp "$R/../Sixteen04/desktop/external/sst-filters/LICENSE" "$STAGE/Licenses/LICENSE-GPL-3.0-sst.txt"
  cat > "$STAGE/README-Windows.txt" <<'EOF'
BBrigadier 0.9.0 (Windows x86_64 - VST3 & CLAP)
===============================================

Installation:
  VST3: Copy the entire "BBrigadier.vst3" folder to:
        C:\Program Files\Common Files\VST3\
        (Factory presets are bundled inside BBrigadier.vst3\Contents\Resources\Content\Presets.)

  CLAP: Copy "BBrigadier.clap" to:
        C:\Program Files\Common Files\CLAP\
        and copy "Content\Presets" to:
        %APPDATA%\BBrigadier\Presets
        (or place Content\Presets next to BBrigadier.clap).

Licence:
  This binary distribution includes GPL-3.0 filter/reverb components (Surge sst-filters /
  sst-effects) and is therefore distributed under GPL-3.0-or-later. See Licenses\.
EOF
  mkdir -p "$R/dist"
  OUT_ZIP="$R/dist/bbrigadier-${VER}-win64.zip"
  rm -f "$OUT_ZIP"
  (cd "$STAGE" && zip -qr "$OUT_ZIP" .)
  echo "Packaged: $OUT_ZIP ($(du -h "$OUT_ZIP" | cut -f1))"
fi
