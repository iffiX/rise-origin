<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref } from "vue";

interface Picture {
  src: string;
  alt: string;
}

const pictures = ref<Picture[]>([]);
const index = ref(-1);
let touchStartX = 0;
const SWIPE_DISTANCE_PX = 48;

function close() {
  index.value = -1;
}

function step(delta: number) {
  const count = pictures.value.length;
  index.value = (index.value + delta + count) % count;
}

// Every picture of the page opens larger, in page order.
function onDocumentClick(event: MouseEvent) {
  const target = event.target as HTMLElement;
  if (target.tagName !== "IMG" || !target.closest(".vp-doc")) return;
  const images = [
    ...document.querySelectorAll<HTMLImageElement>(".vp-doc img"),
  ];
  pictures.value = images.map((image) => ({
    src: image.currentSrc || image.src,
    alt: image.alt,
  }));
  index.value = images.indexOf(target as HTMLImageElement);
}

function onKeydown(event: KeyboardEvent) {
  if (index.value < 0) return;
  if (event.key === "Escape") close();
  else if (event.key === "ArrowRight") step(1);
  else if (event.key === "ArrowLeft") step(-1);
}

function onTouchStart(event: TouchEvent) {
  touchStartX = event.changedTouches[0].clientX;
}

function onTouchEnd(event: TouchEvent) {
  const distance = event.changedTouches[0].clientX - touchStartX;
  if (Math.abs(distance) > SWIPE_DISTANCE_PX) step(distance < 0 ? 1 : -1);
}

onMounted(() => {
  document.addEventListener("click", onDocumentClick);
  document.addEventListener("keydown", onKeydown);
});

onBeforeUnmount(() => {
  document.removeEventListener("click", onDocumentClick);
  document.removeEventListener("keydown", onKeydown);
});
</script>

<template>
  <Teleport to="body">
    <div
      v-if="index >= 0"
      class="lightbox"
      role="dialog"
      aria-modal="true"
      @click.self="close"
      @touchstart.passive="onTouchStart"
      @touchend.passive="onTouchEnd"
    >
      <img :src="pictures[index].src" :alt="pictures[index].alt" />
      <p class="description">{{ pictures[index].alt }}</p>
      <button class="close" type="button" aria-label="Close" @click="close">
        ×
      </button>
    </div>
  </Teleport>
</template>

<style scoped>
.lightbox {
  position: fixed;
  inset: 0;
  z-index: 100;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: var(--space-3);
  padding: var(--edge);
  background: var(--color-scrim);
}

img {
  min-height: 0;
  max-width: 100%;
  max-height: calc(100% - var(--space-9));
  object-fit: contain;
}

.description {
  max-width: 62ch;
  margin: 0;
  color: var(--color-fg-2);
  font-family: var(--font-mono);
  font-size: var(--text-label);
  letter-spacing: 0.06em;
  text-align: center;
}

.close {
  position: absolute;
  top: var(--space-4);
  right: var(--space-4);
  width: var(--hit-size);
  height: var(--hit-size);
  border: 0;
  background: none;
  color: var(--color-fg);
  font-size: var(--text-xl);
  cursor: pointer;
}
</style>
