**Unofficial community build** of AudioGridder 1.2.0. For Logic Pro 13, Kontakt 8 and less than perfect networks.

### New in 1.2.0-15
- The plugin is now also available as **CLAP** (Windows, Mac and Linux) and **LV2** (Linux). The installers contain all formats.
- **Logic closes projects much faster**, about 0.3 seconds less per track (more than half a minute with 105 tracks). Logic waits whenever it closes a plugin that has a MIDI output, so the Audio Unit doesn't report one anymore. If you need MIDI from an instrument back in Logic, such as the notes of an arpeggiator, set `"AudioUnitMidiOutput": true` in `~/.audiogridder/audiogridderplugin.cfg` and restart Logic.
- Nothing has changed in the server and in the VST3 plugin. You only need to update the plugin, and only for Logic, CLAP or LV2.

### New in 1.2.0-14
- Broken or nonsense data from the network no longer crashes instruments or stops the plugin from finding servers
- Names with special characters (such as ä, č or š) are no longer cut off or garbled

### Which file do I need?
**Computer that runs the instruments:** the server
- Windows: `AudioGridderServer_..._Windows.exe` (**tested, works**)
- Mac, Apple silicon: `AudioGridderServer_..._macOS-AppleSilicon.pkg` (not tested yet)
- Mac, Intel: `AudioGridderServer_..._macOS-Intel.pkg` (not tested yet)

**Computer with your DAW:** the plugin
- Mac, Apple silicon: `AudioGridderPlugin_..._macOS-AppleSilicon.pkg` (**tested, works**)
- Mac, Intel: `AudioGridderPlugin_..._macOS-Intel.pkg` (not tested yet)
- Windows: `AudioGridderPlugin_..._Windows.exe` (not tested yet)
- Linux: `AudioGridderPlugin_..._Linux-x86_64.tar.gz` (not tested yet)

"Not tested yet" means that it builds and passes automatic checks, but nobody has made music with it so far. If you try one of these, please [tell me how it went](https://github.com/benedictrak-max/audiogridder/issues), also if it just works.

### Install
- The files are not signed. macOS: System Settings > Privacy & Security > "Open Anyway". Windows: "More info" > "Run anyway".
- Mac server: allow *Accessibility* and *Screen Recording* when macOS asks, then quit the server and start it again.
- Linux (Mint 21, Ubuntu 22.04, Debian 12 or newer): unpack it and run `./install.sh` without sudo.
- Intel Macs need macOS 10.13 or newer.

### What is new compared to the official 1.2.0
**Logic Pro**
- Works in Logic Pro 13, multi-output included
- New multi-output instruments start with one stereo pair, pick more in the output menu
- Tracks can be switched off, deleted or frozen in big projects without Logic hanging
- Big projects with multi-output instruments open much faster, about 0.6 seconds less per track
- Closing projects is much faster
- Saving big projects is faster
- Plugin automation is in time when you bounce or freeze

**Freezes**
- Kontakt 8 no longer freezes when you change instruments
- No more tracks that stay silent when many of them connect at the same time
- Instruments that hang are ended and reloaded, and the plugin reconnects by itself
- After a restart of the server all tracks come back, also in big projects where loading takes minutes
- Quitting and restarting the server is faster with many tracks and can no longer get stuck

**Dropouts and speed**
- A lost network packet no longer causes a 200-350 ms dropout
- Reconnecting no longer blocks the audio of the DAW
- Silent outputs are not sent over the network
- Plugin windows need less bandwidth and CPU time
- The monitor window needs less CPU time with many tracks
- Searching for servers no longer uses a full CPU core, on a Mac even two. On the MacBook Air below with 105 tracks: monitor app 93% -> 4%, plugins 174% -> 64% of a core

**Disk space**
- Far smaller logs with many tracks, and the server removes what crashed instruments have left behind

**Keep samples loaded**
- Close a project and open it again: the instruments are still loaded on the server

### Tested with
Logic Pro 13 on a MacBook Air (M3, 16 GB) and a Windows 11 PC (Ryzen 9 9950X3D), wired network: **105 stereo tracks** with Kontakt 8 and Spitfire BBC Symphony Orchestra Discover, playing at the same time (tested with 1.2.0-6 to 1.2.0-12).

**You need gigabit all the way.** 30 stereo tracks already fill a 100 Mbit switch, hub or cable.

### Please note
- This is a young test version, used on one setup so far. Save your projects under a new name before you use it.
- The plugin comes as AU, VST3 and CLAP (Mac), VST3 and CLAP (Windows), VST3, CLAP and LV2 (Linux). No VST2 and AAX.
- There is no server for Linux, because it could only load plugins made for Linux. Kontakt, Spitfire and most other commercial instruments don't exist for Linux. With the Linux plugin you can use them from a Windows PC or a Mac instead.
- To go back, install the original from https://audiogridder.com.

All credit for AudioGridder goes to Andreas Pohl. Please report problems here and not to him. The fixes were made together with Claude (by Anthropic), some of them come from or were found by MistaMin.
