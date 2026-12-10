#!/bin/sh
set -eu

source_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH='' cd -- "$source_dir/../.." && pwd)
app="$root/build/Slide Player.app"
mkdir -p "$app/Contents/MacOS" "$root/build/slide-player-module-cache"
xcrun swiftc -O -module-cache-path "$root/build/slide-player-module-cache" \
    "$source_dir/main.swift" -o "$app/Contents/MacOS/SlidePlayer"
cp "$source_dir/Info.plist" "$app/Contents/Info.plist"
# File Provider may add Finder metadata to the generated bundle.
if xattr -p com.apple.FinderInfo "$app" >/dev/null 2>&1; then
    xattr -d com.apple.FinderInfo "$app"
fi
codesign --force --sign - "$app"
printf '%s\n' "$app"
