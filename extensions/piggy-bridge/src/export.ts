import type { NoteDescription } from "@ableton-extensions/sdk";

const SONG_TRACKS = 8;
const SONG_ROWS = 256;
const CHAIN_COUNT = 255;
const CHAIN_ROWS = 16;
const PHRASE_COUNT = 255;
const PHRASE_ROWS = 16;
const GROOVE_COUNT = 32;
const GROOVE_ROWS = 16;

export interface PiggyExportResult {
  xml: string;
  warnings: string[];
  phraseCount: number;
}

function bytes(count: number, value: number): Uint8Array {
  return new Uint8Array(count).fill(value);
}

function setCommand(commands: Uint8Array, index: number, name: string): void {
  for (let character = 0; character < 4; character += 1)
    commands[index * 4 + character] = name.charCodeAt(character);
}

function setParameter(parameters: Uint8Array, index: number, value: number): void {
  parameters[index * 2] = (value >> 8) & 0xff;
  parameters[index * 2 + 1] = value & 0xff;
}

function hexBuffer(name: string, data: Uint8Array): string {
  const chunks: string[] = [];
  const hex = "0123456789ABCDEF";
  for (let begin = 0; begin < data.length; begin += 64) {
    let text = "";
    const end = Math.min(data.length, begin + 64);
    for (let index = begin; index < end; index += 1) {
      const value = data[index]!;
      text += hex.charAt(value >> 4) + hex.charAt(value & 0x0f);
    }
    chunks.push(`<DATA>${text}</DATA>`);
  }
  return `<${name}>${chunks.join("")}</${name}>`;
}

function escapeXml(value: string): string {
  return value.replaceAll("&", "&amp;").replaceAll("\"", "&quot;")
    .replaceAll("<", "&lt;").replaceAll(">", "&gt;");
}

interface QuantizedNote {
  step: number;
  note: NoteDescription;
}

