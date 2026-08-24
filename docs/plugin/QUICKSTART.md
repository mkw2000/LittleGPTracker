# Piggy VST3 quick start

## First: this is not the full handheld Piggy screen layout

The VST editor is a compact, one-part Piggy instrument designed to sit inside
Ableton, closer to Renoise Redux than to running the complete Piggy application
in a plug-in window. The tracker data and commands are Piggy's, but the screens
have been reorganized around one Ableton track.

The closest translation from regular Piggy is:

| Regular Piggy | Piggy VST3 |
| --- | --- |
| Project browser | `I` imports one editable lane; `P` loads the whole project |
| Song screen | Ableton Arrangement, or read-only eight-track Project mode |
| Chain screen | Chain page |
| Phrase screen | Phrase page |
| Table screen | Table page |
| Instrument screen | Sample, Effects, and Slices pages |
| Mixer | Ableton's mixer plus Piggy's optional Track 1-8 output buses |
| Controller/performance setup | Performance and MIDI pages |

## The three ways to begin

### Play a complete Piggy project

Press `P` or click **[P] PROJECT**, choose a `.lgptsav`, then start Ableton's
transport. This is the faithful eight-track project player. The compact editor
becomes read-only because the whole project's song, chains, phrases, grooves,
instruments, mixer, and tables are running together.

The main stereo output is the Piggy master. Optional outputs **Track 1** through
**Track 8** let Ableton receive individual Piggy tracks for separate effects.

### Turn a Piggy lane into an editable Ableton instrument

Press `I` or click **[I] PART**, then choose a `.lgptsav`. Piggy finds the first
arranged, non-empty song lane and compacts its referenced material into the
plug-in's 16 phrase, 16 chain, and 16 table slots. This stays editable and is
the mode intended for one Piggy VST instance per Ableton track.

Use another instance for another Piggy part. At present, `I` selects the first
arranged lane automatically; it does not yet present an eight-lane chooser.

### Start with a sample

Press `L` or click **[L] LOAD WAV**. Use the Sample page for playback settings,
Slices for markers, Phrase for notes and commands, and Effects for the
instrument processing.

## Navigation

| Control | Action |
| --- | --- |
| `T` | Cycle Phrase → Chain → Table → Sample → Effects → Slices → MIDI → Performance |
| Arrow keys | Move between rows and logical columns, as in Piggy |
| Hold `A` + Left / Right | Fine edit; on commands choose previous/next; on a four-digit parameter move its hex-digit caret |
| Hold `A` + Up / Down | Coarse edit; on commands jump alphabet groups; on a four-digit parameter change the selected hex digit |
| Tap `A` | Piggy's paste-last/activate action for the selected field |
| Enter or Space | Immediate activate convenience |
| `Tab` | Select the next column (additional plug-in convenience) |
| `C` | Cycle the selected command through Piggy commands |
| `S`, Delete, or Backspace | Clear/reset the selected field |
| `[` / `]` | Select the previous/next phrase, chain, or table bank slot |
| `L` | Load a WAV as the current sampler instrument |
| `I` | Import the first arranged Piggy lane as an editable part |
| `P` | Load a complete project in eight-track Project mode |

Mouse clicks select rows and fields. On the Slices page, click the waveform to
add or remove a slice marker. Keyboard or gamepad remains the fastest editing
path, like regular Piggy.

Gamepad mapping follows the same scheme: D-pad moves, hold A plus D-pad edits,
and tap A performs the field action. B clears, X changes page, Y cycles
commands, and the shoulder buttons change the current bank slot.

## What each page does

### Phrase

This is the familiar 16-row Piggy phrase:

`NOTE | VEL | CMD1 | PARA | CMD2 | PARA | PROB`

Parameters are four hexadecimal digits but remain one logical tracker field,
exactly like Piggy. Hold A and press Left/Right to move the bright digit caret;
hold A and press Up/Down to increment/decrement that digit. `PROB` is also
shown as a dedicated per-row value at the right. The playhead highlight follows
Ableton's transport.

### Chain

Each of the 16 rows selects one of the 16 local phrases and applies a signed
transpose. In Chain launcher mode, a MIDI trigger plays through these rows.

### Table

This is Piggy's 16-row, three-lane command table. Each lane owns its own HOP
position, matching Piggy's independent table cursors.

### Sample

Root note, fine tune, volume, pan, start/end, loop region/mode, automatic slice
count, filter, crusher, and echo values. Frame positions are displayed as
normalized hexadecimal values so large samples remain practical to edit.

### Effects

Filter, crusher, Piggy feedback mix/tune, echo send/time/feedback, and echo
ping-pong. Phrase/table commands can modulate these during playback.

### Slices

Shows the sample waveform and up to 15 manual markers. Click the waveform to
toggle a marker; use A+Left/Right for fine movement and `S` to remove one.

### MIDI

Sets outgoing MIDI channel, velocity scale, and note length in Piggy's six
internal slices per 16th-note step. Length `0` sustains until the next note.

### Performance

- **Launcher: Follow** — the selected phrase follows Ableton's timeline.
- **Launcher: Phrase** — 16 consecutive MIDI notes launch phrase slots 0-F.
- **Launcher: Chain** — the same notes launch chain slots 0-F.
- **Note Off: Gate** — releasing the trigger stops it.
- **Note Off: Latch** — press once to start and press the same trigger again to stop.
- **Note Off: One Shot** — plays the phrase or chain once.
- **Quantize** — launch on the next slice, step, beat, or bar.
- **Base Note** — the first of the 16 MIDI launch notes; default is 36/C1.
- **Macros 1-8** — Level, Pan, Pitch, Cutoff, Resonance, Crusher, Echo, Reverb.

Ableton exposes these performance values and macros as automatable VST
parameters.

## A five-minute first test

1. Put Piggy on a new MIDI track and press `L` to load a WAV.
2. Stay on Phrase, select row `00`, select NOTE, and press `A` to create a note.
3. Start Ableton's transport. The note repeats every 16 phrase rows.
4. Press `T` until Slices, then click two places on the waveform.
5. Return to Phrase and change the note value to select different slices.
6. Go to Performance, change Launcher to Phrase, and play MIDI notes C1-D#2 to
   launch phrase slots 0-F.
7. Put any Ableton audio effect after Piggy. It processes Piggy normally, just
   like an effect after Redux or any other instrument.

## Piggy Bridge Extension

The optional Ableton Extension adds context-menu actions for:

- importing Piggy projects as editable Live MIDI;
- exporting a Live MIDI clip as `.lgptsav`; and
- committing selected Piggy lanes to new pre-FX audio tracks.

The Extension cannot insert a third-party VST automatically in SDK beta.1, so
you still add Piggy VST3 to the desired Live track yourself.
