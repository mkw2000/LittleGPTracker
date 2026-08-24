import {
  AudioTrack,
  initialize,
  MidiClip,
  MidiTrack,
  type ActivationContext,
  type ArrangementSelection,
  type Handle,
  type NoteDescription,
} from "@ableton-extensions/sdk";
import * as fs from "node:fs/promises";
import * as path from "node:path";
import dialog from "./dialog.html";
import { liveMidiToPiggyProject } from "./export.js";
import { projectFromBase64, type PiggyTrackTransfer } from "./project.js";

interface ImportRequest {
  cancelled: boolean;
  fileName?: string;
  base64?: string;
  mode?: "all" | "single";
  track?: number;
}

export function activate(activation: ActivationContext) {
  const context = initialize(activation, "1.0.0");

  async function importProject(target: MidiTrack<"1.0.0">, startTime: number) {
    const result = await context.ui.showModalDialog(
      `data:text/html,${encodeURIComponent(dialog)}`,
      520,
      525,
    );
    const request = JSON.parse(result) as ImportRequest;
    if (request.cancelled) return;
    if (!request.base64) throw new Error("Piggy Bridge received no project data");

    await context.ui.withinProgressDialog(
      "Reading Piggy project…",
      { progress: 5 },
      async (update, signal) => {
        const project = projectFromBase64(request.base64!);
        if (signal.aborted) return;
        await update("Creating Live MIDI tracks…", 30);

        const selected = Math.min(7, Math.max(0, request.track ?? 0));
        const transfers = request.mode === "single"
          ? [project.tracks[selected]!]
          : project.tracks;
        const created = request.mode === "single"
          ? []
          : await context.withinTransaction(() => Promise.all(
              Array.from({ length: 7 }, () =>
                context.application.song.createMidiTrack()),
            ));
        const tracks = [target, ...created];
        context.application.song.tempo = project.tempo;

        await update("Writing Piggy notes and probability…", 65);
        const clips = await context.withinTransaction(() => Promise.all(
          transfers.map((transfer, index) => {
            const track = tracks[index]!;
            track.name = request.mode === "single"
              ? `Piggy ${transfer.index + 1}`
              : index === 0
              ? "Piggy 1 — add Piggy VST3"
              : `Piggy ${index + 1} MIDI`;
            return track.createMidiClip(startTime, transfer.duration);
          }),
        ));
        if (signal.aborted) return;
        clips.forEach((clip, index) => {
          clip.name = `${request.fileName ?? "Piggy Project"} · T${transfers[index]!.index + 1}`;
          clip.notes = transfers[index]!.notes.map(toLiveNote);
        });
        const warnings = transfers.flatMap((track) => track.warnings);
        await update(
          warnings.length === 0
            ? "Piggy transfer complete"
            : `Complete · ${warnings.join(" · ")}`,
          100,
        );
      },
    );
  }

  async function showResult(title: string, body: string) {
    const html = `<!doctype html><meta charset="utf-8"><style>
      body{font:14px system-ui;background:#17121b;color:#f6eaff;padding:24px}
      h2{color:#ee43d7}code{display:block;word-break:break-all;background:#2a1d30;padding:12px}
      button{background:#d82aba;color:white;border:0;padding:9px 16px;border-radius:4px}
    </style><h2>${escapeHtml(title)}</h2><p>${escapeHtml(body)}</p>
    <button onclick="closeDialog()">Done</button><script>
      function closeDialog(){const m={method:'close_and_send',params:['done']};
      if(window.webkit?.messageHandlers?.live)window.webkit.messageHandlers.live.postMessage(m);
      else window.chrome.webview.postMessage(m)}
    </script>`;
    await context.ui.showModalDialog(
      `data:text/html,${encodeURIComponent(html)}`, 560, 310,
    );
  }

  async function exportClip(clip: MidiClip<"1.0.0">) {
    const directory = context.environment.storageDirectory ??
      context.environment.tempDirectory;
    if (!directory)
      throw new Error("Piggy Bridge has no writable Extension directory");
    const exported = liveMidiToPiggyProject(
      clip.notes, context.application.song.tempo, clip.name || "Live Export",
    );
    const fileName = `${safeFileName(clip.name || "Live Export")}.lgptsav`;
    const temporary = path.join(directory, fileName);
    await fs.writeFile(temporary, exported.xml, "utf8");
    let destination = temporary;
    try {
      destination = await context.resources.importIntoProject(temporary);
    } catch {
      // beta.1 hosts may restrict importIntoProject to audio. The Extension
      // storage copy remains valid and is always inside the SDK sandbox.
    }
    const suffix = exported.warnings.length === 0
      ? "" : ` ${exported.warnings.join(" · ")}`;
    await showResult(
      "Piggy project created",
      `${destination} · ${exported.phraseCount} phrase(s).${suffix}`,
    );
  }

  async function commitStems(selection: ArrangementSelection) {
    if (selection.time_selection_end <= selection.time_selection_start)
      throw new Error("Select a non-empty arrangement time range");
    const sourceTracks = selection.selected_lanes.map((handle) =>
      context.getObjectFromHandle(handle, AudioTrack));
    if (sourceTracks.length === 0) return;

    await context.ui.withinProgressDialog(
      "Rendering Piggy stems…", { progress: 0 },
      async (update, signal) => {
        for (let index = 0; index < sourceTracks.length; index += 1) {
          if (signal.aborted) return;
          const source = sourceTracks[index]!;
          await update(
            `Rendering ${source.name || `stem ${index + 1}`}…`,
            Math.round(index / sourceTracks.length * 80),
          );
          const rendered = await context.resources.renderPreFxAudio(
            source, selection.time_selection_start,
            selection.time_selection_end,
          );
          const imported = await context.resources.importIntoProject(rendered);
          const destination = await context.application.song.createAudioTrack();
          destination.name = `${source.name || `Piggy Stem ${index + 1}`} · Commit`;
          const clip = await destination.createAudioClip({
            filePath: imported,
            startTime: selection.time_selection_start,
            duration: selection.time_selection_end - selection.time_selection_start,
            isWarped: false,
          });
          clip.name = destination.name;
        }
        await update("Piggy stem commit complete", 100);
      },
    );
  }

  context.commands.registerCommand("piggy.import.track", (argument: unknown) => {
    const track = context.getObjectFromHandle(argument as Handle, MidiTrack);
    void importProject(track, 0).catch((error: unknown) => console.error(error));
  });
  context.commands.registerCommand("piggy.export.clip", (argument: unknown) => {
    const clip = context.getObjectFromHandle(argument as Handle, MidiClip);
    void exportClip(clip).catch((error: unknown) => console.error(error));
  });
  context.commands.registerCommand("piggy.commit.stems", (argument: unknown) => {
    void commitStems(argument as ArrangementSelection).catch(
      (error: unknown) => console.error(error),
    );
  });
  context.commands.registerCommand(
    "piggy.import.arrangement",
    (argument: unknown) => {
      const selection = argument as ArrangementSelection;
      const handle = selection.selected_lanes[0];
      if (!handle) return;
      const track = context.getObjectFromHandle(handle, MidiTrack);
      void importProject(track, selection.time_selection_start).catch(
        (error: unknown) => console.error(error),
      );
    },
  );
  void context.ui.registerContextMenuAction(
    "MidiTrack",
    "Import Piggy Project…",
    "piggy.import.track",
  );
  void context.ui.registerContextMenuAction(
    "MidiTrack.ArrangementSelection",
    "Import Piggy Project Here…",
    "piggy.import.arrangement",
  );
  void context.ui.registerContextMenuAction(
    "MidiClip",
    "Export Clip to Piggy Project…",
    "piggy.export.clip",
  );
  void context.ui.registerContextMenuAction(
    "AudioTrack.ArrangementSelection",
    "Commit Piggy Stem(s) Pre-FX",
    "piggy.commit.stems",
  );
}

function safeFileName(value: string): string {
  const cleaned = value.replace(/[^A-Za-z0-9._ -]+/g, "_").trim();
  return cleaned.length === 0 ? "Live Export" : cleaned.slice(0, 80);
}

function escapeHtml(value: string): string {
  return value.replaceAll("&", "&amp;").replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;").replaceAll("\"", "&quot;");
}

function toLiveNote(note: PiggyTrackTransfer["notes"][number]): NoteDescription {
  return {
    pitch: note.pitch,
    startTime: note.startTime,
    duration: note.duration,
    velocity: note.velocity,
    probability: note.probability,
  };
}
