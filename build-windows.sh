#!/bin/bash
set -eu
cd "$(dirname "$0")"
dest="${1:-$PWD/build}"
mkdir -p "$dest"
dest="$(cd "$dest" && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
zig="${ZIG:-zig}"
cd Windows
"$zig" rc /fo "$tmp/Switch.res" Resources.rc
"$zig" cc -target x86_64-windows-gnu -Os -Wall -Wextra -Werror -c main.c -o "$tmp/main.o"
"$zig" build-exe "$tmp/main.o" "$tmp/Switch.res" -target x86_64-windows-gnu -lc -luser32 -lshell32 -ldxva2 -ladvapi32 -lwinhttp -lbcrypt --subsystem windows -O ReleaseSmall -femit-bin="$dest/G95NC.exe"
