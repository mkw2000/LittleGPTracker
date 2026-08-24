# Piggy Bridge Ableton Extension

Piggy Bridge is the two-way transfer companion to the Piggy VST3. It can:

- import plain XML or legacy-compressed custom Piggy projects as editable Live
  MIDI, for one lane or all eight tracks;
- export a Live MIDI clip as a valid `.lgptsav` project from the clip context
  menu; and
- commit selected Piggy audio lanes to new pre-FX audio tracks over the current
  Arrangement time selection.

The transfer preserves song/chain/phrase placement, chain and global
transpose, custom groove timing, DLAY offsets, tempo, velocity and PROB as
Live's native per-note probability. `MVEL` supplies note velocity when present.
HOP rows are intentionally linearized and
reported because Live clips have no direct equivalent for Piggy's sequencer
control flow.

Live-to-Piggy export quantizes notes to Piggy's 16th-note rows and creates the
required song, chain, phrase, groove, table, and MIDI-instrument data. Because a
Piggy track is monophonic, simultaneous Live notes are reduced deterministically
to the highest-velocity note and the result dialog reports the reduction.

The commands appear in Live's context menus as **Import Piggy Project Here…**,
**Export Clip to Piggy Project…**, and **Commit Piggy Stem(s) Pre-FX**. Exported
project files are written to the Extension's writable storage and, where the
beta host permits non-audio project resources, copied into the Live project.

The beta 1 SDK cannot insert third-party plug-ins; its `insertDevice` contract
is limited to native Live devices. Piggy Bridge therefore names the first track
`Piggy 1 — add Piggy VST3` and leaves plug-in insertion to the user. This keeps
the Extension useful for driving any Ableton instrument while the VST3 remains
the full-fidelity project/sampler runtime.

## Local setup

The SDK itself remains local and uncommitted. Setup extracts the supplied ZIP
into ignored package tarballs under `vendor/`; after that conversion, the
original ZIP is not required for normal local builds:

```sh
cd extensions/piggy-bridge
npm run setup-sdk -- /path/to/extensions-sdk-1.0.0-beta.1.zip
npm install
npm test
npm run build
```

The supplied beta requires Node.js 24.16 or newer for the SDK CLI. Type checking,
unit tests and bundling may still work on earlier Node versions, but running or
packaging the Extension should use the supported runtime and a compatible Live
beta with Extension Host.
