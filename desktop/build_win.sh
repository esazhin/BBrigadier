#!/bin/sh
# build_win.sh - Cross-compile Windows x86_64 BBrigadier.vst3 + BBrigadier.clap from Linux
# using MinGW-w64 + clap-wrapper + static Windows Cairo (zero external DLLs).
#   sh desktop/build_win.sh           -> desktop/build-win/out/{CLAP,VST3}
#   BUILD_DIR=/some/dir sh desktop/build_win.sh  -> builds there instead
#   sh desktop/build_win.sh dist      -> also packages dist/bbrigadier-<version>-win64.zip
set -eu

D=$(cd "$(dirname "$0")" && pwd)
R=$(cd "$D/.." && pwd)
B="${BUILD_DIR:-$D/build-win}"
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
  VER=$(sed -n 's/.*"version": *"\([^"]*\)".*/\1/p' "$R/plugin.json")
  STAGE=$(mktemp -d)
  trap 'rm -rf "$STAGE"' EXIT
  mkdir -p "$STAGE/Content" "$STAGE/Licenses"
  cp -a "$B/out/VST3/BBrigadier.vst3" "$STAGE/"
  cp -a "$CLAP_BIN" "$STAGE/"
  cp -a "$R/Content/." "$STAGE/Content/"
  cp "$R/LICENSE-bbd.txt" "$STAGE/Licenses/LICENSE-bbd.txt"
  cp "$R/external/clap-wrapper/LICENSE" "$STAGE/Licenses/LICENSE-clap-wrapper.txt"
  cp "$R/external/clap/LICENSE" "$STAGE/Licenses/LICENSE-CLAP.txt"
  cp "$R/external/vst3sdk/LICENSE.txt" "$STAGE/Licenses/LICENSE-vst3sdk.txt"
  cp "$R/external/CloudSeedCore/LICENSE" "$STAGE/Licenses/LICENSE-CloudSeedCore.txt"
  cp "$R/external/fmt/LICENSE" "$STAGE/Licenses/LICENSE-fmt.txt"
  if [ -f "$D/fonts/OFL-TitilliumWeb.txt" ]; then cp "$D/fonts/OFL-TitilliumWeb.txt" "$STAGE/Licenses/OFL-TitilliumWeb.txt"; fi
  if [ -f "$D/fonts/LICENSE-FreeType.txt" ]; then cp "$D/fonts/LICENSE-FreeType.txt" "$STAGE/Licenses/LICENSE-FreeType.txt"; fi
  if [ -f "$R/external/mpc-sdk/LICENSE" ]; then cp "$R/external/mpc-sdk/LICENSE" "$STAGE/Licenses/LICENSE-MPC-SDK.txt"; fi
  if [ -f "$R/external/sst-filters/LICENSE.md" ]; then cp "$R/external/sst-filters/LICENSE.md" "$STAGE/Licenses/LICENSE-GPL-3.0-sst.txt"; fi
  cat > "$STAGE/README-Windows.txt" <<EOF
BBrigadier $VER (Windows x86_64 - VST3 & CLAP)
===============================================

Installation:
  VST3: Copy the entire "BBrigadier.vst3" folder to:
        C:\\Program Files\\Common Files\\VST3\\
        (Factory presets and samples are bundled inside BBrigadier.vst3\\Contents\\Resources\\Content.)

  CLAP: Copy "BBrigadier.clap" to:
        C:\\Program Files\\Common Files\\CLAP\\
        and copy "Content\\Presets" and "Content\\Samples" to:
        %APPDATA%\\BBrigadier\\Presets and %APPDATA%\\BBrigadier\\Samples
        (or place the Content folder next to BBrigadier.clap).
  Your own samples: .wav files in the Samples folder (sorted by name; a note name at the end of
  the file name, e.g. "My Hit C3.wav", is the pitch it was recorded at - else C4).

Your own presets:
  The SAVE button writes them to %APPDATA%\\BBrigadier\\User Presets\\ (an update never touches that folder).
  "Content\\Parameter Guide.md" explains every parameter and the preset file format.

Licence:
  This binary distribution includes GPL-3.0 filter/reverb components (Surge sst-filters /
  sst-effects) and is therefore distributed under GPL-3.0-or-later. See Licenses\\.
EOF
  mkdir -p "$R/dist"
  OUT_ZIP="$R/dist/bbrigadier-${VER}-win64.zip"
  rm -f "$OUT_ZIP"
  (cd "$STAGE" && zip -qr "$OUT_ZIP" .)
  echo "Packaged: $OUT_ZIP ($(du -h "$OUT_ZIP" | cut -f1))"
fi
