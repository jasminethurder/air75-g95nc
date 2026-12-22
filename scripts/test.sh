#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
for src in tests/*.c; do
    clang -Wall -Wextra -Werror -framework IOKit -framework CoreFoundation -framework Carbon "$src" -o "$tmp/test"
    "$tmp/test"
done
