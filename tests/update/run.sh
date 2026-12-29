#!/usr/bin/env bash
# Builds and runs the updater core tests (test_update.cpp) with the vendored
# BearSSL: natively, then as big-endian 32-bit PowerPC under qemu-ppc when
# powerpc-linux-gnu-g++ and qemu-ppc are installed (Debian/Ubuntu packages
# g++-powerpc-linux-gnu and qemu-user). The live tests need internet access;
# pass --offline to skip them.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${OUT:-"$ROOT/buck-out/update-tests"}
mkdir -p "$OUT"

BEARSSL="$ROOT/third_party/bearssl"
SOURCES=(
  "$ROOT/tests/update/test_update.cpp"
  "$ROOT/tests/update/platform_posix.cpp"
  "$ROOT/Sunrise2/update/https.cpp"
  "$ROOT/Sunrise2/update/release.cpp"
  "$ROOT/Sunrise2/update/update.cpp"
)

build() {
  local cc=$1 cxx=$2 dir=$3
  mkdir -p "$dir/bearssl"
  # BearSSL as C, with the same configuration as third_party/bearssl/BUCK.
  local objects=()
  while IFS= read -r -d '' src; do
    case "$src" in
      */ec_p256_m15.c|*/ec_all_m15.c|*/ssl_server_*.c) continue ;;
    esac
    local obj="$dir/bearssl/$(basename "$src" .c).o"
    objects+=("$obj")
    [[ "$obj" -nt "$src" ]] && continue
    printf '%s\0' "$src" "$obj"
  done < <(find "$BEARSSL/src" -name '*.c' -print0) |
    xargs -0 -r -n 2 -P "$(nproc)" sh -c "$cc"' -O2 -I"'"$BEARSSL/inc"'" -I"'"$BEARSSL/src"'" -DBR_LOMUL=0 -DBR_BE_UNALIGNED=0 -c "$0" -o "$1"'
  mapfile -t objects < <(find "$dir/bearssl" -name '*.o')
  "$cc" -O2 -I"$BEARSSL/inc" -c "$ROOT/Sunrise2/update/trust_anchors.c" -o "$dir/trust_anchors.o"
  "$cxx" -O2 -Wall -Wextra -fno-exceptions -fno-rtti -DSUNRISE_UPDATE_TESTS -I"$BEARSSL/inc" "${SOURCES[@]}" \
    "$dir/trust_anchors.o" "${objects[@]}" -o "$dir/test_update"
}

echo "== native"
build gcc g++ "$OUT/native"
"$OUT/native/test_update" "$@"

if command -v powerpc-linux-gnu-g++ >/dev/null && command -v qemu-ppc >/dev/null; then
  echo "== big-endian PowerPC (qemu-ppc)"
  build powerpc-linux-gnu-gcc powerpc-linux-gnu-g++ "$OUT/ppc"
  qemu-ppc -L /usr/powerpc-linux-gnu "$OUT/ppc/test_update" "$@"
else
  echo "== big-endian PowerPC skipped (no powerpc-linux-gnu-g++ or qemu-ppc)"
fi
