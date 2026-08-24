# LittleGPTracker fork documentation

This index covers the custom `mkw2000` fork. It includes both the handheld/
desktop Piggy application and the Redux-style VST3 plus Ableton Extension built
from the same custom behavior.

## Start here

- [Root project overview](../README.md) — fork highlights, releases, platforms,
  and build entry points.
- [Complete fork inventory](LittleGPTrackerFork.md) — implemented features,
  branch/remotes, compatibility intent, validation, and outstanding hardware
  checks.
- [What is Little Piggy Tracker?](wiki/What-is-LittlePiggyTracker.md) — the
  main tracker reference manual.
- [Quick-start guide](wiki/quick_start_guide.md) — first project and essential
  tracker workflow.
- [Configuration](LittlePiggyTrackerConf.md) — `config.xml`, mappings, MIDI,
  and platform settings.
- [Tips and tricks](wiki/tips_and_tricks.md) — advanced tracker techniques and
  fork-specific workflow notes.

## Custom handheld and desktop features

The fork inventory documents the authoritative behavior and verification for:

- persistent manual slicing, preview, transient detection, extraction and
  waveform zoom;
- master resampling and per-row probability;
- realtime echo/chorus/flanger/reverb and non-destructive native reverb
  rendering;
- PSP suspend/resume, logging, project/import safety, and Memory Stick
  performance work;
- PSP `SELECT` slice preview and the updated extraction mappings; and
- native arm64 macOS packaging, dynamic 4:3 scaling, fullscreen and gamepad
  support.

Platform build commands live in [projects/README.md](../projects/README.md).

## Piggy for Ableton

- [VST3 quick start](plugin/QUICKSTART.md) — screen map, native Piggy editing
  controls, page reference, and a short first test.
- [Build and usage guide](plugin/BUILDING.md) — build, install, package, part/
  project workflows, MIDI output, commands, outputs, and Bridge operations.
- [Architecture](plugin/ARCHITECTURE.md) — engine boundaries, custom-project
  loader, sequencing/DSP behavior, realtime constraints, and Extension scope.
- [Ableton acceptance checklist](plugin/ABLETON_ACCEPTANCE.md) — manual checks
  that cannot be established by compilation or pluginval alone.
- [Piggy Bridge README](../extensions/piggy-bridge/README.md) — Extension
  commands, conversion behavior, SDK limitation, and local setup.

The combined macOS packaging script writes the current VST3 and Extension
release under `build/release/`. Generated packages and Ableton SDK inputs are
local build artifacts, not source files.

## Contributor references

- [Contributing](../CONTRIBUTING.md)
- [Changelog](../CHANGELOG)
- [Piggy project schema sources](../plugin/src/project/SCHEMA_SOURCES.md)
- [Extracted sample-voice notes](../plugin/src/core/SampleVoiceNotes.md)
