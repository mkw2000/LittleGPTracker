export const SONG_TRACKS = 8;
const SONG_ROWS = 256;
const CHAIN_COUNT = 255;
const CHAIN_ROWS = 16;
const PHRASE_COUNT = 255;
const PHRASE_ROWS = 16;
const GROOVE_COUNT = 32;
const GROOVE_ROWS = 16;
const MAX_PROJECT_BYTES = 16 * 1024 * 1024;

export interface PiggyNote {
  pitch: number;
  startTime: number;
  duration: number;
  velocity: number;
  probability: number;
}

export interface PiggyTrackTransfer {
  index: number;
  duration: number;
  notes: PiggyNote[];
  warnings: string[];
}

export interface PiggyProjectTransfer {
  tempo: number;
  tracks: PiggyTrackTransfer[];
}

function readVarSize(input: Uint8Array, cursor: { value: number }): number {
  let value = 0;
  for (let count = 0; count < 5; count += 1) {
    if (cursor.value >= input.length || value > 0x01ffffff)
      throw new Error("Malformed legacy Piggy stream");
    const byte = input[cursor.value++]!;
    value = value * 128 + (byte & 0x7f);
    if ((byte & 0x80) === 0) return value;
  }
  throw new Error("Malformed legacy Piggy integer");
}

export function decodeProjectBytes(bytes: Uint8Array): string {
  if (bytes.length === 0 || bytes.length > MAX_PROJECT_BYTES)
    throw new Error("Piggy project must be between 1 byte and 16 MiB");
  if (bytes[0] === 0x3c) return new TextDecoder().decode(bytes);
  if (bytes.length <= 4) throw new Error("Truncated legacy Piggy project");
  const outputSize =
    bytes[0]! | (bytes[1]! << 8) | (bytes[2]! << 16) | (bytes[3]! << 24);
  if (outputSize <= 0 || outputSize > MAX_PROJECT_BYTES)
    throw new Error("Invalid legacy Piggy project size");
  const input = bytes.subarray(4);
  const marker = input[0];
  if (marker === undefined) throw new Error("Missing legacy Piggy stream");
  const output = new Uint8Array(outputSize);
  const cursor = { value: 1 };
  let out = 0;
  while (cursor.value < input.length) {
    const symbol = input[cursor.value++]!;
    if (symbol !== marker) {
      if (out >= output.length) throw new Error("Legacy Piggy output overflow");
      output[out++] = symbol;
      continue;
    }
    if (cursor.value >= input.length)
      throw new Error("Truncated legacy Piggy marker");
    if (input[cursor.value] === 0) {
      cursor.value += 1;
      if (out >= output.length) throw new Error("Legacy Piggy output overflow");
      output[out++] = marker;
      continue;
    }
    const length = readVarSize(input, cursor);
    const offset = readVarSize(input, cursor);
    if (offset === 0 || offset > out || length > output.length - out)
      throw new Error("Invalid legacy Piggy back-reference");
    for (let index = 0; index < length; index += 1) {
      output[out] = output[out - offset]!;
      out += 1;
    }
  }
  if (out !== output.length)
    throw new Error("Legacy Piggy project ended early");
  return new TextDecoder().decode(output);
}

