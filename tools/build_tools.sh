#!/bin/sh
# build the offline test tool: tools/build/render
set -e
D=$(cd "$(dirname "$0")" && pwd)
R="$D/.."
SDK="${SDK:-$R/external/mpc-sdk}"
EXT="${EXT:-$R/external}"
mkdir -p "$D/build"
P=""
${CXX:-g++} -std=c++20 -O2 -march=x86-64-v2 -fno-math-errno -fno-trapping-math -Wall -Wextra -Wno-unused-parameter -DEXCITEBBD_HQ -I"$R/desktop" -isystem "$EXT/sst-filters/include" -isystem "$EXT/sst-basic-blocks/include" \
  -isystem "$EXT/sst-effects/include" -isystem "$EXT/sst-filters/include" -isystem "$EXT/sst-basic-blocks/include" -isystem "$R/external/fmt/include" -isystem "$R/external/CloudSeedCore" -I"$SDK/framework" -I"$R/src" "$D/render.cpp" -o "$D/build/render" &
P="$P $!"
# the same tests with the MPC build's DSP: no Surge models (CLEAN only), the MPC's clock ceiling (kMaxClock)
${CXX:-g++} -std=c++20 -O2 -march=x86-64-v2 -fno-math-errno -fno-trapping-math -Wall -Wextra -Wno-unused-parameter -DEXCITEBBD_MPC_DSP -I"$R/desktop" \
  -isystem "$EXT/sst-effects/include" -isystem "$EXT/sst-filters/include" -isystem "$EXT/sst-basic-blocks/include" -isystem "$R/external/fmt/include" -isystem "$R/external/CloudSeedCore" -I"$SDK/framework" -I"$R/src" "$D/render.cpp" -o "$D/build/render_mpc" &
P="$P $!"
# the same tool under ASan / UBSan (run with: env -u LD_PRELOAD ASAN_OPTIONS=verify_asan_link_order=0)
if [ "${ASAN:-1}" = 1 ]; then
  ${CXX:-g++} -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -DEXCITEBBD_HQ -I"$R/desktop" -isystem "$EXT/sst-filters/include" -isystem "$EXT/sst-basic-blocks/include" \
    -isystem "$EXT/sst-effects/include" -isystem "$EXT/sst-filters/include" -isystem "$EXT/sst-basic-blocks/include" -isystem "$R/external/fmt/include" -isystem "$R/external/CloudSeedCore" -I"$SDK/framework" -I"$R/src" "$D/render.cpp" -o "$D/build/render_asan" &
  P="$P $!"
fi
# ThreadSanitizer: the editor's reads against the audio thread (TSAN=1; run: tools/build/render_tsan guirace)
if [ "${TSAN:-0}" = 1 ]; then
  ${CXX:-g++} -std=c++20 -O1 -g -fsanitize=thread -DEXCITEBBD_HQ -I"$R/desktop" -isystem "$EXT/sst-filters/include" -isystem "$EXT/sst-basic-blocks/include" \
    -isystem "$EXT/sst-effects/include" -isystem "$EXT/sst-filters/include" -isystem "$EXT/sst-basic-blocks/include" -isystem "$R/external/fmt/include" -isystem "$R/external/CloudSeedCore" -I"$SDK/framework" -I"$R/src" "$D/render.cpp" -o "$D/build/render_tsan" -lpthread &
  P="$P $!"
fi
for p in $P; do wait "$p" || exit 1; done   # (the render builds run at the same time)
echo "built $D/build/render*"
# the CLAP host test: loads desktop/build/ExciteBBD.clap, plays, checks params / text / state round trips
CLAP="${CLAP:-$R/external/clap}"
${CXX:-g++} -std=c++20 -O1 -I"$CLAP/include" "$D/clap_play.cpp" -o "$D/build/clap_play" -ldl
echo "built $D/build/clap_play"
