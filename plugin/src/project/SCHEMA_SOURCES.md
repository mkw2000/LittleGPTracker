# ProjectSnapshot schema sources

`ProjectSnapshot` describes the project state in this checkout as inspected on
2026-08-23. It is not an upstream-stable LGPT interchange specification.

The authoritative sources are:

- `sources/Application/Model/Song.h` and `Song.cpp`: eight channels, 256 song
  rows, 255 phrases, 128 sample instruments, 16 MIDI instruments, and the
  persisted SONG/CHAINS/TRANSPOSES/NOTES/INSTRUMENTS/COMMAND1/PARAM1/COMMAND2/
  PARAM2 buffers.
- `sources/Application/Model/Chain.h`: 255 chains with 16 phrase and transpose
  entries.
- `sources/Application/Model/Phrase.h`: 255 phrases with 16 note/instrument
  rows and two command/parameter columns.
- `sources/Application/Model/Table.h` and `Table.cpp`: 128 tables, 16 rows, and
  three command/parameter lanes.
- `sources/Application/Model/Groove.h` and `Groove.cpp`: 32 grooves with 16
  tick entries.
- `sources/Application/Model/Mixer.h` and `Mixer.cpp`: per-channel bus, volume,
  HPF, and LPF persistence.
- `sources/Application/Model/Project.h` and `Project.cpp`: project version,
  table ratio, tempo, master, pregain, soft clip, wrap, transpose, scale,
  render mode, and MIDI device parameters.
- `sources/Application/Instruments/InstrumentBank.cpp`: instrument TYPE and
  named PARAM persistence and dynamic Sample/Midi restoration.
- `sources/Application/Instruments/SampleInstrument.h` and
  `SampleInstrument.cpp`: standard sample parameters, up to 15 persistent
  manual slice markers, rendered-reverb preset/wet/tail, and the custom
  per-instrument Echo send/delay/feedback/ping-pong parameters.
- `sources/Application/Instruments/MidiInstrument.h` and
  `MidiInstrument.cpp`: channel, note length, volume, table, and table
  automation parameters.
- `sources/Application/Instruments/CommandList.h` and `CommandList.cpp`: the
  FourCC command vocabulary, including this fork's PROB and realtime effects.
- `sources/Application/Persistency/PersistencyService.cpp` and
  `sources/Application/Utils/HexBuffers.cpp`: current plain-XML saves, legacy
  compressed-load compatibility, the 16 MiB safety limit, and hex-buffer byte
  layout.

The snapshot deliberately stores unknown named values and unknown instrument
type names. Future parsers/writers should preserve those values even when the
plugin does not understand them. Parsing, XML ownership, sample loading, and
audio-thread publication are intentionally outside this model.
