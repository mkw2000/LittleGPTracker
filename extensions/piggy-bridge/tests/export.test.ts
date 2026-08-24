import assert from "node:assert/strict";
import test from "node:test";
import { liveMidiToPiggyProject } from "../src/export.js";
import { parsePiggyProject } from "../src/project.js";

test("exports a Live MIDI clip as a readable Piggy project", () => {
  const result = liveMidiToPiggyProject([
    { pitch: 60, startTime: 0, duration: 0.2, velocity: 80, probability: 0.5 },
    { pitch: 67, startTime: 4.25, duration: 0.25, velocity: 110 },
  ], 142, "Bridge Test");
  const project = parsePiggyProject(result.xml);
  assert.equal(project.tempo, 142);
  assert.equal(project.tracks[0]!.notes.length, 2);
  assert.equal(project.tracks[0]!.notes[0]!.pitch, 60);
  assert.equal(project.tracks[0]!.notes[0]!.velocity, 80);
  assert.ok(Math.abs(project.tracks[0]!.notes[0]!.probability - 0.5) < 0.01);
  assert.equal(project.tracks[0]!.notes[1]!.pitch, 67);
  assert.equal(result.phraseCount, 2);
});

test("deterministically folds Live chords to Piggy monophony", () => {
  const result = liveMidiToPiggyProject([
    { pitch: 60, startTime: 0, duration: 1, velocity: 70 },
    { pitch: 64, startTime: 0, duration: 1, velocity: 120 },
  ], 120);
  const project = parsePiggyProject(result.xml);
  assert.equal(project.tracks[0]!.notes.length, 1);
  assert.equal(project.tracks[0]!.notes[0]!.pitch, 64);
  assert.match(result.warnings.join(" "), /polyphonic/);
});
