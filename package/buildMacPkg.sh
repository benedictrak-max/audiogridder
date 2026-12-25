#!/bin/bash
# Creates an installer from the build folder: package/buildMacPkg.sh <build dir> <version> [plugin|server] [AppleSilicon|Intel]
set -euo pipefail
BUILD="$1"; VERSION="$2"; WHAT="${3:-plugin}"; ARCH="${4:-AppleSilicon}"
ROOT="$(mktemp -d)"; SCRIPTS="$(mktemp -d)"; PLIST="$(mktemp)"
mkdir -p "$ROOT/Applications" dist

find_bundle() {
  local found; found="$(find "$BUILD" -type d -name "$1" -not -path "*/debug/*" | head -1)"
  [ -n "$found" ] || { echo "Can't find $1 in $BUILD" >&2; exit 1; }
  echo "$found"
}

case "$WHAT" in
plugin)
  NAME=AudioGridderPlugin
  AU="$ROOT/Library/Audio/Plug-Ins/Components"; VST3="$ROOT/Library/Audio/Plug-Ins/VST3"; CLAP="$ROOT/Library/Audio/Plug-Ins/CLAP"
  mkdir -p "$AU" "$VST3" "$CLAP"
  for name in AudioGridder AudioGridderInst AudioGridderMidi; do
    src="$(find_bundle "$name.component")"; ditto "$src" "$AU/$name.component"
    src="$(find_bundle "$name.vst3")"; ditto "$src" "$VST3/$name.vst3"
    src="$(find_bundle "$name.clap")"; ditto "$src" "$CLAP/$name.clap"
  done
  src="$(find_bundle AudioGridderPluginTray.app)"; ditto "$src" "$ROOT/Applications/AudioGridderPluginTray.app"
  bundles=("$AU"/* "$VST3"/* "$CLAP"/* "$ROOT/Applications"/*)
  cat > "$SCRIPTS/postinstall" <<'S'
#!/bin/bash
# make Logic see the new version
killall -9 AudioComponentRegistrar 2>/dev/null || true
killall AudioGridderPluginTray 2>/dev/null || true
exit 0
S
  ;;
server)
  NAME=AudioGridderServer
  src="$(find_bundle AudioGridderServer.app)"; ditto "$src" "$ROOT/Applications/AudioGridderServer.app"
  bundles=("$ROOT/Applications"/*)
  cat > "$SCRIPTS/preinstall" <<'S'
#!/bin/bash
# end a running server
killall AudioGridderServer 2>/dev/null && sleep 3
killall -9 AudioGridderServer 2>/dev/null
exit 0
S
  cat > "$SCRIPTS/postinstall" <<'S'
#!/bin/bash
# macOS ties the permissions to the exact program. Without a developer certificate they are void after an update, but still
# shown as enabled. Reset them, so that macOS asks again.
U="$(stat -f %Su /dev/console)"
ID="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' /Applications/AudioGridderServer.app/Contents/Info.plist)"
for service in Accessibility ScreenCapture; do
  tccutil reset "$service" "$ID" >/dev/null 2>&1
  sudo -u "$U" tccutil reset "$service" "$ID" >/dev/null 2>&1
done
exit 0
S
  ;;
*) echo "plugin or server?"; exit 1 ;;
esac
chmod +x "$SCRIPTS"/*

# Apple silicon only runs signed code. This is an ad-hoc signature, there is no Apple developer account.
for bundle in "${bundles[@]}"; do
  codesign --force --deep --sign - "$bundle"
  codesign --verify --deep --strict "$bundle"
done

# never install to where another copy of a bundle was found
pkgbuild --analyze --root "$ROOT" "$PLIST"
i=0
while /usr/libexec/PlistBuddy -c "Print :$i" "$PLIST" >/dev/null 2>&1; do
  /usr/libexec/PlistBuddy -c "Set :$i:BundleIsRelocatable false" "$PLIST" 2>/dev/null || true
  /usr/libexec/PlistBuddy -c "Set :$i:BundleIsVersionChecked false" "$PLIST" 2>/dev/null || true
  i=$((i + 1))
done

pkgbuild --root "$ROOT" --component-plist "$PLIST" --scripts "$SCRIPTS" --install-location / \
  --identifier "org.audiogridder-community.$WHAT" --version "$VERSION" \
  "dist/${NAME}_${VERSION}_macOS-${ARCH}.pkg"