function xmlAttributes(source: string): Map<string, string> {
  const result = new Map<string, string>();
  const expression = /([A-Za-z_:][A-Za-z0-9_.:-]*)\s*=\s*(["'])(.*?)\2/g;
  for (const match of source.matchAll(expression))
    result.set(match[1]!.toUpperCase(), match[3]!);
  return result;
}

function elementsNamed(xml: string, name: string): string[] {
  const escaped = name.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
  const expression = new RegExp(`<(/?)${escaped}\\b[^>]*>`, "gi");
  const starts: number[] = [];
  const result: string[] = [];
  for (const match of xml.matchAll(expression)) {
    const token = match[0];
    const offset = match.index;
    if (offset === undefined) continue;
    if (match[1] === "/") {
      const start = starts.pop();
      if (start !== undefined) result.push(xml.slice(start, offset + token.length));
    } else if (!/\/\s*>$/.test(token)) {
      starts.push(offset);
    }
  }
  return result;
}

function decodeDataChunks(element: string, expected: number): Uint8Array | null {
  const output: number[] = [];
  // Piggy's saver emits 64-byte DATA chunks. Runs become self-closing
  // VALUE/LENGTH nodes; non-runs contain hex text. The [^<]* branch selects
  // only leaf DATA nodes, so the GROOVES/DATA wrapper is not mistaken for a
  // chunk itself.
  const expression = /<DATA\b([^>]*?)\/>|<DATA\b([^>]*)>([^<]*)<\/DATA>/gi;
  for (const match of element.matchAll(expression)) {
    const attributes = xmlAttributes(match[1] ?? match[2] ?? "");
    const repeated = attributes.get("VALUE");
    if (repeated !== undefined) {
      const value = Number.parseInt(repeated, 10);
      const length = Number.parseInt(attributes.get("LENGTH") ?? "", 10);
      if (!Number.isInteger(value) || value < 0 || value > 255 ||
          !Number.isInteger(length) || length < 0 ||
          length > expected - output.length) return null;
      for (let index = 0; index < length; index += 1) output.push(value);
      continue;
    }
    const hex = (match[3] ?? "").replace(/\s/g, "");
    if (hex.length === 0 || (hex.length & 1) !== 0 ||
        hex.length / 2 > expected - output.length) return null;
    for (let offset = 0; offset < hex.length; offset += 2) {
      const value = Number.parseInt(hex.slice(offset, offset + 2), 16);
      if (!Number.isFinite(value)) return null;
      output.push(value);
    }
  }
  return output.length === expected ? Uint8Array.from(output) : null;
}

function decodeHexBuffer(xml: string, name: string, expected: number): Uint8Array {
  // SONG contains a child buffer also named SONG. elementsNamed returns inner
  // elements first, and exact length matching chooses the intended buffer.
  for (const element of elementsNamed(xml, name)) {
    const decoded = decodeDataChunks(element, expected);
    if (decoded !== null) return decoded;
  }
  throw new Error(`Missing or malformed Piggy ${name} buffer`);
}

function parameter(xml: string, name: string, fallback: number): number {
  const expression = /<PARAMETER\b([^>]*)>/gi;
  for (const match of xml.matchAll(expression)) {
    const attributes = xmlAttributes(match[1] ?? "");
    if (attributes.get("NAME") !== name) continue;
    const value = Number.parseInt(attributes.get("VALUE") ?? "", 10);
    return Number.isFinite(value) ? value : fallback;
  }
  return fallback;
}

function commandAt(commands: Uint8Array, index: number): string {
  const offset = index * 4;
  return String.fromCharCode(
    commands[offset]!, commands[offset + 1]!, commands[offset + 2]!,
    commands[offset + 3]!,
  );
}

function parameterAt(parameters: Uint8Array, index: number): number {
  return parameters[index * 2]! * 256 + parameters[index * 2 + 1]!;
}

function rowCommand(
  command1: Uint8Array,
  parameter1: Uint8Array,
  command2: Uint8Array,
  parameter2: Uint8Array,
  index: number,
  name: string,
): number | undefined {
  if (commandAt(command1, index) === name) return parameterAt(parameter1, index);
  if (commandAt(command2, index) === name) return parameterAt(parameter2, index);
  return undefined;
}

function validGrooveTick(grooves: Uint8Array, groove: number, row: number): number {
  const value = grooves[groove * GROOVE_ROWS + row];
  return value === undefined || value === 0 || value === 0xff ? 6 : value;
}

export function parsePiggyProject(xml: string): PiggyProjectTransfer {
  if (!xml.includes("<LITTLEGPTRACKER"))
    throw new Error("This is not a LittleGPTracker project");
  const song = decodeHexBuffer(xml, "SONG", SONG_ROWS * SONG_TRACKS);
  const chains = decodeHexBuffer(xml, "CHAINS", CHAIN_COUNT * CHAIN_ROWS);
  const transposes = decodeHexBuffer(
    xml, "TRANSPOSES", CHAIN_COUNT * CHAIN_ROWS,
  );
  const notes = decodeHexBuffer(xml, "NOTES", PHRASE_COUNT * PHRASE_ROWS);
  const command1 = decodeHexBuffer(
    xml, "COMMAND1", PHRASE_COUNT * PHRASE_ROWS * 4,
  );
  const parameter1 = decodeHexBuffer(
    xml, "PARAM1", PHRASE_COUNT * PHRASE_ROWS * 2,
  );
  const command2 = decodeHexBuffer(
    xml, "COMMAND2", PHRASE_COUNT * PHRASE_ROWS * 4,
  );
  const parameter2 = decodeHexBuffer(
    xml, "PARAM2", PHRASE_COUNT * PHRASE_ROWS * 2,
  );
  let grooves: Uint8Array;
  try {
    grooves = decodeHexBuffer(xml, "GROOVES", GROOVE_COUNT * GROOVE_ROWS);
  } catch {
    grooves = new Uint8Array(GROOVE_COUNT * GROOVE_ROWS).fill(0xff);
    for (let groove = 0; groove < GROOVE_COUNT; groove += 1) {
      grooves[groove * GROOVE_ROWS] = 6;
      grooves[groove * GROOVE_ROWS + 1] = 6;
    }
  }
  const projectTranspose = parameter(xml, "transpose", 0);
  const tempo = Math.min(400, Math.max(40, parameter(xml, "tempo", 138)));

  const tracks: PiggyTrackTransfer[] = [];
  let globalStop = Number.POSITIVE_INFINITY;
  for (let track = 0; track < SONG_TRACKS; track += 1) {
    const output: PiggyTrackTransfer = {
      index: track,
      duration: 0.25,
      notes: [],
      warnings: [],
    };
    let cursor = 0;
    let started = false;
    let groove = 0;
    let grooveRow = 0;
    let hopRows = 0;
    for (let songRow = 0; songRow < SONG_ROWS; songRow += 1) {
      const chain = song[songRow * SONG_TRACKS + track]!;
      if (chain === 0xff) {
        if (started) break;
        continue;
      }
      started = true;
      for (let chainRow = 0; chainRow < CHAIN_ROWS; chainRow += 1) {
        const chainOffset = chain * CHAIN_ROWS + chainRow;
        const phrase = chains[chainOffset]!;
        if (phrase === 0xff) break;
        for (let phraseRow = 0; phraseRow < PHRASE_ROWS; phraseRow += 1) {
          const row = phrase * PHRASE_ROWS + phraseRow;
          const stepBeats = validGrooveTick(grooves, groove, grooveRow) / 24;
          const note = notes[row]!;
          const delay = rowCommand(
            command1, parameter1, command2, parameter2, row, "DLAY",
          ) ?? 0;
          const probability = rowCommand(
            command1, parameter1, command2, parameter2, row, "PROB",
          );
          const midiVelocity = rowCommand(
            command1, parameter1, command2, parameter2, row, "MVEL",
          );
          if (note !== 0xff) {
            const pitch = (note + transposes[chainOffset]! + projectTranspose) & 0xff;
            if (pitch < 128) {
              output.notes.push({
                pitch,
                startTime: cursor + (delay & 0x0f) / 24,
                duration: Math.max(1 / 96, stepBeats * 0.9),
                velocity: midiVelocity === undefined
                  ? 100 : Math.min(127, Math.max(1, (midiVelocity & 0xff) >> 1)),
                probability: probability === undefined
                  ? 1 : Math.min(1, Math.max(0, (probability & 0xff) / 255)),
              });
            }
          }
          const grooveCommand = rowCommand(
            command1, parameter1, command2, parameter2, row, "GROV",
          );
          if (grooveCommand !== undefined && (grooveCommand & 0xff) < GROOVE_COUNT) {
            groove = grooveCommand & 0xff;
            grooveRow = 0;
          } else {
            grooveRow = (grooveRow + 1) & 0x0f;
            if (grooves[groove * GROOVE_ROWS + grooveRow] === 0xff) grooveRow = 0;
          }
          if (rowCommand(command1, parameter1, command2, parameter2, row, "HOP ") !== undefined)
            hopRows += 1;
          if (rowCommand(command1, parameter1, command2, parameter2, row, "STOP") !== undefined)
            globalStop = Math.min(globalStop, cursor);
          cursor += stepBeats;
        }
      }
    }
    output.duration = Math.max(0.25, cursor);
    if (hopRows > 0)
      output.warnings.push(`${hopRows} HOP row(s) were linearized for Live`);
    tracks.push(output);
  }
  if (Number.isFinite(globalStop)) {
    for (const track of tracks) {
      track.notes = track.notes.filter((note) => note.startTime < globalStop);
      track.duration = Math.max(0.25, Math.min(track.duration, globalStop));
      track.warnings.push(`STOP ended the transfer at beat ${globalStop.toFixed(2)}`);
    }
  }
  return { tempo, tracks };
}

export function projectFromBase64(base64: string): PiggyProjectTransfer {
  const bytes = Uint8Array.from(Buffer.from(base64, "base64"));
  return parsePiggyProject(decodeProjectBytes(bytes));
}
