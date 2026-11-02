<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref, watch } from "vue";
import { withBase } from "vitepress";
import type { Chapter } from "../content/types";
import DecodeText from "./DecodeText.vue";

const props = defineProps<{ chapter: Chapter; isPaused: boolean }>();

const screen = ref<HTMLElement | null>(null);
const video = ref<HTMLVideoElement | null>(null);
const decodedTitle = ref<InstanceType<typeof DecodeText> | null>(null);
const isInView = ref(false);
let isStill = false;
let nearObserver: IntersectionObserver | null = null;
let viewObserver: IntersectionObserver | null = null;

function applyPlayback() {
  const element = video.value;
  if (!element || isStill) return;
  if (isInView.value && !props.isPaused) {
    void element.play().catch(() => undefined);
  } else {
    element.pause();
  }
}

onMounted(() => {
  isStill = window.matchMedia("(prefers-reduced-motion: reduce)").matches;
  // The source loads one screen before the chapter arrives.
  nearObserver = new IntersectionObserver(
    ([entry]) => {
      if (entry.isIntersecting && video.value && !isStill) {
        video.value.src = withBase(`/media/chapters/${props.chapter.clip}.mp4`);
        nearObserver?.disconnect();
      }
    },
    { rootMargin: "100% 0px" },
  );
  viewObserver = new IntersectionObserver(
    ([entry]) => {
      const isArriving = entry.isIntersecting && !isInView.value;
      isInView.value = entry.isIntersecting;
      if (isArriving) decodedTitle.value?.decode(0);
      applyPlayback();
    },
    { threshold: 0.35 },
  );
  if (screen.value) {
    nearObserver.observe(screen.value);
    viewObserver.observe(screen.value);
  }
});

onBeforeUnmount(() => {
  nearObserver?.disconnect();
  viewObserver?.disconnect();
});

watch(() => props.isPaused, applyPlayback);
</script>

<template>
  <section :id="chapter.id" ref="screen" class="chapter">
    <div class="stage" aria-hidden="true">
      <video
        ref="video"
        muted
        loop
        playsinline
        preload="none"
        :poster="withBase(`/media/chapters/${chapter.clip}.webp`)"
      />
    </div>

    <div class="titleFrame">
      <span class="bracket bracketLeft" aria-hidden="true" />
      <span class="bracket bracketRight" aria-hidden="true" />
      <h2 class="title">
        <DecodeText
          ref="decodedTitle"
          :text="chapter.title"
          :duration-ms="480"
        />
      </h2>
      <ul class="features">
        <li v-for="feature in chapter.features" :key="feature" class="feature">
          {{ feature }}
        </li>
      </ul>
    </div>
  </section>
</template>

<style scoped>
.chapter {
  position: relative;
  z-index: 1;
  display: flex;
  align-items: flex-end;
  min-height: 100dvh;
  padding: calc(var(--edge) + var(--nav-height)) var(--edge) var(--edge);
  overflow: hidden;
  background: var(--color-base);
}

/* The render at its own colours fills the right, falling off into black under the text. */
.stage {
  position: absolute;
  inset: 0;
  mask-image:
    linear-gradient(
      to right,
      transparent 0,
      transparent 20%,
      var(--color-fg) 46%
    ),
    linear-gradient(
      to bottom,
      transparent 0,
      var(--color-fg) 18%,
      var(--color-fg) 92%,
      transparent 100%
    );
  mask-composite: intersect;
}

.stage video {
  display: block;
  width: 100%;
  height: 100%;
  object-fit: cover;
}

.titleFrame {
  position: relative;
  width: min(36%, 620px);
  padding: var(--space-6);
}

.bracket {
  position: absolute;
  top: 0;
  bottom: 0;
  width: var(--bracket-arm);
  border: 1px solid var(--color-fg);
}

.bracketLeft {
  left: 0;
  border-right: 0;
}

.bracketRight {
  right: 0;
  border-left: 0;
}

.title {
  margin: 0;
  color: var(--color-fg);
  font-family: var(--font-display);
  font-size: clamp(1.75rem, 3vw, 3.25rem);
  font-weight: 300;
  letter-spacing: 0.12em;
  line-height: 1.05;
  text-transform: uppercase;
}

.title:lang(zh) {
  letter-spacing: var(--tracking-zh);
}

.features {
  margin: var(--space-5) 0 0;
  padding: 0;
  list-style: none;
}

.feature {
  padding: var(--space-3) 0;
  border-top: var(--line);
  color: var(--color-fg);
  font-size: var(--text-md);
  line-height: 1.45;
}

@media (max-width: 899px), (orientation: portrait) {
  .chapter {
    flex-direction: column;
    align-items: stretch;
    gap: var(--space-5);
    min-height: auto;
    padding: var(--space-8) var(--edge);
  }

  .stage {
    position: relative;
    inset: auto;
    aspect-ratio: 16 / 9;
    margin: 0 calc(0px - var(--edge));
    mask-image: none;
  }

  .titleFrame {
    width: auto;
  }

  .feature {
    font-size: var(--text-caption);
  }
}
</style>
