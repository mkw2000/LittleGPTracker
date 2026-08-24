# Little Piggy Tracker

![Piggy](https://avatars.githubusercontent.com/u/180156201?s=400&u=ebb53bdea61a025edce0c3782ac75b532dd65dd7&v=4)

**Little Piggy Tracker** (f.k.a _'LittleGPTracker'_) is a music tracker optimised to run on portable game consoles. It is currently running on Windows, MacOS (intel/arm) & Linux, PSP, Miyoo Mini, and a collection of other retro gaming handhelds.

It implements the user interface of [littlesounddj](https://www.littlesounddj.com/lsd/index.php) and precedes [M8 tracker](https://www.dirtywave.com), two popular trackers greatly loved in the tracker community.

All versions are available for free under the [GPLv3 License](LICENSE). If you like the project and want to contribute, don't hesitate to make a pull request for this repo.

## About This Fork

This build is derivative of the work of the original author `m-.-n`
aka [Marc Nostromo](https://github.com/Mdashdotdashn/LittleGPTracker).
The original work and releasing the source code has laid the foundation for everything in this repo.

All implemented features have been tested not to break old
projects but make sure to backup your old cherished work
just to be safe &#9829;

## Releases

### Current Builds

Latest releases from this fork here:

- [Releases](https://github.com/djdiskmachine/LittleGPTracker/releases)


## Documentation

All the relevant documentation can be found in [Docs](docs) directory.

Recommended reading to get you started:

- [What is Little Piggy Tracker](docs/wiki/What-is-LittlePiggyTracker.md)
- [Quick-Start Guide](docs/wiki/quick_start_guide.md)
- [Little Piggy Tracker Configuration](docs/LittlePiggyTrackerConf.md)
- [Tips and Tricks](docs/wiki/tips_and_tricks.md)

## Piggy for Ableton

This fork also contains a Redux-style Piggy VST3 and an Ableton Extension
companion built from this checkout's custom sequencer, tables, slicing,
probability, effects, mixer, and project format—not upstream stable Piggy.

- [Build and usage guide](docs/plugin/BUILDING.md)
- [Piggy VST3 quick start and regular-Piggy screen map](docs/plugin/QUICKSTART.md)
- [Architecture](docs/plugin/ARCHITECTURE.md)
- [Manual Ableton acceptance checklist](docs/plugin/ABLETON_ACCEPTANCE.md)

## PSP Development Build

Builds require the [PSPDEV toolchain](https://github.com/djdiskmachine/pspdev) and Python 3 with Pillow. On Ubuntu, install the host dependencies with:

```sh
sudo apt install -y build-essential cmake pkgconf libusb-0.1 libgpgme11 \
  libarchive-tools fakeroot python3 python3-pillow
```

After installing the toolchain, set `PSPDEV` to its installation directory and add its `bin` directory to `PATH`:

```sh
export PSPDEV="$HOME/pspdev"
export PATH="$PSPDEV/bin:$PATH"
```

From the repository root, perform a clean build from `projects`:

```sh
cd projects
make PLATFORM=PSP clean
make PLATFORM=PSP -j4
```

The finished PSP package is written to `projects/buildPSP/EBOOT.PBP`. Use the clean build when switching branches or after updating the PSP toolchain. Some PSP SDK versions generate malformed incremental `.d` dependency files, which can cause `make PLATFORM=PSP` to fail before compilation; `make PLATFORM=PSP clean` removes those generated files.

## Features per platform

| Platform    | MIDI_Possible | MIDI_enabled | Soundfonts | Note                                 |
|-------------|---------------|--------------|------------|--------------------------------------|
| PSP         | NO            | NO           | YES        | [See notes](projects/resources/PSP/INSTALL_HOW_TO.txt) |
| DEB         | YES           | YES          | YES        |                                      |
| X64         | YES           | YES          | MAYBE      |                                      |
| X86         | YES           | YES          | YES        |                                      |
| STEAM       | YES           | YES          | MAYBE      |                                      |
| MIYOO       | NO            | NO           | YES        | Port by [Nine-H](https://ninethehacker.xyz) |
| W32         | YES           | YES          | YES        | Built in VS2008 with love            |
| RASPI       | YES           | YES          | YES        | Versatile platform                   |
| CHIP        | YES           | YES          | YES        | [See notes](projects/resources/CHIP/INSTALL_HOW_TO.txt) |
| BITTBOY     | MAYBE         | NO           | YES        |                                      |
| GARLIC      | NO         | NO           |NO        | No longer maintained, use Portmaster|
| GARLICPLUS  | MAYBE         | NO           | YES        | Port by [Simotek](http://simotek.net)|
| RG35XXPLUS  | MAYBE         | NO           | YES        | Port by [Simotek](http://simotek.net)|
| MACOS       | YES           | YES          | MAYBE      | Port by [clsource](https://genserver.social/clsource) |

* **MIDI functionality __greatly__ depends on kernel support, please feature request your favourite OS maintainer =)**
* **The built-in instrument reverb is rendered natively on this fork; it preserves the source WAV and does not require an external FFmpeg process.**
* **Use Instrument View's explicit `Render reverb` action after selecting a preset, wet amount, and tail length.**
* **Instrument View now includes a joypad-first manual waveform slicer and `Resample mix`, which records the realtime master output to a new numbered WAV and assigns it to the current instrument.**
* **Use `PROB --bb` on phrase rows for note probability (`00` never, `FF` always).**
