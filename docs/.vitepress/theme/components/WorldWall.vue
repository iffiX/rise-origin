<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref, watch } from "vue";
import { withBase } from "vitepress";
import type { WallTile } from "../content/types";

const props = defineProps<{
  tiles: readonly WallTile[];
  isPaused: boolean;
  isActive: boolean;
}>();

const COLUMN_COUNT = 3;
const COLUMN_MIN_TILES = 5;
const DECODER_SLOTS_DESKTOP = 6;
const DECODER_SLOTS_PHONE = 2;
const LIGHT_PERIOD_MS = 7000;
const SCHEDULE_PERIOD_MS = 1000;
const PHONE_QUERY = "(max-width: 899px), (orientation: portrait)";

interface PlacedTile {
  key: string;
  tile: WallTile;
}

// Each column holds its tiles twice, so a track that moves by half its height loops.
const columns = computed<PlacedTile[][]>(() =>
  Array.from({ length: COLUMN_COUNT }, (_, column) => {
    let tiles = props.tiles.filter((_, i) => i % COLUMN_COUNT === column);
    while (tiles.length < COLUMN_MIN_TILES) tiles = [...tiles, ...tiles];
    return [...tiles, ...tiles].map((tile, row) => ({
      key: `${column}-${row}`,
      tile,
    }));
  }),
);

const root = ref<HTMLElement | null>(null);
const litKey = ref("");
const isPlaced = ref(false);
const heldKey = ref("");
const visibleTiles = new Set<HTMLElement>();
let observer: IntersectionObserver | null = null;
let scheduleTimer = 0;
let lightTimer = 0;
let isStill = false;

function tileByKey(key: string): WallTile | undefined {
  for (const column of columns.value) {
    const placed = column.find((candidate) => candidate.key === key);
    if (placed) return placed.tile;
  }
  return undefined;
}

function setLit(key: string) {
  litKey.value = key;
}

function focusDistance(element: HTMLElement): number {
  const rect = element.getBoundingClientRect();
  const dx = rect.left + rect.width / 2 - window.innerWidth * 0.68;
  const dy = rect.top + rect.height / 2 - window.innerHeight * 0.5;
  return Math.hypot(dx, dy);
}

function rankedTiles(): HTMLElement[] {
  return [...visibleTiles].sort((a, b) => focusDistance(a) - focusDistance(b));
}

function startVideo(element: HTMLElement) {
  const video = element.querySelector("video");
  if (!video) return;
  if (!video.getAttribute("src")) {
    video.setAttribute("src", video.dataset.src ?? "");
  }
  void video.play().catch(() => undefined);
}

// Giving up the source frees its decoder, and the poster shows again.
function releaseVideo(element: HTMLElement) {
  const video = element.querySelector("video");
  if (!video || !video.getAttribute("src")) return;
  video.pause();
  video.removeAttribute("src");
  video.load();
}

function pauseVideo(element: HTMLElement) {
  element.querySelector("video")?.pause();
}

function schedule() {
  if (!root.value || isStill) return;
  const isRunning = props.isActive && !props.isPaused;
  const slots = window.matchMedia(PHONE_QUERY).matches
    ? DECODER_SLOTS_PHONE
    : DECODER_SLOTS_DESKTOP;
  const ranked = rankedTiles();
  const playing = new Set(ranked.slice(0, slots));
  const lit = litKey.value
    ? root.value.querySelector<HTMLElement>(`[data-key="${litKey.value}"]`)
    : null;
  if (lit && visibleTiles.has(lit)) playing.add(lit);
  for (const element of root.value.querySelectorAll<HTMLElement>(".tile")) {
    if (!visibleTiles.has(element)) releaseVideo(element);
    else if (!isRunning) pauseVideo(element);
    else if (playing.has(element)) startVideo(element);
    else pauseVideo(element);
  }
}

// The light moves to another tile well inside the frame, showing another world.
function moveLight() {
  if (!props.isActive || props.isPaused || heldKey.value) return;
  const current = tileByKey(litKey.value);
  const isPhone = window.matchMedia(PHONE_QUERY).matches;
  const topLimit = window.innerHeight * (isPhone ? 0.58 : 0.1);
  const leftLimit = isPhone ? 0 : window.innerWidth * 0.36;
  const candidates = rankedTiles().filter((element) => {
    const rect = element.getBoundingClientRect();
    const isInside =
      rect.left + rect.width / 2 > leftLimit &&
      rect.top > topLimit &&
      rect.bottom < window.innerHeight;
    return isInside && element.dataset.clip !== current?.clip;
  });
  const chosen = candidates[Math.floor(Math.random() * candidates.length)];
  if (chosen?.dataset.key) setLit(chosen.dataset.key);
  schedule();
}

