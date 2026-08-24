# LittleGPTracker fork work

This repository is the durable home for the custom LittleGPTracker/Piggy work,
including the handheld application changes and the Piggy VST3/Ableton bridge
derived from them.

## Branch identity

- Current integration branch: `codex/piggy-vst3`
- Handheld feature baseline: `codex/littlegptracker-stability-reverb`
- Base: upstream `master` at `877cd7a`
- Existing local baseline retained: `f861237` (`Fix PSP stability and project persistence`)
- Personal fork: `mkw2000/LittleGPTracker`
- Source fork remote: `djdiskmachine/LittleGPTracker` (`djdiskmachine`)
- Original project remote: `Mdashdotdashn/LittleGPTracker` (`upstream`)

The existing baseline and handheld commits are kept intact. Plug-in and
Extension work is layered on top in focused commits so each behavior can be
reviewed, reverted, or cherry-picked independently.

## Included work

### Realtime track effects

- Adds allocation-free per-track processing after instrument playback and before each channel mix bus.
- Adds tempo-synced stereo Echo (`ECHO`, `ETIM`, `EFBK`), chorus (`CHOR`), flanger (`FLNG`), and a compact room reverb (`RVRB`).
- Adds persistent per-instrument Echo send, feedback, fine delay time (in sixteenths of a phrase step), and ping-pong controls. Phrase/table commands can still override those defaults on a track.
- Routes the commands from both phrases and tables without changing the project file format.
- Keeps all effects disabled until commanded, preserving the sound of existing projects.

### Handheld sampling and sequencing

- Adds a compact waveform editor for up to 16 persistent manual slices while retaining the existing equal-slice behavior for old projects.
- Adds `SELECT` slice audition, `R+UP` transient auto-slicing, cursor-centered `L+UP`/`L+DOWN` waveform zoom, and incremental cursor redraws to reduce PSP scrubbing flicker.
- Adds `R+A` to extract the selected slice into the next free instrument and `R+DOWN` to extract every slice. Extracted instruments share the source WAV, preserve the source instrument's sound settings, and get independent one-shot start/end bounds without changing the source instrument.
- Adds explicit `Resample mix` capture in Instrument View. It records the stereo master, including realtime effects, into a numbered project WAV and assigns it to the selected instrument when playback stops.
- Adds phrase-note probability with `PROB --bb`; `00` never triggers, `FF` always triggers, and a failed note leaves the currently playing voice alone.

### PSP lifecycle and diagnostics

- Moves callback registration until after application and audio initialization.
- Adds a suspend/resume state machine with semaphores so the main thread tears down and restores SDL audio safely.
- Validates the negotiated SDL audio format and fences audio callbacks during shutdown.
- Rotates the previous `lgpt.log` to `lgpt-prev.log` at boot, caps each file at 256 KiB, and records detailed save/import breadcrumbs.
- Keeps the PSP executable in user mode; PSPSDK's kernel exception handler is intentionally not linked because real firmware rejects its `ForKernel` imports.

### Native reverb rendering

- Replaces the external FFmpeg PrintFX path with a small native stereo reverb renderer.
- Keeps preset selection, wet amount, and tail length non-destructive.
- Adds an explicit `Render reverb` action in Instrument View.
- Preserves the source WAV and chooses a numbered output name when needed.
- Validates the rendered sample before assigning it to the instrument.

### Import, persistence, and UI safety

- Reuses an already-imported WAV instead of copying a duplicate into the project.
- Stops preview I/O before import, guards empty directory selections, and releases directory handles.
- Adds save breadcrumbs and safer per-line file logging.
- Makes mixed variable/action fields safe to inspect through the base `UIField` interface.
- Corrects the shared `MAX` helper, which previously clamped positive values to zero.

### PSP performance

- Uses PSP directory metadata directly and caches path types, avoiding repeated Memory Stick `stat` calls while browsing.
- Uses stable O(n log n) list sorting and avoids duplicating every visible browser path.
- Reads WAV previews ahead in bounded 4096-frame blocks instead of reading on nearly every audio slice.
- Reuses mixer iterators and scratch buffers and fast-paths the default fixed-point output path.
- Disables per-button event logging in release PSP builds, including when an older external config enables it.

### PSP slice-preview controls

- Adds a first-class `/event/select` control node and dispatch path rather than
  relying on a modal-specific shortcut.
- Maps physical PSP `SELECT` (`but:0:10`) to slice preview and includes an
  application fallback for older resource packs whose `mapping.xml` lacks the
  new entry.
- Routes preview through the temporary master-bus preview path so it is audible
  without altering the project or current playback state.
- Keeps selected-slice extraction on `R+A` and moves extract-all to `R+DOWN`,
  leaving `SELECT` dedicated to audition.

### macOS application

- Adds a native arm64 SDL2 build and app-bundle packaging.
- Preserves Piggy's 320x240, 4:3 presentation with dynamic integer scaling
  instead of baking in one fixed window multiplier.
- Adds fullscreen toggling and controller discovery through the existing
  Piggy mapping/control path.

### Piggy VST3

- Adds a Redux-style VST3 instrument built from this checkout's custom Piggy
  behavior rather than from an upstream stable release.
- Provides three workflows: load a WAV as a new editable part, import the first
  arranged lane from `.lgptsav` into compact editable banks, or load a complete
  eight-track project for full-fidelity playback.
