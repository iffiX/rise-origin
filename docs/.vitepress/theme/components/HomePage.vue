<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref } from "vue";
import { withBase } from "vitepress";
import { HOME_EN } from "../content/home_en";
import { HOME_ZH } from "../content/home_zh";
import ChapterScreen from "./ChapterScreen.vue";
import DecodeText from "./DecodeText.vue";
import SiteNav from "./SiteNav.vue";
import WorldWall from "./WorldWall.vue";

const props = defineProps<{ locale: "en" | "zh" }>();

const content = computed(() => (props.locale === "zh" ? HOME_ZH : HOME_EN));
const isPaused = ref(false);
const isWallActive = ref(true);
const currentId = ref("top");
const intro = ref<"pending" | "on" | "off">("pending");
const first = ref<HTMLElement | null>(null);
const screens = computed(() => [
  { id: "top", label: content.value.name },
  ...content.value.chapters.map((c) => ({ id: c.id, label: c.title })),
  { id: "end", label: content.value.end.title },
]);
let observer: IntersectionObserver | null = null;
let wallObserver: IntersectionObserver | null = null;

onMounted(() => {
  intro.value = window.matchMedia("(prefers-reduced-motion: reduce)").matches
    ? "off"
    : "on";
  observer = new IntersectionObserver(
    (entries) => {
      for (const entry of entries) {
        if (entry.isIntersecting) currentId.value = entry.target.id;
      }
    },
    { rootMargin: "-50% 0px -50% 0px" },
  );
  for (const screen of screens.value) {
    const element = document.getElementById(screen.id);
    if (element) observer.observe(element);
  }
  wallObserver = new IntersectionObserver(([entry]) => {
    isWallActive.value = entry.isIntersecting;
  });
  if (first.value) wallObserver.observe(first.value);
});

onBeforeUnmount(() => {
  observer?.disconnect();
  wallObserver?.disconnect();
});
</script>

<template>
  <div class="home" :data-intro="intro">
    <SiteNav :locale="locale" />
    <WorldWall
      :tiles="content.tiles"
      :is-paused="isPaused"
      :is-active="isWallActive"
    />

    <section id="top" ref="first" class="first">
      <div class="nameBlock">
        <p class="eyebrow">
          <span
            v-for="(line, index) in content.eyebrow"
            :key="line"
            class="eyebrowLine"
          >
            <DecodeText
              :text="line"
              :delay-ms="index * 120"
              :is-animated="intro === 'on'"
            />
          </span>
        </p>
        <h1 class="name" lang="en">
          <DecodeText
            :text="content.name"
            :duration-ms="480"
            :is-animated="intro === 'on'"
          />
        </h1>
        <div class="identity">
          <p v-for="sentence in content.identity" :key="sentence">
            {{ sentence }}
          </p>
        </div>
        <div class="links">
          <a
            v-for="link in content.links"
            :key="link.text"
            class="linkButton"
            :href="link.isExternal ? link.href : withBase(link.href)"
            :target="link.isExternal ? '_blank' : undefined"
            :rel="link.isExternal ? 'noreferrer' : undefined"
          >
            {{ link.text }}
            <span aria-hidden="true">↗</span>
          </a>
        </div>
      </div>

      <p class="corner cornerLeft">{{ content.cornerLeft }}</p>
      <p class="corner copyright" lang="en">{{ content.copyright }}</p>
    </section>

    <ChapterScreen
      v-for="chapter in content.chapters"
      :key="chapter.id"
      :chapter="chapter"
      :is-paused="isPaused"
    />

    <section id="end" class="end">
      <div class="endInner">
        <div class="groups">
          <div
            v-for="group in content.end.groups"
            :key="group.title"
            class="group"
          >
            <h2 class="groupTitle">{{ group.title }}</h2>
            <ul class="groupFeatures">
              <li
                v-for="feature in group.features"
                :key="feature"
                class="groupFeature"
              >
                {{ feature }}
              </li>
            </ul>
          </div>
        </div>
        <h2 class="endTitle">{{ content.end.title }}</h2>
        <ul class="papers">
          <li
            v-for="paper in content.end.papers"
            :key="paper.title"
            class="paper"
          >
            <a :href="paper.href" target="_blank" rel="noreferrer">
              <span class="paperVenue" lang="en">{{ paper.venue }}</span>
              <span class="paperTitle" lang="en">{{ paper.title }}</span>
            </a>
          </li>
        </ul>
        <div class="links">
          <a
            v-for="link in content.end.links"
            :key="link.text"
            class="linkButton"
            :href="link.isExternal ? link.href : withBase(link.href)"
            :target="link.isExternal ? '_blank' : undefined"
            :rel="link.isExternal ? 'noreferrer' : undefined"
          >
            {{ link.text }}
            <span aria-hidden="true">↗</span>
          </a>
        </div>
        <p class="note">{{ content.end.note }}</p>
      </div>
    </section>

    <nav class="dots" :aria-label="content.pagerLabel">
      <a
        v-for="screen in screens"
        :key="screen.id"
        class="dot"
        :class="{ isCurrent: screen.id === currentId }"
        :href="`#${screen.id}`"
        :aria-label="screen.label"
        :aria-current="screen.id === currentId ? 'true' : undefined"
      />
      <button
        class="pause"
        type="button"
        :aria-label="isPaused ? content.playLabel : content.pauseLabel"
        @click="isPaused = !isPaused"
      >
        <svg v-if="isPaused" viewBox="0 0 10 10" aria-hidden="true">
          <path d="M3 1.5 8 5 3 8.5Z" fill="currentColor" />
        </svg>
        <svg v-else viewBox="0 0 10 10" aria-hidden="true">
          <path d="M3 1.5v7M7 1.5v7" stroke="currentColor" fill="none" />
        </svg>
      </button>
    </nav>
  </div>
