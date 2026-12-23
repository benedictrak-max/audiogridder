#!/bin/bash
# Creates an installer from the build folder: package/buildMacPkg.sh <build dir> <version>
set -euo pipefail
BUILD="$1"; VERSION="$2"
ROOT="$(mktemp -d)"; SCRIPTS="$(mktemp -d)"; PLIST="$(mktemp)"
AU="$ROOT/Library/Audio/Plug-Ins/Components"; VST3="$ROOT/Library/Audio/Plug-Ins/VST3"
mkdir -p "$AU" "$VST3" "$ROOT/Applications" dist

find_bundle() {
  local found; found="$(find "$BUILD" -type d -name "$1" -not -path "*/debug/*" | head -1)"
  [ -n "$found" ] || { echo "Can't find $1 in $BUILD" >&2; exit 1; }
  echo "$found"
}

for name in AudioGridder AudioGridderInst AudioGridderMidi; do
  src="$(find_bundle "$name.component")"; ditto "$src" "$AU/$name.component"
  src="$(find_bundle "$name.vst3")"; ditto "$src" "$VST3/$name.vst3"
done
src="$(find_bundle AudioGridderPluginTray.app)"; ditto "$src" "$ROOT/Applications/AudioGridderPluginTray.app"

# Apple silicon only runs signed code. This is an ad-hoc signature, there is no Apple developer account.
for bundle in "$AU"/* "$VST3"/* "$ROOT/Applications"/*; do
  codesign --force --deep --sign - "$bundle"
  codesign --verify --deep --strict "$bundle"
done

cat > "$SCRIPTS/postinstall" <<'S'
#!/bin/bash
# make Logic see the new version
killall -9 AudioComponentRegistrar 2>/dev/null || true
killall AudioGridderPluginTray 2>/dev/null || true
exit 0
S
chmod +x "$SCRIPTS/postinstall"

# never install to where another copy of a bundle was found
pkgbuild --analyze --root "$ROOT" "$PLIST"
i=0
while /usr/libexec/PlistBuddy -c "Print :$i" "$PLIST" >/dev/null 2>&1; do
  /usr/libexec/PlistBuddy -c "Set :$i:BundleIsRelocatable false" "$PLIST" 2>/dev/null || true
  /usr/libexec/PlistBuddy -c "Set :$i:BundleIsVersionChecked false" "$PLIST" 2>/dev/null || true
  i=$((i + 1))
done

pkgbuild --root "$ROOT" --component-plist "$PLIST" --scripts "$SCRIPTS" --install-location / \
  --identifier org.audiogridder-community.plugin --version "$VERSION" \
  "dist/AudioGridderPlugin_${VERSION}_macOS-AppleSilicon.pkg"
