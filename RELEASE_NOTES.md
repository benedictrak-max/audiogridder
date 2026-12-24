**Unofficial community build** of AudioGridder 1.2.0. For Logic Pro 13, Kontakt 8 and less than perfect networks.

### Which file do I need?
- **PC that runs the instruments:** `AudioGridderServer_..._Windows.exe`
- **Mac with your DAW** (Apple silicon): `AudioGridderPlugin_..._macOS-AppleSilicon.pkg`
- **Windows PC with your DAW:** `AudioGridderPlugin_..._Windows.exe` (**untested**, feedback is welcome)

The files are not signed. macOS: System Settings > Privacy & Security > "Open Anyway". Windows: "More info" > "Run anyway".

### What is new compared to the official 1.2.0
**Logic Pro**
- Works in Logic Pro 13, multi-output included
- New multi-output instruments start with one stereo pair, pick more in the output menu
- Tracks can be switched off, deleted or frozen in big projects without Logic hanging
- Big projects with multi-output instruments open much faster, about 0.6 seconds less per track (new in 1.2.0-12)
- Saving big projects is faster
- Plugin automation is in time when you bounce or freeze

**Freezes**
- Kontakt 8 no longer freezes when you change instruments
- No more tracks that stay silent when many of them connect at the same time
- Instruments that hang are ended and reloaded, and the plugin reconnects by itself
- After a restart of the server all tracks come back, also in big projects where loading takes minutes (new in 1.2.0-12)
- Quitting and restarting the server is faster with many tracks and can no longer get stuck (new in 1.2.0-12)

**Dropouts and speed**
- A lost network packet no longer causes a 200-350 ms dropout
- Reconnecting no longer blocks the audio of the DAW
- Silent outputs are not sent over the network
- Plugin windows need less bandwidth and CPU time
- The monitor window needs less CPU time with many tracks
- Searching for servers no longer uses a full CPU core, on a Mac even two. On the MacBook Air below
with 105 tracks: monitor app 93% -> 4%, plugins 174% -> 64% of a core

**Disk space**
- Far smaller logs with many tracks, and the server removes what crashed instruments have left behind

**Keep samples loaded**
- Close a project and open it again: the instruments are still loaded on the server

### Tested with
Logic Pro 13 on a MacBook Air (M3, 16 GB) and a Windows 11 PC (Ryzen 9 9950X3D), wired network: **105 stereo tracks**
with Kontakt 8 and Spitfire BBC Symphony Orchestra Discover, playing at the same time (tested with 1.2.0-6 to 1.2.0-12).

**You need gigabit all the way.** 30 stereo tracks already fill a 100 Mbit switch, hub or cable.

### Please note
- This is a young test version, used on one setup so far. Save your projects under a new name before you use it.
- The plugin comes as AU and VST3 (Mac) and VST3 (Windows), no VST2 and AAX. No Intel Macs, no server for macOS and Linux.
- To go back, install the original from https://audiogridder.com.

### Want a Mac server or Linux?
Not available yet. If you'd really use one, [open an issue](https://github.com/benedictrak-max/audiogridder/issues) and tell
me your setup. If there's interest, maybe I'll look into it, and kindly ask Claude to look into it with me.

All credit for AudioGridder goes to Andreas Pohl. Please report problems here and not to him. The fixes were made together
with Claude (by Anthropic), two of them come from or were found by MistaMin.
