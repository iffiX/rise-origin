<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref, watch } from "vue";

const props = withDefaults(
  defineProps<{
    text: string;
    delayMs?: number;
    durationMs?: number;
    isAnimated?: boolean;
  }>(),
  { delayMs: 0, durationMs: 360, isAnimated: true },
);

// The characters a decoding label cycles through before it settles.
const DECODE_GLYPHS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
const HAN_PATTERN = /[㐀-鿿豈-﫿]/;
const KEPT_PATTERN = /[ ·\n　-〿＀-￯]/;

const shown = ref(props.text);
let frame = 0;

function randomOf(characters: string | readonly string[]): string {
  return characters[Math.floor(Math.random() * characters.length)];
}

function scrambled(text: string, settled: number, han: readonly string[]) {
  let out = "";
  for (let index = 0; index < text.length; index += 1) {
    const char = text[index];
    if (index < settled || KEPT_PATTERN.test(char)) out += char;
    else if (HAN_PATTERN.test(char)) out += randomOf(han);
    else out += randomOf(DECODE_GLYPHS);
  }
  return out;
}

function decode(wait: number) {
  cancelAnimationFrame(frame);
  const isStill =
    !props.isAnimated ||
    window.matchMedia("(prefers-reduced-motion: reduce)").matches;
  if (isStill) {
    shown.value = props.text;
    return;
  }
  const text = props.text;
  const han = [...new Set([...text].filter((c) => HAN_PATTERN.test(c)))];
  const startAt = performance.now() + wait;
  function tick(now: number) {
    const progress = Math.min(
      Math.max((now - startAt) / props.durationMs, 0),
      1,
    );
    shown.value =
      progress >= 1
        ? text
        : scrambled(text, Math.floor(progress * text.length), han);
    if (progress < 1) frame = requestAnimationFrame(tick);
  }
  frame = requestAnimationFrame(tick);
}

onMounted(() => decode(props.delayMs));
watch(
  () => props.text,
  () => decode(0),
);
onBeforeUnmount(() => cancelAnimationFrame(frame));

defineExpose({ decode });
</script>

<template>
  <span class="visually-hidden">{{ text }}</span>
  <span class="held" aria-hidden="true">
    <span class="size">{{ text }}</span>
    <span class="shown">{{ shown }}</span>
  </span>
</template>

<style scoped>
/* The decoding text keeps the size of its final text, so nothing moves. */
.held {
  position: relative;
  display: inline-grid;
}

.size {
  grid-area: 1 / 1;
  visibility: hidden;
}

.shown {
  position: absolute;
  inset: 0;
  overflow: hidden;
  white-space: inherit;
}
</style>
