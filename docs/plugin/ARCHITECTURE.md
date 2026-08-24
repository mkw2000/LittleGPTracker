# Piggy plugin architecture

Piggy is a Redux-like instrument built from this repository's custom
LittleGPTracker fork. The current checkout, including its manual slicing,
master resampling, `PROB`, reverse playback, realtime `TrackFx`, native reverb,
mixer, and PSP-oriented workflow, is the behavioral source of truth. Upstream
stable LittleGPTracker is not the implementation base.

## Product boundary

The primary product is a VST3 instrument. A default instance behaves as one
host-triggerable Piggy part: phrases, chains, tables, samples, and outgoing
MIDI live inside the instrument while the DAW supplies arrangement, mixing,
automation, and effects. Full eight-track project mode and an Ableton transfer
Extension are implemented as separate layers over the same project schema.

The runtime is split into three layers:

1. `PiggyEngine`: instance-owned, deterministic, preallocated sequencing and
   fixed-point DSP. It performs no filesystem, UI, device MIDI, logging, heap
   allocation, or locking during `process`.
2. Host adapters: VST3 first, then the existing macOS/PSP audio applications.
   Adapters translate transport, audio buses, MIDI events, state, and input.
3. Off-thread services: `.lgptsav` codec, sample loading, preset packaging,
   resample writing, and Ableton transfer operations.

The intended shared API is:

```cpp
prepare(sampleRate, maxBlockFrames);
setProject(ProjectSnapshot);
start(StartRequest, TransportState);
stop();
process(frames, TransportState, AudioBuses, MidiEventSink);
enqueue(EditCommand);
readPlaybackSnapshot();
```

## Current host implementation

`plugin/src/core/HostTransport.*` converts arbitrary host buffers into the
custom engine cadence: four phrase steps per quarter note and six table/audio
slices per step. It follows host musical position across variable block sizes,
transport starts, seeks, and loop discontinuities without allocating.

`plugin/src/core/PhraseState.*` provides the first lock-free state boundary.
Each 16-row note/velocity/probability/two-command record is atomically readable
by the audio thread and round-trips through versioned, backward-compatible host
state. `CommandState.*` and `TablePlayback.*` add the custom checkout's 16-row,
three-lane tables with independent positions and `HOP` counters.

`plugin/src/core/SampleVoice.*` is an instance-owned, allocation-free extraction
of the custom fork's pitched sample playback, including mono/stereo mapping,
interpolation, Piggy's byte-domain volume/pan law, forward and reverse regions,
looping, and ping-pong playback. `WavSample.*` performs off-thread WAV decoding.
The VST3 stores both the selected path and an embedded copy of the original WAV
so a host project does not silently depend on that source path remaining valid.

The VST3 implements the complete single-part host contract: real sample audio,
incoming MIDI audition, outgoing MIDI sequencing, host transport timing,
probability, parameters, portable state, multiple instances, and embedded UI.
The current realtime command layer implements `ARPG`, `VOLM`, `PTCH`, `PAN `,
`PLOF`, `LPOF`, `DLAY`, `RTRG`, `IRTG`, `KILL`, `HOP `, `PROB`, `TABL`, and
`STOP`, plus
the custom fork's `FLTR`/`FCUT`/`FRES`, `CRSH`, `ECHO`/`ETIM`/`EFBK`, `CHOR`,
`FLNG`, `RVRB`, `FBMX`/`FBTN`, `LEGA`, and `PFIN` audio commands, and
`MVEL`/`MDCC`/`MDPG` MIDI commands. Instrument and track effects are separate,
instance-owned processors; all delay/reverb storage is allocated in `prepare`,
and no legacy service singleton is linked into the host.
Single-part MIDI output has host-saved channel, velocity-scale, and slice-length
controls; imported MIDI instruments initialize those values from the project.

`plugin/src/PiggyUI.cpp` presents those engines as a compact eight-page editor
rather than reproducing the handheld screen geometry. Its interaction rules do
come directly from the custom checkout: arrows move between logical fields,
A-modified arrows edit, commands follow `CommandList.cpp` ordering and alphabet
groups, and four-digit values retain `UIBigHexVarField`'s movable nibble caret.
The macOS gamepad bridge feeds the same edit path as the keyboard; mouse and
Tab/Enter shortcuts are additive host conveniences.

