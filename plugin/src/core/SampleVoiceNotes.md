# Portable SampleVoice extraction note

This slice is modeled on the current custom checkout, not on an upstream
LittleGPTracker release.

## Source references

- `sources/Application/Instruments/SampleInstrument.cpp:194-372`: trigger-time
  sample selection, start/end setup, reverse detection, source-rate correction,
  root-note offset, fine tune, and MIDI-note pitch ratio.
- `sources/Application/Instruments/SampleInstrument.cpp:604-665`: loop mode,
  interpolation mode, PCM channel count, position, and direction setup.
- `sources/Application/Instruments/SampleInstrument.cpp:705-805`: one-shot,
  forward/reverse loop, and ping-pong boundary behavior.
- `sources/Application/Instruments/SampleInstrument.cpp:892-1013`: signed
  16-bit mono/stereo reads, linear/nearest interpolation, volume, pan, and the
  current stereo accumulator ordering.
- `sources/Application/Instruments/SampleInstrumentDatas.h:1-280`: loop and
  interpolation ordering plus the 255-entry Q15 square-root pan law.
- `sources/Application/Instruments/SoundSource.h:4-16` and
  `sources/Application/Instruments/WavFile.cpp:190-204`: the minimal sample
  buffer/frame-count/rate/channel/root-note contract.
- `sources/Application/Instruments/SamplePool.cpp:148-197`: filesystem WAV
  loading kept deliberately outside this realtime object.

## Deliberately deferred

- Equal/manual slicing, slice preview, and the custom `SIP_SLICE_MARKERS`
  parser. A later project compiler can translate any slice into this voice's
  start/end fields without adding parsing to `process()`.
- Oscillator and loop-sync modes, table commands, LPOF/PLOF, retrigger, pitch
  ramps, legato, arpeggio, and k-rate updaters.
- Filter, crush, downsample, feedback, attenuation, TrackFx, echo sends, and
  master resampling.
- SoundFont multisample selection and sample-file/project ownership. The PCM
  view is immutable and non-owning so a later snapshot/sample repository can
  provide stable lifetimes without a realtime reference-count operation.
- Bit-identical Q15 interpolation and the legacy renderer's unsafe final-frame
  pointer reads. Pitch and output conversion use double/float for correct
  44.1/48/96 kHz host operation; volume and pan retain Piggy's quantized control
  laws.
- The apparent legacy stereo swap is available as `LegacyPiggySwapped` for
  parity, while `Natural` provides conventional left/right ordering.