export function liveMidiToPiggyProject(
  notes: NoteDescription[],
  tempo: number,
  projectName = "Live Export",
): PiggyExportResult {
  const warnings: string[] = [];
  const quantized: QuantizedNote[] = notes
    .filter((note) => !note.muted && Number.isFinite(note.startTime))
    .map((note) => ({
      step: Math.max(0, Math.round(note.startTime * 4)),
      note,
    }))
    .filter(({ step, note }) => step < PHRASE_COUNT * PHRASE_ROWS &&
      Number.isFinite(note.pitch) && note.pitch >= 0 && note.pitch < 128)
    .sort((left, right) => left.step - right.step ||
      (right.note.velocity ?? 100) - (left.note.velocity ?? 100));

  const byStep = new Map<number, NoteDescription>();
  let collisionCount = 0;
  for (const entry of quantized) {
    if (byStep.has(entry.step)) {
      collisionCount += 1;
      continue;
    }
    byStep.set(entry.step, entry.note);
  }
  if (collisionCount > 0)
    warnings.push(`${collisionCount} polyphonic note(s) omitted; Piggy tracks are monophonic`);
  if (quantized.length !== notes.filter((note) => !note.muted).length)
    warnings.push("Notes outside Piggy's 255-phrase range were omitted");

  const highestStep = byStep.size === 0 ? 0 : Math.max(...byStep.keys());
  const phraseCount = Math.max(1, Math.floor(highestStep / PHRASE_ROWS) + 1);
  const chainCount = Math.max(1, Math.ceil(phraseCount / CHAIN_ROWS));

  const song = bytes(SONG_ROWS * SONG_TRACKS, 0xff);
  const chains = bytes(CHAIN_COUNT * CHAIN_ROWS, 0xff);
  const transposes = bytes(CHAIN_COUNT * CHAIN_ROWS, 0);
  const noteData = bytes(PHRASE_COUNT * PHRASE_ROWS, 0xff);
  const instruments = bytes(PHRASE_COUNT * PHRASE_ROWS, 0xff);
  const command1 = bytes(PHRASE_COUNT * PHRASE_ROWS * 4, "-".charCodeAt(0));
  const parameter1 = bytes(PHRASE_COUNT * PHRASE_ROWS * 2, 0);
  const command2 = bytes(PHRASE_COUNT * PHRASE_ROWS * 4, "-".charCodeAt(0));
  const parameter2 = bytes(PHRASE_COUNT * PHRASE_ROWS * 2, 0);

  for (let chain = 0; chain < chainCount; chain += 1) {
    song[chain * SONG_TRACKS] = chain;
    for (let row = 0; row < CHAIN_ROWS; row += 1) {
      const phrase = chain * CHAIN_ROWS + row;
      if (phrase < phraseCount) chains[chain * CHAIN_ROWS + row] = phrase;
    }
  }

  for (const [step, note] of byStep) {
    noteData[step] = Math.round(note.pitch);
    instruments[step] = 0;
    const velocity = Math.min(127, Math.max(1, Math.round(note.velocity ?? 100)));
    if (velocity !== 100) {
      setCommand(command1, step, "MVEL");
      setParameter(parameter1, step, velocity * 2);
    }
    const probability = Math.min(1, Math.max(0, note.probability ?? 1));
    if (probability < 0.999) {
      setCommand(command2, step, "PROB");
      setParameter(parameter2, step, Math.round(probability * 255));
    }
  }

  const grooves = bytes(GROOVE_COUNT * GROOVE_ROWS, 0xff);
  for (let groove = 0; groove < GROOVE_COUNT; groove += 1) {
    grooves[groove * GROOVE_ROWS] = 6;
    grooves[groove * GROOVE_ROWS + 1] = 6;
  }

  const emptyTableCommand = bytes(PHRASE_ROWS * 4, "-".charCodeAt(0));
  const emptyTableParameter = bytes(PHRASE_ROWS * 2, 0);
  const averageDuration = byStep.size === 0 ? 0 : Array.from(byStep.values())
    .reduce((sum, note) => sum + Math.max(0, note.duration), 0) / byStep.size;
  const noteLength = Math.min(255, Math.max(0, Math.round(averageDuration * 24)));
  if (byStep.size > 1) {
    const durationSpread = Math.max(...Array.from(byStep.values()).map((note) => note.duration)) -
      Math.min(...Array.from(byStep.values()).map((note) => note.duration));
    if (durationSpread > 1 / 24)
      warnings.push("Per-note durations were reduced to one Piggy MIDI note-length setting");
  }

  const xml = [
    "<LITTLEGPTRACKER>",
    `<PROJECT VERSION="1.5" TABLERATIO="1"><PARAMETER NAME="name" VALUE="${escapeXml(projectName)}"/>`,
    `<PARAMETER NAME="tempo" VALUE="${Math.min(400, Math.max(40, Math.round(tempo)))}"/></PROJECT>`,
    "<SONG>", hexBuffer("SONG", song), hexBuffer("CHAINS", chains),
    hexBuffer("TRANSPOSES", transposes), hexBuffer("NOTES", noteData),
    hexBuffer("INSTRUMENTS", instruments), hexBuffer("COMMAND1", command1),
    hexBuffer("PARAM1", parameter1), hexBuffer("COMMAND2", command2),
    hexBuffer("PARAM2", parameter2), "</SONG>",
    "<TABLES><TABLE ID=\"00\">", hexBuffer("CMD1", emptyTableCommand),
    hexBuffer("PARAM1", emptyTableParameter), hexBuffer("CMD2", emptyTableCommand),
    hexBuffer("PARAM2", emptyTableParameter), hexBuffer("CMD3", emptyTableCommand),
    hexBuffer("PARAM3", emptyTableParameter), "</TABLE></TABLES>",
    `<GROOVES>${hexBuffer("DATA", grooves)}</GROOVES>`,
    `<INSTRUMENTBANK><INSTRUMENT ID="00" TYPE="Midi"><PARAM NAME="channel" VALUE="0"/>`,
    `<PARAM NAME="note length" VALUE="${noteLength}"/><PARAM NAME="volume" VALUE="255"/>`,
    "</INSTRUMENT></INSTRUMENTBANK></LITTLEGPTRACKER>",
  ].join("");
  return { xml, warnings, phraseCount };
}
