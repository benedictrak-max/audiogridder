# AudioGridder – unofficial community build

This is a fork of [AudioGridder](https://github.com/apohl79/audiogridder) 1.2.0 by Andreas Pohl. It is **not** an
official release and not supported by him. It makes AudioGridder work with **Logic Pro 13** and fixes freezes and dropouts.
Tested with 105 stereo tracks of Kontakt 8 and BBC Symphony Orchestra Discover, played on a Windows 11 PC (Ryzen 9 9950X3D)
from Logic on a MacBook Air M3.

AudioGridder runs plugins and instruments on another computer: for example Logic on a MacBook, with Kontakt and
orchestral libraries on a Windows PC. The plugin is available for Mac, Windows and Linux, the server for Windows and Mac.

| Plugin format | Mac | Windows | Linux |
|---|---|---|---|
| Audio Unit | ✓ | | |
| VST3 | ✓ | ✓ | ✓ |
| CLAP | ✓ | ✓ | ✓ |
| LV2 | | | ✓ |

**[Download the latest version](../../releases/latest)** · [All versions](../../releases) · [What is different](#what-is-different) · [Install](#install) · [Big projects](#tips-for-big-projects) · [VST2 and AAX](#what-about-vst2-and-aax) · [Problems](#problems)

## What is different

**Logic Pro**
- "AGridder (inst)" shows up in Logic 13 and passes the Audio Unit validation.
- Multi-output instruments work in Logic, and the outputs you pick are remembered
  ([#1191](https://github.com/apohl79/audiogridder/discussions/1191)). New tracks start with one stereo pair, one click
  gives you more.
- Tracks can be switched off, deleted or frozen in big projects without Logic hanging.
- Big projects with multi-output instruments open much faster. A bug in JUCE made Logic wait for about 0.6 seconds per track
  (fixed in newer versions of JUCE).
- Saving big projects is faster: the state of an instrument is only sent over the network if it has changed.
- Plugin automation is in time when you bounce or freeze.
- The transfer mode "Only when MIDI is playing" no longer loses controllers (such as the mod wheel) before the first note.
- Searching for servers no longer uses a full CPU core. On a Mac it was even two, one in the DAW and one in the monitor app.
  With 105 tracks on a MacBook Air M3, the monitor app went from 93% to 4% of a core and all plugins together from 174% to 64%.

**Freezes**
- Instruments that print log messages (such as Kontakt 8) no longer freeze after a few instrument changes.
- No deadlock with VST3 plugins that ask the host for a restart while they are loading or being activated.
- Plugins never wait for the network when they change many parameters at once.
- An instrument that hangs anyway is ended and reloaded when you reconnect.
- No more tracks that stay silent when many of them connect at the same time.
- If the server doesn't answer, the plugin gives up and reconnects by itself instead of blocking the DAW.
- Removing the last AudioGridder track no longer risks a hang.
- After a restart of the server all tracks come back. In big projects many of them gave up after 15 seconds while the
  server was still loading their instruments, and stayed dead.
- Quitting and restarting the server is faster with many tracks, and it can no longer get stuck while shutting down.

**Dropouts**
- A lost network packet no longer stops the audio for 200-350 ms. Audio blocks are sent ahead instead of one by one.
- Silent outputs are not sent over the network.
- Reconnecting no longer blocks the audio thread of the DAW.
- Streaming the plugin window takes less bandwidth and CPU time.
- The monitor window needs less CPU time with many tracks.

**Broken data from the network**
- Broken or nonsense messages no longer crash instruments or end the connection of a track.
- A device in the network that sends broken announcements can no longer stop the plugin from finding servers.
- Names with special characters (such as ä, č or š) are no longer cut off or garbled.

**Disk space**
- Far smaller logs with many tracks, and the server removes what crashed instruments have left behind.

**Keep samples loaded**
- Close a project and open it again: the instruments are still in the memory of the server and reconnect within seconds.
  They get unloaded after 2 hours, or if memory runs low. This needs Sandbox Mode "Chain Isolation" on the server, which is the
  default. Switch it off with "Keep Loaded on Server" in the plugin menu.

The new plugin works with the original 1.2.0 server and the other way round. You get all of the above only with both.

## Install

**On the computer that runs the instruments, install the server:**

| | File | Status |
|---|---|---|
| Windows, 64 bit | `AudioGridderServer_..._Windows.exe` | **Tested, works** |
| Mac, Apple silicon | `AudioGridderServer_..._macOS-AppleSilicon.pkg` | Not tested yet |
| Mac, Intel (macOS 10.13 or newer) | `AudioGridderServer_..._macOS-Intel.pkg` | Not tested yet |

**On the computer with your DAW, install the plugin:**

| | File | Status |
|---|---|---|
| Mac, Apple silicon | `AudioGridderPlugin_..._macOS-AppleSilicon.pkg` | **Tested, works** |
| Mac, Intel (macOS 10.13 or newer) | `AudioGridderPlugin_..._macOS-Intel.pkg` | Not tested yet |
| Windows, 64 bit | `AudioGridderPlugin_..._Windows.exe` | Not tested yet |
| Linux, 64 bit x86 (Mint 21, Ubuntu 22.04, Debian 12 or newer) | `AudioGridderPlugin_..._Linux-x86_64.tar.gz` | Not tested yet |

*Tested* means one real setup: Logic Pro 13 on a MacBook Air M3 with a Windows 11 PC, using the Audio Unit. *Not tested yet* means that it builds and
passes automatic checks, but nobody has made music with it so far. If you try one of these, please
[tell me how it went](../../issues), also if it just works.

1. Quit your DAW and the AudioGridder server. The installers replace version 1.2.0 of the same component.
2. The files are **not signed** with a paid developer certificate, so your computer warns you.
   macOS: try to open the file once, then System Settings > Privacy & Security > "Open Anyway".
   Windows: "More info" > "Run anyway". GitHub shows the SHA-256 checksum next to each file of a release.
3. Logic: restart the Mac, then rescan "AGridder (inst)" in the Plug-in Manager.
4. Mac server: macOS asks for the permissions *Accessibility* and *Screen Recording*. Without them you can't see and control the
   plugin windows. Allow both, then quit the server and start it again. You have to do this after every update.
5. Linux: unpack the archive and run `./install.sh` in its folder, without sudo. Then rescan the plugins in your DAW.
   `./install.sh --uninstall` removes it.

To go back, install the original from [audiogridder.com](https://audiogridder.com).

The installers contain all formats of the plugin. If your DAW shows AGridder more than once, take the VST3 (in Logic you only see
the Audio Unit). CLAP and LV2 are new and have only been tested automatically and in Ardour (LV2). The server loads VST3 plugins,
on a Mac also Audio Units.

**Why is there no server for Linux?** It could only load plugins that are made for Linux. Kontakt, the Spitfire libraries and
most other commercial instruments don't exist for Linux, so there would be very little to run on it. The plugin is a different
story: a DAW on Linux can use it to play all of them on a Windows PC or a Mac.

## Tips for big projects

**Use gigabit all the way.** Each stereo track that plays needs about 3 Mbit/s, so a single 100 Mbit switch, hub or cable between
the two computers is full with about 30 tracks, even if both computers show 1 Gbps. If it works with a few tracks but not with
many, check this first.

**Logic: use Stereo unless you need more outputs.** When Logic closes a project, it waits about one audio buffer for every output
of every plugin. Measured with 1024 samples:

| AGridder (inst) as | Time to close one track | 105 tracks |
|---|---|---|
| Stereo | 0.02 s | about 2 s |
| Multi-Output (16x Stereo) | 0.36 s | about 38 s |

This happens whenever you open the next project or quit Logic. So use *Multi-Output* only for tracks where you really split the
sounds. Everything else, such as playing and the network load, is the same: only the outputs you switch on are sent.

**Use *Chain Isolation*** in the server settings (the default). *Plugin Isolation* can't keep the samples loaded.

## What about VST2 and AAX?

AudioGridder is open source, but VST2 is not: it belongs to Steinberg. Think of a car that still has its keyhole, but only
Steinberg makes the key. The key is a few files from their VST2 kit, and you need a signed licence to use them. Steinberg
stopped giving those out in October 2018. So there is no VST2 here, neither as a plugin nor for loading VST2 plugins on the server.

VST3 is different: Steinberg publishes it under an open source licence, so anybody may use it.

If you need VST2 plugins, keep the original 1.2.0 server. It works together with the plugin from here, but then you miss the
fixes that are part of the server.

**Why is there no AAX for Pro Tools?** Pro Tools only loads plugins that are signed with special tools, and these need a
physical iLok key. On a Mac, [MistaMin's fork](https://github.com/MistaMin/audiogridder) comes with AAX.

## Problems

Please open an [issue](../../issues) here, not in the original project. Add your DAW, both operating systems, the plugin
you loaded and the logs (macOS `~/Library/Logs/AudioGridder`, Windows `%APPDATA%\AudioGridder`, Linux `~/.audiogridder/log`). Logs contain the names of
your computers and plugins.

**Dropouts?** Use a cable, not Wi-Fi, and set the buffer to 8-12 blocks. If the log on the DAW side says "read queue empty" again
and again, packets get lost: check network drivers, cables and switches first.

## Build it yourself

GitHub builds the installers, see [build.yml](.github/workflows/build.yml). Fork this repository, enable Actions, and download
the result from the Actions tab. The prebuilt libraries come from
[audiogridder-deps](https://github.com/apohl79/audiogridder-deps).

## Credits and licences

AudioGridder is by [Andreas Pohl](https://github.com/apohl79/audiogridder) and its contributors. **If you like it, please
[donate to him](https://audiogridder.com).** The channel setup for Logic follows an idea of the
[SenadSRL fork](https://github.com/SenadSRL/audiogridder). 
The fixes in this fork were made by two: the owner of this repository tracked down the problems on a real Logic, Kontakt and
orchestral setup and tested the fixes there. **[Claude](https://claude.ai)** by Anthropic analysed the code and wrote them.
This is not an official project of Anthropic either.

Thanks to [MistaMin](https://github.com/MistaMin/audiogridder), who maintains another fork: most of the protection against
broken network data, the fix for the network discovery hanging when the last plugin is removed, and the finding that automation
arrives late when bouncing come from there.

See [LICENSES.md](LICENSES.md).

---

# Original readme

*This is the text of the original project. Some of it, such as VST2, AAX and the downloads, does not apply to this fork.*


AudioGridder is a network bridge for audio and MIDI that allows for offloading
the DSP processing of audio plugins to remote computers running macOS or
Windows. This can come in handy when mixing complex projects or running CPU
intensive instruments for instance.  AudioGridder comes with a plugin and a
server and supports VST2, VST3 and AudioUnit plugin formats. Plugins can be
hosted and accessed across the network: simply run the AudioGridder server on a
remote machine and connect your DAW using the AudioGridder plugin. This allows
you to add remote insert chains or instruments into your DAW's signal paths. The
DSP code of the loaded remote plugins will be executed on the remote machine and
the remote plugin UI's will be streamed over the wire. With AudioGridder you get
an experience very close to hosting the plugins directly in your DAW but not
using your local CPU.

For more information and intstallation instructions, please visit
[https://audiogridder.com](https://audiogridder.com).

<p align="left">
<img src="https://audiogridder.com/wp-content/uploads/2021/03/diagram-gray.png" width="500" />
</p>

# Help / Bugs / Ideas

Please report bugs, discuss ideas or ask questions in the
[discussions](https://github.com/apohl79/audiogridder/discussions) area!
Issues will only be created as a result of a discussion going forward.

:point_right: **Note: Please do NOT create issues. Please create discussion threads.**

:exclamation: You have to follow [the bug reporting guide](https://audiogridder.com/bug-reports/) when reporting bugs!

# Installation

Please find the latest installers in the 
[download](https://audiogridder.com/download/) section.

## macOS Homebrew

On macOS you can install AudioGridder via homebrew:

```
brew install audiogridder-plugin
```
```
brew install audiogridder-server
```

# Features

- VST2 / VST3 / AAX / AudioUnit (macOS only)
- Effect & Instrument plugins
- Latency compensation
- 32/64 bit float processing
- Audio over network
- Midi over network
- Unlimited remote effect plugin chains
- Streaming of plugin UIs
- Local control of remote plugin UI's
- Generic Plugin Parameter Editor
- Automation

# Compatibility

- Server: macOS 10.7+, Windows 7+
- Plugin: macOS 10.7+, Windows 7+, Linux
- AudioGridder is 64bit only
- The server supports AudioUnit (macOS only) and VST2/VST3 plugins
- The plugin is available as VST2/VST3, AAX and AudioUnit (macOS only)

# Donations

AudioGridder is free. If you use it, please consider supporting the project:

[![paypal](https://www.paypalobjects.com/en_US/i/btn/btn_donateCC_LG.gif)](https://www.paypal.com/cgi-bin/webscr?cmd=_s-xclick&hosted_button_id=MF9TGYY8P8GG4)
[![donorbox](https://d1iczxrky3cnb2.cloudfront.net/button-small-blue.png)](https://donorbox.org/audiogridder?default_interval=o)

# Contributing

Pull requests are welcome! Please follow the
[development guide](https://github.com/apohl79/audiogridder/blob/master/DEVELOP.md)
if you'd like to contribute to the project and to get started.