function holdLight(key: string) {
  heldKey.value = key;
  setLit(key);
  schedule();
}

function releaseLight() {
  heldKey.value = "";
}

onMounted(() => {
  const connection = (
    navigator as Navigator & {
      connection?: { saveData?: boolean; effectiveType?: string };
    }
  ).connection;
  isStill =
    window.matchMedia("(prefers-reduced-motion: reduce)").matches ||
    connection?.saveData === true ||
    ["slow-2g", "2g", "3g"].includes(connection?.effectiveType ?? "");
  observer = new IntersectionObserver((entries) => {
    for (const entry of entries) {
      const element = entry.target as HTMLElement;
      if (entry.isIntersecting) visibleTiles.add(element);
      else visibleTiles.delete(element);
    }
    if (!litKey.value) moveLight();
    schedule();
  });
  for (const element of root.value?.querySelectorAll(".tile") ?? []) {
    observer.observe(element);
  }
  isPlaced.value = true;
  scheduleTimer = window.setInterval(schedule, SCHEDULE_PERIOD_MS);
  if (!isStill) lightTimer = window.setInterval(moveLight, LIGHT_PERIOD_MS);
});

onBeforeUnmount(() => {
  observer?.disconnect();
  window.clearInterval(scheduleTimer);
  window.clearInterval(lightTimer);
});

watch(() => [props.isPaused, props.isActive], schedule);
</script>

<template>
  <div
    ref="root"
    class="wall"
    :class="{ isPaused, isPlaced, isOff: !isActive }"
    aria-hidden="true"
  >
    <div v-for="(column, index) in columns" :key="index" class="column">
      <div class="track" :class="{ isReversed: index % 2 === 1 }">
        <div
          v-for="placed in column"
          :key="placed.key"
          class="tile"
          :class="{ isLit: placed.key === litKey }"
          :data-key="placed.key"
          :data-clip="placed.tile.clip"
          @pointerenter="holdLight(placed.key)"
          @pointerleave="releaseLight"
        >
          <video
            muted
            loop
            playsinline
            preload="none"
            :poster="withBase(`/media/wall/${placed.tile.clip}.webp`)"
            :data-src="withBase(`/media/wall/${placed.tile.clip}.mp4`)"
          />
        </div>
      </div>
    </div>
  </div>
</template>

<style scoped>
/* A full-screen wall that falls off into black at the frame's edges and behind the text. */
.wall {
  position: fixed;
  inset: 0;
  z-index: 0;
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: var(--wall-gap);
  overflow: hidden;
  background: var(--color-base);
  mask-image:
    linear-gradient(
      to right,
      transparent 0,
      transparent 28%,
      var(--color-fg) 58%,
      var(--color-fg) 90%,
      transparent 100%
    ),
    linear-gradient(
      to bottom,
      transparent 0,
      var(--color-fg) 28%,
      var(--color-fg) 78%,
      transparent 100%
    );
  mask-composite: intersect;
  transition: opacity var(--motion-slow) var(--ease);
}

.wall.isOff {
  opacity: 0;
  pointer-events: none;
}

.column {
  min-width: 0;
  overflow: hidden;
}

.track {
  display: flex;
  flex-direction: column;
  gap: var(--wall-gap);
  animation: wall-rise var(--wall-loop) linear infinite;
}

.track.isReversed {
  animation-direction: reverse;
}

.isPaused .track,
.isOff .track {
  animation-play-state: paused;
}

.tile {
  aspect-ratio: 16 / 9;
  background: var(--color-code);
}

.tile video {
  display: block;
  width: 100%;
  height: 100%;
  object-fit: cover;
  filter: var(--wall-rest);
  transition: filter var(--motion-slow) var(--ease);
}

.tile.isLit video {
  filter: var(--wall-lit);
}

@keyframes wall-rise {
  from {
    transform: translate3d(0, 0, 0);
  }
  to {
    transform: translate3d(0, calc(-50% - var(--wall-gap) / 2), 0);
  }
}

@media (max-width: 899px), (orientation: portrait) {
  .wall {
    grid-template-columns: minmax(0, 1fr);
    mask-image: linear-gradient(
      to bottom,
      transparent 0,
      transparent 56%,
      var(--color-fg) 68%,
      var(--color-fg) 88%,
      transparent 100%
    );
    mask-composite: add;
  }

  .column:nth-child(n + 2) {
    display: none;
  }
}

@media (prefers-reduced-motion: reduce) {
  .track {
    animation: none;
  }
}
</style>
