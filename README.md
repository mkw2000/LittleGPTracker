# Little Piggy Tracker

![Piggy](https://avatars.githubusercontent.com/u/180156201?s=400&u=ebb53bdea61a025edce0c3782ac75b532dd65dd7&v=4)

**Little Piggy Tracker** (f.k.a _'LittleGPTracker'_) is a music tracker optimised to run on portable game consoles. It is currently running on Windows, MacOS (intel/arm) & Linux, PSP, Miyoo Mini, and a collection of other retro gaming handhelds.

It implements the user interface of [littlesounddj](https://www.littlesounddj.com/lsd/index.php) and precedes [M8 tracker](https://www.dirtywave.com), two popular trackers greatly loved in the tracker community.

All versions are available for free under the [GPLv3 License](LICENSE). If you like the project and want to contribute, don't hesitate to make a pull request for this repo.

## About This Fork

This build is derivative of the work of the original author `m-.-n`
aka [Marc Nostromo](https://github.com/Mdashdotdashn/LittleGPTracker).
The original work and releasing the source code has laid the foundation for everything in this repo.

The fork is designed to remain backward-compatible with old projects, but
please keep backups of cherished work. Automated builds and tests do not replace
the real-device checks called out in the fork documentation. &#9829;

This is the `mkw2000` fork. Its current development branch is
`codex/piggy-vst3`, based on the custom handheld/stability work in
`codex/littlegptracker-stability-reverb`. The custom checkout—not upstream
stable Piggy—is also the source of truth for the included VST3 and Ableton
Extension.

### Fork highlights

- **Handheld sampling:** persistent manual slice markers, waveform editing,
  transient auto-slicing, slice audition/extraction, and master-output
  resampling directly into a numbered project WAV.
- **Expanded sequencing:** per-row `PROB`, delayed/retriggered notes, custom
  tables, and MIDI command handling while retaining a backward-compatible
  project schema and joypad-first workflow.
- **Realtime and rendered effects:** tempo-aware echo, chorus, flanger, room
  reverb, filtering, crusher and feedback processing, plus non-destructive
  native reverb rendering without an FFmpeg subprocess.
- **PSP-focused hardening:** safer suspend/resume, bounded/rotated logs, safer
  project and sample import, faster Memory Stick browsing/preview I/O, reduced
  mixer allocation, and a complete PSP `SELECT` event path for slice preview.
- **Modern macOS support:** native arm64 SDL2 build, dynamic 4:3 scaling,
  fullscreen behavior, and controller input through Piggy's normal mapping
  path.
- **Piggy for Ableton:** a Redux-style VST3 with editable parts, full
  eight-track project playback, nine stereo outputs, portable embedded
  samples, MIDI output, native Piggy tracker controls, and a two-way Ableton
  Extension.

The detailed inventory, compatibility notes, validation, and remaining
hardware checks live in [LittleGPTrackerFork.md](docs/LittleGPTrackerFork.md).

## Releases

### Current Builds

Latest releases from this fork here:

- [mkw2000/LittleGPTracker releases](https://github.com/mkw2000/LittleGPTracker/releases)
- Local Piggy VST3/Extension packages are produced under `build/release/`.


## Documentation

All the relevant documentation is organized in the
[documentation index](docs/README.md).

Recommended reading to get you started:

- [What is Little Piggy Tracker](docs/wiki/What-is-LittlePiggyTracker.md)
- [Quick-Start Guide](docs/wiki/quick_start_guide.md)
- [Little Piggy Tracker Configuration](docs/LittlePiggyTrackerConf.md)
- [Tips and Tricks](docs/wiki/tips_and_tricks.md)

## Piggy for Ableton

This fork also contains a Redux-style Piggy VST3 and an Ableton Extension
companion built from this checkout's custom sequencer, tables, slicing,
probability, effects, mixer, and project format—not upstream stable Piggy.

The VST3 can run as an editable single part, import the first arranged lane
from a Piggy project, or play a complete eight-track project. Its main stereo
mix and eight post-track-FX stems can be routed separately in Live. Editable
parts can emit MIDI to another Live instrument, and samples are embedded in
plug-in state for portable Set recall.

The Piggy Bridge Extension imports Piggy arrangements as editable Live MIDI,
exports a Live MIDI clip as a Piggy project, and commits selected Piggy lanes
to pre-FX audio tracks. Ableton Extensions SDK beta.1 cannot insert a
third-party VST automatically, so adding Piggy VST3 remains a manual step.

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
