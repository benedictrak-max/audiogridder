#!/bin/bash
# Creates the Linux archive from the build folder: package/buildLinuxTar.sh <build dir> <version>
set -euo pipefail
BUILD="$1"; VERSION="$2"; NAME="AudioGridderPlugin_${VERSION}_Linux-x86_64"
STAGE="$(mktemp -d)/$NAME"; mkdir -p "$STAGE/vst3" "$STAGE/clap" "$STAGE/lv2" dist
for name in AudioGridder AudioGridderInst AudioGridderMidi; do
  src="$(find "$BUILD" -type d -name "$name.vst3" -not -path "*/debug/*" | head -1)"
  [ -n "$src" ] || { echo "Can't find $name.vst3 in $BUILD" >&2; exit 1; }
  cp -r "$src" "$STAGE/vst3/"
  cp "$BUILD/lib/CLAP/$name.clap" "$STAGE/clap/"
  cp -r "$BUILD/lib/LV2/$name.lv2" "$STAGE/lv2/"
done
src="$(find "$BUILD" -type f -name AudioGridderPluginTray -not -path "*/debug/*" | head -1)"
[ -n "$src" ] || { echo "Can't find AudioGridderPluginTray in $BUILD" >&2; exit 1; }
cp "$src" "$STAGE/"
strip --strip-unneeded "$STAGE"/vst3/*/Contents/*/*.so "$STAGE"/clap/*.clap "$STAGE"/lv2/*/*.so "$STAGE/AudioGridderPluginTray"
cp PluginTray/Resources/icon.png package/linux/install.sh COPYING LICENSES.md package/license_GPLv3.txt "$STAGE/"
chmod 755 "$STAGE/install.sh"
tar -C "$(dirname "$STAGE")" --owner=0 --group=0 -czf "dist/$NAME.tar.gz" "$NAME"
ls -l "dist/$NAME.tar.gz"
