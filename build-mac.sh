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
for arch in arm64 x86_64; do
  target="$arch-apple-macosx13.0"
  clang -Os -Wall -Wextra -Werror -target "$target" -c Mac/Display.c -o "$tmp/$arch.o"
  clang -Os -Wall -Wextra -Werror -target "$target" -c Mac/AirMac.c -o "$tmp/keyboard-$arch.o"
  clang -Os -Wall -Wextra -Werror -target "$target" -c Air.c -o "$tmp/link-$arch.o"
  clang -Os -Wall -Wextra -Werror -target "$target" -c Mac/Keys.c -o "$tmp/keys-$arch.o"
  swiftc -O -target "$target" -import-objc-header Mac/Display.h Mac/*.swift "$tmp/$arch.o" "$tmp/keyboard-$arch.o" "$tmp/link-$arch.o" "$tmp/keys-$arch.o" -framework Carbon -framework IOKit -o "$tmp/$arch"
done
lipo -create "$tmp/arm64" "$tmp/x86_64" -output "$app/Contents/MacOS/G95NC"
codesign --force --sign - "$app"
codesign --verify --strict --verbose "$app"
