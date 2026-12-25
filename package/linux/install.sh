#!/bin/bash
# Installs the AudioGridder plugin for the current user. No root needed. Run it from the folder it is in.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
VST3="$HOME/.vst3"; CLAP="$HOME/.clap"; LV2="$HOME/.lv2"; APP="$HOME/.local/share/audiogridder"; MENU="$HOME/.local/share/applications"

if [ "$(id -u)" = 0 ]; then echo "Please run this as your normal user, without sudo."; exit 1; fi
if [ "$(uname -m)" != x86_64 ]; then echo "This build is for x86_64 computers only, yours is $(uname -m)."; exit 1; fi

if [ "${1:-}" = "--uninstall" ]; then
  rm -rf "$VST3/AudioGridder.vst3" "$VST3/AudioGridderInst.vst3" "$VST3/AudioGridderMidi.vst3" "$APP" \
    "$CLAP/AudioGridder.clap" "$CLAP/AudioGridderInst.clap" "$CLAP/AudioGridderMidi.clap" \
    "$LV2/AudioGridder.lv2" "$LV2/AudioGridderInst.lv2" "$LV2/AudioGridderMidi.lv2" \
    "$MENU/audiogridder-plugintray.desktop"
  echo "Removed. Your settings are still in ~/.audiogridder"; exit 0
fi

missing="$(ldd vst3/*/Contents/x86_64-linux/*.so AudioGridderPluginTray 2>/dev/null | grep -E 'not found' | sort -u || true)"
if [ -n "$missing" ]; then
  echo "Your system lacks something that the plugin needs:"; echo "$missing"
  echo "On Mint, Ubuntu and Debian this usually helps: sudo apt install libfreetype6 libx11-6 libxext6 libxtst6 libasound2*"
  exit 1
fi

mkdir -p "$VST3" "$CLAP" "$LV2" "$APP" "$MENU"
for p in AudioGridder AudioGridderInst AudioGridderMidi; do
  # replace, never overwrite: a DAW may be running
  rm -rf "${VST3:?}/$p.vst3"; cp -r "vst3/$p.vst3" "$VST3/"
  rm -f "${CLAP:?}/$p.clap"; cp "clap/$p.clap" "$CLAP/"
  rm -rf "${LV2:?}/$p.lv2"; cp -r "lv2/$p.lv2" "$LV2/"
done
# a running app can't be overwritten, but it can be replaced
rm -f "$APP/AudioGridderPluginTray"; install -m 755 AudioGridderPluginTray "$APP/"; cp icon.png "$APP/"
cat > "$MENU/audiogridder-plugintray.desktop" <<D
[Desktop Entry]
Type=Application
Name=AudioGridder Monitor
Comment=Shows the connections of the AudioGridder plugins
Exec="$APP/AudioGridderPluginTray" -keeprunning
Icon=$APP/icon.png
Categories=AudioVideo;Audio;
D
echo "Installed:"
echo "  VST3 in $VST3, CLAP in $CLAP, LV2 in $LV2"
echo "Now rescan the plugins in your DAW. Instruments: \"AGridder (inst)\". If it shows up more than once, take the VST3."
echo "Remove it again with: ./install.sh --uninstall"
