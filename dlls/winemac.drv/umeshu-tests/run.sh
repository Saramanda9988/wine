#!/bin/sh
# Native macOS transport test, independent of Wine bootstrap and graphics permissions.
set -eu
cd "$(dirname "$0")"
test "$(uname -s)" = Darwin || { echo "Requires macOS" >&2; exit 2; }
out=$(mktemp -d /tmp/umeshu-macdrv.XXXXXX)
trap 'rm -f "$out/test" "$out/socket" "$out/config.h"; rmdir "$out"' EXIT
: > "$out/config.h"
"${CC:-cc}" -std=gnu11 -Os -Wall -Werror -fvisibility=hidden -Wl,-dead_strip \
    -DWINE_UNIX_LIB -D__WINESRC__ -I"$out" -I../../../include host.c -o "$out/test"
"$out/test" "$out/socket" releases
"$out/test" "$out/socket" legacy