</template>

<style scoped>
.home {
  position: relative;
  min-height: 100dvh;
  background: var(--color-base);
  color: var(--color-fg-2);
  font-family: var(--font-body);
}

.first {
  position: relative;
  z-index: 1;
  height: 100dvh;
  min-height: 560px;
  pointer-events: none;
}

.nameBlock {
  position: absolute;
  top: 50%;
  left: var(--edge);
  width: min(52ch, calc(100% / 3 + var(--space-8)));
  transform: translateY(-50%);
}

.eyebrow {
  margin: 0 0 1.1em;
  color: var(--color-fg-2);
  font-family: var(--font-display);
  font-size: var(--text-sm);
  font-weight: 500;
  letter-spacing: 0.3em;
  text-transform: uppercase;
}

.eyebrow:lang(zh) {
  letter-spacing: var(--tracking-zh-wide);
}

.eyebrowLine {
  display: block;
}

.name {
  position: relative;
  top: 0.12em;
  margin: 0;
  color: var(--color-fg);
  font-family: var(--font-display);
  font-size: var(--text-3xl);
  font-weight: 300;
  letter-spacing: 0.12em;
  line-height: 0.98;
  text-transform: uppercase;
  white-space: nowrap;
}

.identity {
  display: flex;
  flex-direction: column;
  gap: var(--space-3);
  margin-top: var(--space-6);
  font-size: var(--text-md);
  line-height: 1.65;
}

.identity p {
  margin: 0;
}

.links {
  display: flex;
  flex-wrap: wrap;
  gap: var(--space-3);
  margin-top: var(--space-6);
}

.linkButton {
  display: inline-flex;
  align-items: center;
  gap: var(--space-3);
  min-height: var(--hit-size);
  padding: 0 var(--space-5);
  border: 1px solid var(--color-fg-3);
  color: var(--color-fg);
  font-family: var(--font-display);
  font-size: var(--text-link);
  font-weight: 600;
  letter-spacing: 0.22em;
  text-transform: uppercase;
  pointer-events: auto;
  transition: border-color var(--motion-fast) var(--ease);
}

.linkButton:hover {
  border-color: var(--color-fg);
}

.linkButton:lang(zh) {
  letter-spacing: var(--tracking-zh-wide);
}

.corner {
  position: absolute;
  bottom: var(--edge);
  margin: 0;
  color: var(--color-fg-3);
  font-family: var(--font-display);
  font-size: var(--text-sm);
  font-weight: 500;
  letter-spacing: 0.28em;
  text-transform: uppercase;
}

.corner:lang(zh) {
  letter-spacing: var(--tracking-zh-wide);
}

.cornerLeft {
  left: var(--edge);
}

.copyright {
  left: 33%;
  font-family: var(--font-mono);
  font-size: var(--text-label);
  font-weight: 400;
  letter-spacing: 0.06em;
  text-transform: none;
  white-space: nowrap;
}

/* The entrance. Until the page has JavaScript its text is hidden, and it shows anyway at 3 s. */
@media (scripting: enabled) and (prefers-reduced-motion: no-preference) {
  .home[data-intro="pending"]
    :is(.eyebrowLine, .name, .identity p, .links, .corner) {
    animation: home-fade 1ms linear 3s both;
  }
}

.home[data-intro="on"] .identity p {
  animation: home-rise var(--motion-slow) var(--ease) 600ms both;
}

.home[data-intro="on"] .identity p:nth-child(2) {
  animation-delay: 760ms;
}

