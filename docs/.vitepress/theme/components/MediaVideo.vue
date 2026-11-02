<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref } from "vue";
import { withBase } from "vitepress";

const props = defineProps<{ src: string; poster?: string; alt?: string }>();

const video = ref<HTMLVideoElement | null>(null);
let observer: IntersectionObserver | null = null;

onMounted(() => {
  if (window.matchMedia("(prefers-reduced-motion: reduce)").matches) return;
  observer = new IntersectionObserver(
    ([entry]) => {
      const element = video.value;
      if (!element) return;
      if (entry.isIntersecting) {
        if (!element.getAttribute("src")) element.src = withBase(props.src);
        void element.play().catch(() => undefined);
      } else {
        element.pause();
      }
    },
    { rootMargin: "25% 0px" },
  );
  if (video.value) observer.observe(video.value);
});

onBeforeUnmount(() => observer?.disconnect());
</script>

<template>
  <video
    ref="video"
    muted
    loop
    playsinline
    preload="none"
    :aria-label="alt"
    :poster="poster ? withBase(poster) : undefined"
  />
</template>

<style scoped>
video {
  aspect-ratio: 16 / 9;
  cursor: default;
}
</style>
