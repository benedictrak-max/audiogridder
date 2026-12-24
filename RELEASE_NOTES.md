**Unofficial community build** of AudioGridder 1.2.0. For Logic Pro 13, Kontakt 8 and less than perfect networks.

### Which file do I need?
- **PC that runs the instruments:** `AudioGridderServer_..._Windows.exe`
- **Mac with your DAW** (Apple silicon): `AudioGridderPlugin_..._macOS-AppleSilicon.pkg`
- **Windows PC with your DAW:** `AudioGridderPlugin_..._Windows.exe`

The files are not signed. macOS: System Settings > Privacy & Security > "Open Anyway". Windows: "More info" > "Run anyway".

### What is new compared to the official 1.2.0
- Works in Logic Pro 13, multi-output included
- Kontakt 8 no longer freezes when you change instruments
- A lost network packet no longer causes a 200-350 ms dropout
- Instruments stay loaded on the server when you close a project
- Instruments that hang are cleaned up
- Silent outputs are not sent over the network
- Tracks can be switched off, deleted or frozen in big projects without Logic hanging
- No more tracks that stay silent when many of them connect at the same time
- Plugin automation is in time when you bounce or freeze
- New multi-output instruments start with one stereo pair, pick more in the output menu
- Network discovery no longer uses a full CPU core in big projects

### Please note
- This is a first test version. Save your projects under a new name before you use it.
- VST3 only, no VST2 and AAX. No Intel Macs, no server for macOS and Linux.
- To go back, install the original from https://audiogridder.com.

All credit for AudioGridder goes to Andreas Pohl. Please report problems here and not to him.
