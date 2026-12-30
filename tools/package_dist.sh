#!/bin/sh
# Package the BBrigadier desktop dist zips into dist/.
#
# Run AFTER:  sh desktop/build_vst3.sh   (linux CLAP + VST3)
#             sh desktop/build_win.sh dist  (win CLAP + VST3 + win64 zip)
#
# Produces (VER below):
#   BBrigadier-<VER>-linux-x86_64-clap.zip     Content/ + Licenses/ + README-Linux.txt + BBrigadier.clap
#   BBrigadier-<VER>-linux-x86_64-vst3.zip     Licenses/ + README-Linux.txt + BBrigadier.vst3/
#   BBrigadier-<VER>-windows-x86_64-clap.zip   Content/ + Licenses/ + README-Windows.txt + BBrigadier.clap
#   BBrigadier-<VER>-windows-x86_64-vst3.zip   Licenses/ + README-Windows.txt + BBrigadier.vst3/
#   BBrigadier-<VER>-mpc-sdk.zip + bbrigadier-<VER>-mpc.zip (identical) via the SDK's package.py
#
# NOTE: the VST3 bundles carry their own copy of Content/ (presets, samples, guide) in Contents/Resources.
# It is refreshed here in case it changed since compilation.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
DIST="$ROOT/dist"
mkdir -p "$DIST"
STAGE=${STAGE:-/tmp/ebbd-dist-stage}
VER=$(sed -n 's/.*"version": *"\([^"]*\)".*/\1/p' "$ROOT/plugin.json")
SDK="$ROOT/external/mpc-sdk"
python3 "$ROOT/tools/make_param_guide.py" --check   # the guide that ships matches the parameters

# re-sync Content/ into both VST3 bundles: the whole folder, afresh (1.1.1 shipped renamed samples twice)
for B in "$ROOT/desktop/build-linux/out/VST3/BBrigadier.vst3" \
         "$ROOT/desktop/build-win/out/VST3/BBrigadier.vst3"; do
    if [ -d "$B" ]; then
        rm -rf "$B/Contents/Resources/Content"
        cp -R "$ROOT/Content" "$B/Contents/Resources/Content"
        [ -f "$B/Contents/Resources/moduleinfo.json" ] || { echo "no moduleinfo.json in $B: rebuild it"; exit 1; }
        echo "content synced into $B"
    fi
done

rm -rf "$STAGE"; mkdir -p "$STAGE"

mklicenses() {
    mkdir -p "$1/Licenses"
    cp "$SDK/LICENSE"                        "$1/Licenses/LICENSE-MPC-SDK.txt"
    cp "$ROOT/external/clap/LICENSE" "$1/Licenses/LICENSE-CLAP.txt"
    cp "$ROOT/external/sst-filters/LICENSE.md" "$1/Licenses/LICENSE-GPL-3.0-sst.txt"
    cp "$ROOT/desktop/fonts/LICENSE-FreeType.txt" "$1/Licenses/LICENSE-FreeType.txt"
    cp "$ROOT/desktop/fonts/OFL-TitilliumWeb.txt" "$1/Licenses/OFL-TitilliumWeb.txt"
    cp "$ROOT/external/fmt/LICENSE"          "$1/Licenses/LICENSE-fmt.txt"
    cp "$ROOT/external/CloudSeedCore/LICENSE"   "$1/Licenses/LICENSE-CloudSeedCore.txt"
    cp "$ROOT/external/vst3sdk/LICENSE.txt"  "$1/Licenses/LICENSE-vst3sdk.txt"
    cp "$ROOT/external/clap-wrapper/LICENSE" "$1/Licenses/LICENSE-clap-wrapper.txt"
    cp "$ROOT/LICENSE-bbd.txt"               "$1/Licenses/LICENSE-bbd.txt"
    cp "$ROOT/LICENSE"                       "$1/Licenses/LICENSE-BBrigadier.txt"
}

pkg() { # $1 = stage subdir, $2 = zip filename
    find "$STAGE/$1" -type d -exec chmod 755 {} +
    find "$STAGE/$1" -type f -exec chmod 755 {} +
    rm -f "$DIST/$2"
    (cd "$STAGE/$1" && zip -r -q "$DIST/$2" *)
    echo "packaged dist/$2"
}

# linux CLAP
S="$STAGE/linux-clap"; mkdir -p "$S"
cp -r "$ROOT/Content" "$S/Content"
cp "$ROOT/desktop/README-Linux.txt" "$S/"
mklicenses "$S"
cp "$ROOT/desktop/build-linux/out/CLAP/BBrigadier.clap" "$S/"
pkg linux-clap "BBrigadier-$VER-linux-x86_64-clap.zip"

# linux VST3
S="$STAGE/linux-vst3"; mkdir -p "$S"
cp "$ROOT/desktop/README-Linux.txt" "$S/"
mklicenses "$S"
cp -r "$ROOT/desktop/build-linux/out/VST3/BBrigadier.vst3" "$S/"
pkg linux-vst3 "BBrigadier-$VER-linux-x86_64-vst3.zip"

# windows CLAP
S="$STAGE/win-clap"; mkdir -p "$S"
cp -r "$ROOT/Content" "$S/Content"
cp "$ROOT/desktop/README-Windows.txt" "$S/"
mklicenses "$S"
cp "$ROOT/desktop/build-win/out/CLAP/BBrigadier.clap" "$S/"
pkg win-clap "BBrigadier-$VER-windows-x86_64-clap.zip"

# windows VST3
S="$STAGE/win-vst3"; mkdir -p "$S"
cp "$ROOT/desktop/README-Windows.txt" "$S/"
mklicenses "$S"
cp -r "$ROOT/desktop/build-win/out/VST3/BBrigadier.vst3" "$S/"
pkg win-vst3 "BBrigadier-$VER-windows-x86_64-vst3.zip"

# MPC (SDK's package.py: adds INSTALL.txt + README.md, writes dist/bbrigadier-<ver>-mpc.zip)
if [ -f "$SDK/tools/package.py" ]; then
    (cd "$SDK" && python3 tools/package.py "$ROOT")
    cp "$DIST/bbrigadier-$VER-mpc.zip" "$DIST/BBrigadier-$VER-mpc-sdk.zip"
    echo "packaged dist/BBrigadier-$VER-mpc-sdk.zip + dist/bbrigadier-$VER-mpc.zip (identical)"
fi