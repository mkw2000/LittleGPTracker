import assert from "node:assert/strict";
import test from "node:test";
import { decodeProjectBytes, parsePiggyProject } from "../src/project.js";

function hex(name: string, bytes: Uint8Array): string {
  return `<${name}><DATA>${Buffer.from(bytes).toString("hex")}</DATA></${name}>`;
}

function chunkedHex(name: string, bytes: Uint8Array): string {
  const chunks: string[] = [];
  for (let offset = 0; offset < bytes.length; offset += 64) {
    const chunk = bytes.subarray(offset, offset + 64);
    const repeated = chunk.every((value) => value === chunk[0]);
    chunks.push(repeated
      ? `<DATA VALUE="${chunk[0]}" LENGTH="${chunk.length}" />`
      : `<DATA>${Buffer.from(chunk).toString("hex")}</DATA>`);
  }
  return `<${name}>${chunks.join("")}</${name}>`;
}

interface FixtureBuffers {
  notes: Uint8Array;
  commands1: Uint8Array;
  params1: Uint8Array;
}

function fixture(mutate?: (buffers: FixtureBuffers) => void): string {
  const song = new Uint8Array(256 * 8).fill(0xff);
  const chains = new Uint8Array(255 * 16).fill(0xff);
  const transposes = new Uint8Array(255 * 16);
  const notes = new Uint8Array(255 * 16).fill(0xff);
  const commands1 = new Uint8Array(255 * 16 * 4).fill("-".charCodeAt(0));
  const commands2 = commands1.slice();
  const params1 = new Uint8Array(255 * 16 * 2);
  const params2 = params1.slice();
  const grooves = new Uint8Array(32 * 16).fill(0xff);
  for (let index = 0; index < 32; index += 1) {
    grooves[index * 16] = 6;
    grooves[index * 16 + 1] = 6;
  }
  song[0] = 0;
  chains[0] = 0;
  transposes[0] = 2;
  notes[0] = 60;
  commands1.set(Buffer.from("PROB"), 0);
  params1[1] = 0x80;
  mutate?.({ notes, commands1, params1 });
  return `<LITTLEGPTRACKER><PROJECT><PARAMETER NAME="tempo" VALUE="142"/>` +
    `<PARAMETER NAME="transpose" VALUE="-1"/></PROJECT><SONG>` +
    hex("SONG", song) + hex("CHAINS", chains) +
    hex("TRANSPOSES", transposes) + hex("NOTES", notes) +
    hex("COMMAND1", commands1) + hex("PARAM1", params1) +
    hex("COMMAND2", commands2) + hex("PARAM2", params2) +
    `</SONG>${hex("GROOVES", grooves)}</LITTLEGPTRACKER>`;
}

test("plain Piggy XML becomes timed Live notes", () => {
  const project = parsePiggyProject(fixture());
  assert.equal(project.tempo, 142);
  assert.equal(project.tracks[0]!.notes[0]!.pitch, 61);
  assert.equal(project.tracks[0]!.notes[0]!.startTime, 0);
  assert.ok(Math.abs(project.tracks[0]!.notes[0]!.probability - 128 / 255) < 1e-9);
  assert.equal(project.tracks[0]!.duration, 4);
});

test("rejects malformed legacy data", () => {
  assert.throws(() => decodeProjectBytes(Uint8Array.from([10, 0, 0, 0, 7, 7])));
});

test("reads Piggy's chunked and run-length encoded XML buffers", () => {
  const xml = fixture()
    .replace(/<SONG><DATA>[0-9a-f]+<\/DATA><\/SONG>/, (encoded) => {
      const contents = encoded.match(/<DATA>([0-9a-f]+)<\/DATA>/)![1]!;
      return chunkedHex("SONG", Uint8Array.from(Buffer.from(contents, "hex")));
    })
    .replace(/<CHAINS><DATA>[0-9a-f]+<\/DATA><\/CHAINS>/, (encoded) => {
      const contents = encoded.match(/<DATA>([0-9a-f]+)<\/DATA>/)![1]!;
      return chunkedHex("CHAINS", Uint8Array.from(Buffer.from(contents, "hex")));
    })
    .replace(/<GROOVES><DATA>[0-9a-f]+<\/DATA><\/GROOVES>/, (encoded) => {
      const contents = encoded.match(/<DATA>([0-9a-f]+)<\/DATA>/)![1]!;
      return `<GROOVES>${chunkedHex(
        "DATA", Uint8Array.from(Buffer.from(contents, "hex")),
      )}</GROOVES>`;
    });
  const project = parsePiggyProject(xml);
  assert.equal(project.tracks[0]!.notes[0]!.pitch, 61);
  assert.equal(project.tracks[0]!.duration, 4);
});

test("reads a valid literal-only legacy compressed project", () => {
  const xml = Buffer.from(fixture());
  const bytes = Buffer.alloc(5 + xml.length);
  bytes.writeUInt32LE(xml.length, 0);
  bytes[4] = 1;
  xml.copy(bytes, 5);
  assert.equal(decodeProjectBytes(bytes), xml.toString());
});

test("transfers MVEL and applies project-wide STOP", () => {
  const project = parsePiggyProject(fixture(({ notes, commands1, params1 }) => {
    notes[1] = 62;
    commands1.set(Buffer.from("MVEL"), 4);
    params1[3] = 200;
    commands1.set(Buffer.from("STOP"), 8);
  }));
  assert.equal(project.tracks[0]!.notes.length, 2);
  assert.equal(project.tracks[0]!.notes[1]!.velocity, 100);
  assert.equal(project.tracks[0]!.duration, 0.5);
  assert.match(project.tracks[7]!.warnings[0]!, /STOP ended/);
});
