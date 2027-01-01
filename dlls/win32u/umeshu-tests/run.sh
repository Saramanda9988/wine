#!/bin/sh
# Run with a configured native Wine build tree on macOS, after generating the headers.
set -eu
src=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
cd "${1:?Pass the configured Wine build directory}"
out=$(mktemp -d /tmp/umeshu-wgl.XXXXXX)
trap 'rm -f "$out/cache"; rmdir "$out"' EXIT
/usr/bin/clang -std=gnu23 -Os -fvisibility=hidden -D__WINESRC__ -D_WIN32U_ -DWINE_UNIX_LIB \
    -Idlls/win32u -I"$src/dlls/win32u" -Iinclude -I"$src/include" \
    -Wl,-dead_strip -Wl,-undefined,dynamic_lookup "$src/dlls/win32u/umeshu-tests/client_cache.c" -o "$out/cache"
"$out/cache"
