# Piggy VST3 and Ableton Extension

If the plug-in is already installed and you want to understand the editor,
start with [QUICKSTART.md](QUICKSTART.md). This document is the build and
technical usage reference.

Piggy builds from this repository's custom checkout and the pinned DPF
submodule. It does not fetch or substitute upstream LittleGPTracker sources.

```sh
git submodule update --init --recursive
cmake -S . -B build/plugin -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build/plugin -j4
ctest --test-dir build/plugin --output-on-failure
```

The signed local bundle is produced at:

```text
build/plugin/bin/Piggy.vst3
```

On macOS, install it for all users at:

```text
/Library/Audio/Plug-Ins/VST3/Piggy.vst3
```

Build the optional Piggy Bridge from the supplied Ableton SDK beta ZIP:

```sh
cd extensions/piggy-bridge
npm run setup-sdk -- /path/to/extensions-sdk-1.0.0-beta.1.zip
npm install
npm test
npm run package
```

This produces `Piggy-Bridge-0.2.0.ablx`. Ableton's SDK beta.1 requires Node
24.16 or newer and a compatible Live beta with Extension Host. Install the
archive by dropping it onto the Extensions page in Live's settings. The SDK
packages are local build inputs and are never committed.

To build, validate, and zip both deliverables on macOS:

```sh
plugin/scripts/package-macos-release.sh
```

The editable part workflow is:

1. Add **Piggy** as a VST3 instrument.
2. Click **[I] PART** (or press `I`) to import the first arranged project lane
   as editable 16-slot phrase, chain, and table banks. Click **[P] PROJECT**
   (or press `P`) for read-only, full eight-track playback, or **[L] LOAD WAV**
   (or press `L`) to start a fresh sampler part.
3. Start Live's transport to run the 16-row phrase in host sync.
4. Use the arrow keys to navigate rows and logical fields. Hold `A` plus
   Left/Right for fine edits and `A` plus Up/Down for coarse edits. On a
   four-digit parameter, `A` plus Left/Right moves Piggy's internal digit caret
   and `A` plus Up/Down edits that digit. Tap `A` for Piggy's paste-last/action
   behavior; Enter/Space activate immediately, `C` cycles commands, and
   `S`/Delete clears. Press `T` to switch among Phrase, Chain, Table, Sample,
   Effects, Slices, MIDI, and Performance pages. `[`/`]` select the current
   16-slot bank entry. Gamepad uses the same D-pad/A-modifier model; B clears,
   X changes page, Y cycles commands, and the shoulders change bank slots.
5. In Phrase or Chain launcher mode, MIDI notes from the configurable trigger
   base launch slots 0-F with velocity, transpose, gate/latch/one-shot, and
   slice/step/beat/bar quantization. Follow mode auditions and transposes the
   selected phrase. Route Piggy's MIDI output to another Live instrument when
   a MIDI-only or hybrid sequencer part is desired.

The MIDI page sets the instance's 1-16 output channel, velocity scale, and
note length in Piggy slices. A zero length sustains until the next note; an
imported MIDI instrument initializes these controls from its saved channel,
volume, and note-length values.

Supported assets are mono or stereo RIFF/WAVE files containing 8/16/24/32-bit
integer PCM or 32-bit float PCM. The selected WAV is embedded into VST3 state
for portable Live Set recall; individual files are capped at 256 MiB.

The editable performance-command set is `ARPG`, `VOLM`, `PTCH`, `PAN `,
`PLOF`, `LPOF`, `DLAY`, `RTRG`, `IRTG`, `KILL`, `HOP `, `PROB`, `TABL`,
`FLTR`/`FCUT`/`FRES`, `CRSH`, `ECHO`/`ETIM`/`EFBK`, `CHOR`, `FLNG`, `RVRB`,
`FBMX`/`FBTN`, `LEGA`, `PFIN`, `MVEL`, `MDCC`, `MDPG`, and `STOP`.
Parameters are four hexadecimal digits, matching Piggy. The table advances at
Piggy's six internal slices per phrase step and each lane keeps its own cursor.
The high byte of the custom volume, pan, pitch, filter, feedback, legato, and
fine-pitch commands drives realtime ramps rather than block-rate jumps.

Editable-part import compacts up to 16 chains, phrases, and referenced tables
from the first arranged song lane, rewriting local references while preserving
chain transpose, probability, and both command columns. Sample instruments also
bring across tuning, level/pan, playback region, loop/reverse mode, automatic or
manual slices, filter/crusher settings, and custom echo settings. Piggy resolves
the sample beside the project and in common `samples`/`Samples` subdirectories,
then embeds the resolved WAV and editable banks in VST3 state. MIDI instruments
import as sequencer-only parts. The importer accepts both the custom
checkout's current plain-XML saves and the older length-prefixed LZ-compressed
`.lgptsav` format.

Loading with **P** activates full-project playback. Piggy follows all eight
song columns through their chains and phrases, using each track's groove,
transpose, probability, delay, table and instrument state. The main stereo bus
contains the project mix; eight additional stereo buses named **Track 1**
through **Track 8** expose post-instrument/track-FX stems for Ableton routing.
Loading a standalone WAV switches back to the editable single-part workflow.
The VST3 state embeds a deduplicated package of every resolved project WAV, so
full-project recall does not require the original sample folders.

Project mode is intentionally read-only in the compact VST editor: it is the
full-fidelity playback/multi-output path. Load a WAV to return to the editable
part engine, or use Piggy Bridge when the goal is editable Live MIDI. This
separation prevents single-part edits from appearing to modify an unrelated
eight-track project snapshot.

Piggy Bridge adds import actions to MIDI-track and arrangement context menus.
It can create one or all eight Live MIDI tracks while preserving
static song/chain/phrase placement, tempo, transpose, groove timing, DLAY,
MVEL, probability, and STOP. HOP is reported and linearized. Add Piggy VST3 to
the first track manually when full-fidelity sample playback is required; SDK
beta.1 only inserts native Live devices.

The Extension also adds **Export Clip to Piggy Project…**, producing a valid
monophonic `.lgptsav` with deterministic chord reduction, plus **Commit Piggy
Stem(s) Pre-FX**, which renders the selected Arrangement range into new audio
tracks before downstream Live effects.

Use [ABLETON_ACCEPTANCE.md](ABLETON_ACCEPTANCE.md) for the manual host pass.