.home[data-intro="on"] :is(.links, .corner) {
  animation: home-fade var(--motion-base) var(--ease) 1050ms both;
}

@keyframes home-rise {
  from {
    opacity: 0;
    transform: translateY(var(--space-2));
  }
  to {
    opacity: 1;
    transform: none;
  }
}

@keyframes home-fade {
  from {
    opacity: 0;
  }
  to {
    opacity: 1;
  }
}

/* The last screen */
.end {
  position: relative;
  z-index: 1;
  display: flex;
  align-items: center;
  min-height: 70dvh;
  padding: var(--space-9) var(--edge);
  background: var(--color-base);
}

.endInner {
  width: 100%;
  max-width: 1120px;
}

.groups {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: var(--space-7);
  margin-bottom: var(--space-9);
}

.groupTitle {
  margin: 0 0 var(--space-5);
  color: var(--color-fg);
  font-family: var(--font-display);
  font-size: var(--text-2xl);
  font-weight: 300;
  letter-spacing: 0.12em;
  line-height: 1.05;
  text-transform: uppercase;
}

.groupTitle:lang(zh) {
  letter-spacing: var(--tracking-zh);
}

.groupFeatures {
  margin: 0;
  padding: 0;
  list-style: none;
}

.groupFeature {
  padding: var(--space-3) 0;
  border-top: var(--line);
  color: var(--color-fg);
  font-size: var(--text-md);
  line-height: 1.45;
}

.endTitle {
  margin: 0;
  color: var(--color-fg);
  font-family: var(--font-display);
  font-size: var(--text-2xl);
  font-weight: 300;
  letter-spacing: 0.12em;
  line-height: 1.05;
  text-transform: uppercase;
}

.endTitle:lang(zh) {
  letter-spacing: var(--tracking-zh);
}

.papers {
  margin: var(--space-6) 0 0;
  padding: 0;
  list-style: none;
}

.paper {
  border-top: var(--line);
}

.paper a {
  display: flex;
  flex-wrap: wrap;
  gap: var(--space-1) var(--space-6);
  padding: var(--space-3) 0;
  color: var(--color-fg);
}

.paperVenue {
  min-width: 22ch;
  color: var(--color-fg-3);
  font-family: var(--font-mono);
  font-size: var(--text-label);
  letter-spacing: 0.06em;
  line-height: 1.9;
}

.paperTitle {
  text-decoration: underline;
  text-decoration-color: var(--color-fg-3);
  text-decoration-thickness: 1px;
  text-underline-offset: 3px;
}

.note {
  margin: var(--space-6) 0 0;
  color: var(--color-fg-3);
  font-family: var(--font-mono);
  font-size: var(--text-label);
  letter-spacing: 0.06em;
}

/* The page's position: a column of dots at the right edge. */
.dots {
  position: fixed;
  top: 50%;
  right: calc(var(--edge) - var(--space-4));
  z-index: 15;
  display: flex;
  flex-direction: column;
  align-items: center;
  transform: translateY(-50%);
}

.dot {
  display: flex;
  align-items: center;
  justify-content: center;
  width: var(--space-5);
  height: var(--space-5);
}

.dot::before {
  content: "";
  display: block;
  width: var(--dot-size);
  height: var(--dot-size);
  border-radius: 50%;
  background: var(--color-fg-3);
  transition:
    width var(--motion-base) var(--ease),
    height var(--motion-base) var(--ease),
    background var(--motion-base) var(--ease);
}

.dot:hover::before {
  background: var(--color-fg);
}

.dot.isCurrent::before {
  width: var(--dot-size-current);
  height: var(--dot-size-current);
  background: var(--color-accent);
}

.pause {
  display: flex;
  align-items: center;
  justify-content: center;
  width: var(--pause-size);
  height: var(--pause-size);
  margin-top: var(--space-3);
  padding: 0;
  border: 1px solid var(--color-rule);
  border-radius: 50%;
  background: var(--color-base);
  color: var(--color-fg);
  cursor: pointer;
  transition: border-color var(--motion-fast) var(--ease);
}

.pause:hover {
  border-color: var(--color-fg);
}

.pause svg {
  width: 10px;
  height: 10px;
}

@media (max-width: 899px), (orientation: portrait) {
  .first {
    height: 100dvh;
  }

  .groups {
    grid-template-columns: minmax(0, 1fr);
  }

  .nameBlock {
    top: calc(var(--edge) + var(--nav-height) + var(--space-5));
    right: var(--edge);
    width: auto;
    transform: none;
  }

  .name {
    font-size: clamp(2.5rem, 11vw, 4rem);
  }

  .identity {
    font-size: var(--text-caption);
  }

  .corner {
    display: none;
  }

  .dots {
    display: none;
  }
}
</style>
