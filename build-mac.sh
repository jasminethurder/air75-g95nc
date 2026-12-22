#!/bin/bash
set -eu
cd "$(dirname "$0")"
dest="${1:-$PWD/build}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
app="$dest/切换输入源.app"
if [[ -e "$app/Contents/Resources/Air75.key" ]]; then
  echo "Use a clean public build directory." >&2
  exit 1
fi
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
cp Mac/Info.plist "$app/Contents"
cp Mac/Switch.icns "$app/Contents/Resources"
build() {
  local arch="$1" target="$1-apple-macosx13.0"
  clang -Os -Wall -Wextra -Werror -target "$target" -c Mac/Display.c -o "$tmp/display-$arch.o" &&
  clang -Os -Wall -Wextra -Werror -target "$target" -c Mac/Keys.c -o "$tmp/keys-$arch.o" &&
  swiftc -O -target "$target" -import-objc-header Mac/Display.h Mac/*.swift "$tmp/display-$arch.o" "$tmp/keys-$arch.o" -framework Carbon -framework IOKit -o "$tmp/$arch"
}
build arm64 & arm=$!
build x86_64 & intel=$!
wait "$arm"
wait "$intel"
lipo -create "$tmp/arm64" "$tmp/x86_64" -output "$app/Contents/MacOS/G95NC"
codesign --force --sign - "$app"
codesign --verify --strict --verbose "$app"
