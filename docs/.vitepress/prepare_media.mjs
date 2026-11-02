/**
 * Encode every clip the site shows from its source into public/media.
 *
 * Crop, scale and encode are the only edits. A source can be a video, or a PNG
 * that holds a still until its video exists. A clip whose output is newer than
 * its source is skipped. RISE_MEDIA_ROOT is the folder that holds the source
 * repositories, by default the parent of this repository.
 */
import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, statSync } from "node:fs";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const docsRoot = fileURLToPath(new URL("..", import.meta.url));
const mediaRoot = process.env.RISE_MEDIA_ROOT || resolve(docsRoot, "../..");
const clips = JSON.parse(
  readFileSync(new URL("./clips.json", import.meta.url), "utf8"),
);

const STILL_SECONDS = 2;
const KINDS = {
  wall: { folder: "wall", width: 854, crf: 25, maxSeconds: 8, limitMb: 5 },
  chapters: {
    folder: "chapters",
    width: 1920,
    crf: 20,
    maxSeconds: 20,
    limitMb: 24,
  },
};

function isUpToDate(output, source) {
  return (
    existsSync(output) && statSync(output).mtimeMs > statSync(source).mtimeMs
  );
}

function runFfmpeg(args) {
  const result = spawnSync("ffmpeg", ["-y", "-v", "error", ...args], {
    stdio: "inherit",
  });
  if (result.status !== 0) {
    throw new Error(`ffmpeg failed: ${args.join(" ")}`);
  }
}

function encodeClip(clip, kind) {
  const source = join(mediaRoot, clip.source);
  if (!existsSync(source)) {
    console.log(`missing source, skipped: ${clip.id} (${clip.source})`);
    return;
  }
  const folder = join(docsRoot, "public/media", kind.folder);
  mkdirSync(folder, { recursive: true });
  const video = join(folder, `${clip.id}.mp4`);
  const poster = join(folder, `${clip.id}.webp`);
  const isStill = source.endsWith(".png");
  const scale = `scale=${kind.width}:-2:flags=lanczos`;
  const input = isStill
    ? ["-loop", "1", "-framerate", "30", "-t", String(STILL_SECONDS)]
    : [
        "-ss",
        String(clip.start),
        "-t",
        String(Math.min(clip.seconds, kind.maxSeconds)),
      ];
  if (!isUpToDate(video, source)) {
    runFfmpeg([
      ...input,
      "-i",
      source,
      "-an",
      "-vf",
      scale,
      "-c:v",
      "libx264",
      "-preset",
      "slow",
      "-crf",
      String(clip.crf ?? kind.crf),
      "-pix_fmt",
      "yuv420p",
      "-movflags",
      "+faststart",
      video,
    ]);
  }
  if (!isUpToDate(poster, source)) {
    const seek = isStill
      ? []
      : ["-ss", String(clip.start + (clip.posterAt ?? 0))];
    runFfmpeg([
      ...seek,
      "-i",
      source,
      "-frames:v",
      "1",
      "-vf",
      scale,
      "-c:v",
      "libwebp",
      "-quality",
      "86",
      poster,
    ]);
  }
  const megabytes = statSync(video).size / 1e6;
  const note =
    megabytes > kind.limitMb ? `, over the ${kind.limitMb} MB budget` : "";
  console.log(`${kind.folder}/${clip.id}: ${megabytes.toFixed(2)} MB${note}`);
}

for (const clip of clips.wall) encodeClip(clip, KINDS.wall);
for (const clip of clips.chapters) encodeClip(clip, KINDS.chapters);
