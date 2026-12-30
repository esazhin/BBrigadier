#!/bin/sh
# apply_patches.sh - Apply local patches to vendored submodules after a fresh clone.
set -eu
D=$(cd "$(dirname "$0")" && pwd)

apply_if_needed() {
  repo="$1"; patch="$2"
  if git -C "$repo" apply --reverse --check "$patch" 2>/dev/null; then
    echo "Already applied: $(basename "$patch")"
  else
    git -C "$repo" apply "$patch"
    echo "Applied: $(basename "$patch")"
  fi
}

apply_if_needed "$D/CloudSeedCore" "$D/patches/cloudseedcore-rt.patch"
apply_if_needed "$D/clap-wrapper"  "$D/patches/clap-wrapper-vst3sdk381.patch"
apply_if_needed "$D/clap-wrapper"  "$D/patches/clap-wrapper-midi-names.patch"
apply_if_needed "$D/mpc-sdk" "$D/patches/mpc-sdk-build-options.patch"