- Implements 16-slot phrase and chain banks, 16 three-lane table slots,
  probability, delayed/retriggered notes, HOP flow, launcher modes, quantized
  triggering, gate/latch/one-shot note-off policies, and Ableton transport sync.
- Ports the custom sampler, manual slicing, reverse/loop behavior, filter,
  crusher, feedback, echo, chorus, flanger, reverb, mixer and command routing
  into instance-owned plug-in state.
- Exposes a stereo master plus eight post-track-FX stereo stems in full-project
  mode. Project volume, pregain, filters, master attenuation and soft clipping
  are preserved on the main mix.
- Emits sequenced MIDI with configurable channel, velocity scale and Piggy-slice
  note length, including imported MIDI program/CC/velocity behavior.
- Embeds the selected WAV or deduplicated full-project sample package in VST3
  state so Live Set recall does not depend on the original source paths.
- Uses the custom checkout's native tracker interaction model: arrows navigate,
  hold A plus arrows edits, commands use Piggy's ordering/alphabet jumps, and a
  movable caret edits individual digits inside four-digit hex parameters.
- Supports the same edit model from keyboard and gamepad, with mouse selection
  and waveform marker editing as plug-in conveniences.

### Piggy Bridge Ableton Extension

- Imports either one lane or all eight Piggy lanes as editable Live MIDI while
  preserving placement, transpose, groove timing, DLAY, MVEL, probability,
  tempo and STOP. HOP is reported and linearized because static clips have no
  equivalent control flow.
- Exports a Live MIDI clip as a structurally valid monophonic `.lgptsav`, with
  deterministic chord reduction.
- Commits selected Piggy lanes over the Arrangement selection to new pre-FX
  audio tracks through the Extension render/resource APIs.
- Keeps VST3 insertion manual because Ableton Extensions SDK beta.1 only
  inserts native Live devices.
- Generates local beta.1 SDK/CLI package tarballs from the supplied SDK ZIP;
  these proprietary build inputs remain ignored rather than being committed.

## Validation

Slice audition/extraction, transient detection, waveform zoom/incremental redraw, and instrument Echo controls checked on 2026-08-20:

- `git diff --check` passed.
- `make PLATFORM=MACOS -j4` produced and signed the arm64 app bundle.
- `make PLATFORM=PSP -B -j4` completed with the installed PSPDEV toolchain and produced a new `projects/buildPSP/EBOOT.PBP`; preview controls, transient sensitivity, redraw smoothness, and Echo load still require a real-PSP pass.

Realtime FX checks run on macOS on 2026-08-19:

- C++03 impulse tests passed for default-off bit-exact bypass, tempo-step Echo timing, chorus, flanger, reverb tails, and reset behavior.
- `make PLATFORM=MACOS -j4` produced and signed the arm64 app bundle.
- The built app completed a local startup smoke test.
- A fresh `make PLATFORM=PSP -j4` build passed with PSPDEV v20260801 and produced `projects/buildPSP/EBOOT.PBP`; real-device audio-load testing remains pending.

Waveform slicing, resampling, and probability checks run on macOS on 2026-08-19:

- `make PLATFORM=MACOS -j4` produced and signed the arm64 app bundle, and the app passed a local startup smoke test.
- A fresh `make PLATFORM=PSP -j4` completed with the installed PSPDEV toolchain and produced a new `projects/buildPSP/EBOOT.PBP`.
- Manual interaction, capture timing, Memory Stick write speed, and playback load still require a real-PSP pass.

The following checks were run on macOS on 2026-08-11:

- `git diff --check` — passed.
- C++03 syntax check for `InstrumentView.cpp`, `FxPrinter.cpp`, and `NativeReverb.cpp` with the vendored SDL include path — passed with legacy TinyXML, enum, and `sprintf` warnings.
- `make` from `projects` — blocked by the checkout's existing generated dependency files (`Logger.d: missing target pattern`).
- Fresh `make BUILD=buildRASPICodex` — compiled the new crash-context/logging sources, then stopped because this Mac does not have the RASPI build's SDL1 header (`SDL/SDL.h`).

Piggy VST3 and Extension checks run on macOS on 2026-08-24:

- The CMake VST3 build completed and the host-core CTest suite passed.
- pluginval passed at strictness level 10 for scan, lifecycle, audio processing,
  state restoration, automation, parameter thread safety, buses, and fuzzing.
- Piggy Bridge's TypeScript build and seven import/export tests passed, and the
  Ableton SDK CLI produced `Piggy-Bridge-0.2.0.ablx`.
- The packaged, built, and system-installed VST3 executable hashes matched and
  the bundle passed strict deep code-signature verification.
- The combined macOS release is written to
  `build/release/Piggy-0.2.0-macos.zip`.
- Physical-controller editing and the final Ableton workflow remain manual host
  acceptance checks; automated validation does not establish either one.

The PSP target builds with PSPDEV/PSPSDK. Run this from `projects` on a PSP build host:

```sh
make PLATFORM=PSP
```

Before treating a release as verified, test boot and suspend/resume on real hardware, WAV import of an existing project sample, and all four native reverb presets.

## Maintenance workflow

```sh
git switch codex/piggy-vst3
git pull --ff-only
git status --short
```

Use `codex/littlegptracker-stability-reverb` when maintaining only the handheld
baseline; use `codex/piggy-vst3` for the integrated handheld, plug-in, and
Extension product. Keep new fixes in focused commits, update `CHANGELOG`, and
add the relevant validation command here when platform-specific verification
changes.
