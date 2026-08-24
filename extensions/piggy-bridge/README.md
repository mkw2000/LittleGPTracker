# Piggy Bridge Ableton Extension

Piggy Bridge is the transfer companion to the Piggy VST3. It adds **Import
Piggy Project…** to MIDI-track and MIDI-arrangement context menus, accepts both
plain XML and legacy compressed custom-project saves, and creates editable Live
MIDI clips for one or all eight Piggy tracks.

The transfer preserves song/chain/phrase placement, chain and global
transpose, custom groove timing, DLAY offsets, tempo, velocity and PROB as
Live's native per-note probability. `MVEL` supplies note velocity when present.
HOP rows are intentionally linearized and
reported because Live clips have no direct equivalent for Piggy's sequencer
control flow.

The beta 1 SDK cannot insert third-party plug-ins; its `insertDevice` contract
is limited to native Live devices. Piggy Bridge therefore names the first track
`Piggy 1 — add Piggy VST3` and leaves plug-in insertion to the user. This keeps
the Extension useful for driving any Ableton instrument while the VST3 remains
the full-fidelity project/sampler runtime.

## Local setup

The SDK itself remains local and uncommitted:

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