`plugin/src/project/ProjectSnapshot.*` and `ProjectCodec.*` now form the
off-thread full-project boundary. The XML loader is bounded to the same 16 MiB
limit as Piggy and decodes this checkout's song/chain/phrase buffers, 128
three-lane tables, 32 grooves, mixer values, sample/MIDI instruments, manual
slice markers, and custom echo/rendered-reverb fields. Named future values are
retained instead of silently discarded. The codec bounds-checks and imports
both current plain XML and the legacy length-prefixed LZ stream.

`plugin/src/project/PartCompiler.*` projects the first arranged song lane into
the editable runtime. It compacts up to 16 referenced chains, phrases, and
tables, rewrites local references, copies both command columns and probability,
and selects the lane's referenced sample or MIDI instrument. This is distinct
from full-project loading: `I` creates an editable Redux-style part, while `P`
activates the read-only eight-lane engine. Project/sample decoding stays off the
realtime path and portable host state embeds the resolved sample and bank data.

`ProjectSequencer`, `ProjectRuntime`, and `ProjectEngine` now consume that full
snapshot directly. The sequencer owns eight independent song/chain/phrase and
groove cursors, deterministic probability state, delayed notes, HOP flow and
last-instrument state. Runtime compilation resolves and deduplicates all sample
assets off-thread. The engine owns eight sampler, instrument-FX, table and
track-FX lanes and renders a master stereo mix plus eight post-track-FX stereo
stems. MIDI instruments leave the VST3 with their stored channels, volume,
program/CC commands and note lengths. A project load activates this engine;
standalone WAV loading retains the focused single-part engine.

Project mixer playback preserves channel volume and pregain before track FX,
the custom 20/90 Hz high-pass and saved low-pass values, master attenuation,
and the four soft-clip curves. The individual VST3 stems are post-track-FX and
pre-master; the main stereo output receives the saved master processing.

`extensions/piggy-bridge` is the non-realtime Live companion. It reads plain
or legacy-compressed custom projects, including Piggy's chunked/RLE XML
buffers, and creates editable one- or eight-track Live MIDI arrangements with
tempo, transpose, groove, DLAY, MVEL, probability, and STOP. HOP control flow
is explicitly linearized because a static Live clip has no equivalent. SDK
beta.1 cannot insert third-party plug-ins, so VST3 insertion remains manual.
The same Extension exports Live MIDI clips to structurally valid Piggy projects
and uses the SDK's pre-FX render/resource APIs to commit selected Piggy lanes to
new Live audio tracks.

## Extraction rules

- Preserve `.lgptsav` compatibility and all custom project fields.
- Move playback coordinates out of UI `ViewData` into explicit engine state.
- Replace process-global `Player`, `SyncMaster`, mixer, groove, tables, sample
  pool, filters, feedback, and MIDI queues with instance-owned runtime objects.
- Preserve Piggy's sequence-before-render ordering at each internal slice.
- Preallocate mixer scratch, delay/reverb storage, voices, and MIDI queues in
  `prepare`.
- Compile immutable sample/project snapshots off the audio thread and swap them
  at safe boundaries.
- Give probability an explicit deterministic seed so realtime playback and
  offline bounce can match.
- Keep the existing macOS and PSP applications using the shared engine; do not
  fork behavior into a plugin-only rewrite.

## Verification gates

- Host-core tests at 44.1, 48, and 96 kHz and block sizes
  `1/17/64/127/512/1024`.
- Golden renders for phrases, chains, tables, groove, probability, slicing,
  reverse, filters, `TrackFx`, and mixer routing.
- Two or more simultaneous plugin instances with independent state.
- VST3 MIDI events verified with frame offsets in Ableton Live.
- Live Set close/reopen restores phrase/project and portable samples.
- Existing macOS and PSP builds stay green throughout extraction.
- Full-project mode exposes the master plus eight post-track-FX outputs.
