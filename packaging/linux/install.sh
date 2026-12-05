#!/bin/sh
# Installs a Linux build under a prefix: the program in lib/meridian59 (it
# finds its modules and fonts next to itself), a meridian59 command, and the
# desktop entry, icons and metainfo under the application id.
#
#   install.sh <build directory> <prefix> <application id>
set -eu

build=$1 prefix=$2 app_id=$3
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../.." && pwd)
run="$build/run"

lib="$prefix/lib/meridian59"
install -Dm755 -t "$lib" "$run/meridian" "$run/libm59win32.so"
install -Dm644 -t "$lib/resource" "$run"/resource/*.dll
install -Dm644 -t "$lib/fonts" "$run"/fonts/*.fon
mkdir -p "$prefix/bin"
ln -sf ../lib/meridian59/meridian "$prefix/bin/meridian59"

sed "s/@APP_ID@/$app_id/" "$here/meridian59.desktop.in" > "$here/.desktop.tmp"
install -Dm644 "$here/.desktop.tmp" "$prefix/share/applications/$app_id.desktop"
rm "$here/.desktop.tmp"
sed "s/@APP_ID@/$app_id/" "$here/meridian59.metainfo.xml.in" > "$here/.metainfo.tmp"
install -Dm644 "$here/.metainfo.tmp" "$prefix/share/metainfo/$app_id.metainfo.xml"
rm "$here/.metainfo.tmp"

icons=$(mktemp -d)
"$build/tools/icon" "$top/clientd3d/bitmap/icon1.ico" "$icons" 16 32 48 64 128 256 512
for size in 16 32 48 64 128 256 512; do
  install -Dm644 "$icons/$size.png" "$prefix/share/icons/hicolor/${size}x${size}/apps/$app_id.png"
done
rm -rf "$icons"
install -Dm644 "$top/LICENSE" "$prefix/share/licenses/$app_id/LICENSE"
install -Dm644 "$top/ATTRIBUTION.md" "$prefix/share/licenses/$app_id/ATTRIBUTION.md"
install -Dm644 "$top/win32/wine/COPYING.LIB" "$prefix/share/licenses/$app_id/COPYING.LIB"
