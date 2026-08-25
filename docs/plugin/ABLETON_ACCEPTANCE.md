# Piggy Ableton acceptance checklist

This is the manual DAW pass after the automated core, sanitizer, packaging,
and pluginval gates. Use a disposable Live Set and keep the original Piggy
projects and samples unchanged.

## VST3 part mode

- Confirm **Piggy** appears under VST3 instruments and opens its editor.
- Load a WAV, enter notes in the phrase, and verify host-synced playback at
  multiple Live tempos.
- Load both integer PCM and 32-bit float stereo WAVs, including a break with
  silent waveform bins. Repeat file-picker open/cancel/load while the editor is
  on Phrase and Slices pages; the editor must repaint without an OpenGL abort.
- Edit both phrase command columns and all three table lanes. Exercise `PROB`,
  `HOP `, `RTRG`, `PLOF`, a filter command, and one time-based track effect.
- Route Piggy's MIDI output to another Live instrument in MIDI and Hybrid
  modes. Confirm note timing and probability; confirm Audio mode suppresses
  MIDI output.
- Check two non-default MIDI channels, velocity scaling, zero-length sustain,
  and a fixed slice length, then save/reopen the Set and confirm recall.
- Play incoming MIDI to audition and transpose the part.
- Save, close, and reopen the Live Set after moving the source WAV. The
  embedded sample must restore without the original path.
- Run two Piggy instances with different samples and sequences and confirm
  that state, effects, probability, and transport remain independent.
- Import a project with **I**, confirm its first arranged lane remains editable
  across phrase/chain/table banks, and launch several slots from MIDI using all
  three note-off modes and at least two quantization values.
- Verify `DLAY`, ramped `VOLM`/`PAN `/`PTCH`/`FCUT`, `LEGA`, `PFIN`, `FBMX`, and
  `FBTN`, plus all eight host macros.

## VST3 project mode

- Load a representative custom-build `.lgptsav`, including one that uses
  manual slices, reverse/loop playback, tables, probability, track effects,
  MIDI instruments, channel filters, and mixer levels.
- Confirm all eight song columns follow their independent chain, phrase, and
  groove positions while Live's transport starts, stops, seeks, and loops.
- Enable the optional **Track 1** through **Track 8** stereo outputs and verify
  each stem contains only its Piggy track. Put a different Live effect after
  at least two stems.
- Verify MIDI instruments leave Piggy on their saved channels with note
  length, `MVEL`, `VOLM`, `MDCC`, `MDPG`, and `RTRG` behavior.
- Save and reopen the Live Set after temporarily moving the entire Piggy
  project/sample folder. The embedded project and deduplicated sample package
  must restore.
- Confirm the editor identifies project playback as read-only; loading a WAV
  must switch cleanly back to editable part mode.

## Piggy Bridge Extension

- In a Live beta that includes Extension Host, add the packaged `.ablx` in
  Live Settings → Extensions.
- Right-click a MIDI track and run **Import Piggy Project…** for one track,
  then run the arrangement-selection action at a nonzero beat.
- Import all eight tracks and confirm track ordering, clip start, project
  tempo, transpose, groove timing, DLAY offsets, MVEL, native per-note
  probability, and project-wide STOP duration.
- Confirm a project containing HOP reports that its control flow was
  linearized.
- Export a Live MIDI clip to `.lgptsav`, open it in the custom Piggy build, and
  confirm tempo, notes, velocity, and probability. Confirm any chord reduction
  is reported.
- Select one or more Piggy audio lanes and an Arrangement time range, run
  **Commit Piggy Stem(s) Pre-FX**, and confirm new audio tracks start at the
  selection time without downstream Live effects baked in.
- Add Piggy VST3 manually to the named first track if full-fidelity audio is
  wanted. SDK beta.1 cannot insert third-party plug-ins itself.

Record the Live version, macOS version, audio buffer size, failing project,
and the smallest repeatable sequence for any issue.
