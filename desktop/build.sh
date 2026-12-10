#!/bin/sh
# build.sh - ExciteBBD.clap (Linux x86-64). Header-only: one compiler call.
#   sh desktop/build.sh            -> desktop/build/ExciteBBD.clap
#   sh desktop/build.sh install    -> also copies it to ~/.clap
# Uses the inMusic SDK framework and the CLAP headers from the Sixteen04 checkout next to this project
# (override with SDK=... CLAP=...). TODO: own submodules when the project gets a git repo.
set -e
D=$(cd "$(dirname "$0")" && pwd)
R="$D/.."
SDK="${SDK:-$R/../Sixteen04/sdk}"
CLAP="${CLAP:-$R/../Sixteen04/desktop/external/clap}"
# the Surge filter models (GPL-3.0: the desktop binary is GPL-3.0, the source MIT) - EXCITEBBD_HQ
EXT="${EXT:-$R/../Sixteen04/desktop/external}"
B="$D/build"
mkdir -p "$B"
${CXX:-g++} -std=c++20 -O2 -fno-math-errno -fno-trapping-math -fPIC -shared -fvisibility=hidden -march=x86-64-v2 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -DEXCITEBBD_HQ -isystem "$EXT/sst-filters/include" -isystem "$EXT/sst-basic-blocks/include" \
  -static-libstdc++ -static-libgcc \
  -I"$CLAP/include" -isystem "$EXT/sst-effects/include" -isystem "$EXT/sst-filters/include" -isystem "$EXT/sst-basic-blocks/include" -isystem "$R/external/CloudSeedCore" -I"$SDK/framework" -I"$R/src" -I"$D" $(pkg-config --cflags cairo x11) \
  "$D/clap_entry.cpp" -o "$B/ExciteBBD.clap" $(pkg-config --libs cairo x11) -lpthread
echo "built $B/ExciteBBD.clap"
if [ "$1" = "tools" ] || [ "$2" = "tools" ]; then    # headless editor screenshots: editor_png <out.png> [script]
  ${CXX:-g++} -std=c++20 -O1 -DEXCITEBBD_HQ -isystem "$EXT/sst-filters/include" -isystem "$EXT/sst-basic-blocks/include" -isystem "$EXT/sst-effects/include" -isystem "$EXT/sst-filters/include" -isystem "$EXT/sst-basic-blocks/include" -isystem "$R/external/CloudSeedCore" -isystem "$EXT/sst-effects/include" -isystem "$EXT/sst-filters/include" -isystem "$EXT/sst-basic-blocks/include" -isystem "$R/external/CloudSeedCore" -I"$SDK/framework" -I"$R/src" -I"$D" $(pkg-config --cflags cairo) "$R/tools/editor_png.cpp" -o "$B/editor_png" $(pkg-config --libs cairo)
  echo "built $B/editor_png"
fi
# install: a new file, then a rename (a running host keeps its own copy mapped; cp over it could crash the host)
if [ "$1" = "install" ]; then mkdir -p "$HOME/.clap" && cp "$B/ExciteBBD.clap" "$HOME/.clap/.ExciteBBD.clap.new" && mv -f "$HOME/.clap/.ExciteBBD.clap.new" "$HOME/.clap/ExciteBBD.clap" && echo "installed to ~/.clap"; fi
