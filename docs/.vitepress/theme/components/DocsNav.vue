<script setup lang="ts">
import { computed } from "vue";
import { useData, withBase } from "vitepress";
import { SITE_NAV_EN, SITE_NAV_ZH, navAttributes } from "../content/site_nav";

defineProps<{ isScreen?: boolean }>();

const { page, lang } = useData();

const nav = computed(() =>
  lang.value === "zh-CN" ? SITE_NAV_ZH : SITE_NAV_EN,
);
const path = computed(() =>
  page.value.relativePath
    .replace(/^zh-CN\//, "")
    .replace(/(^|\/)index\.md$/, "$1")
    .replace(/\.md$/, ""),
);
const currentSection = computed(() =>
  path.value.startsWith("examples/") ? "examples" : "docs",
);
// The same page in the other language.
const otherLanguageHref = computed(() =>
  withBase(lang.value === "zh-CN" ? `/${path.value}` : `/zh-CN/${path.value}`),
);
</script>

<template>
  <nav class="words" :class="{ isScreen }">
    <a class="word language" :href="otherLanguageHref">
      {{ nav.language.text }}
    </a>
    <template v-for="word in nav.words" :key="word.text">
      <span class="separator" aria-hidden="true">·</span>
      <a
        class="word"
        :class="{ isCurrent: word.section === currentSection }"
        v-bind="navAttributes(word, withBase)"
      >
        {{ word.text }}
      </a>
    </template>
  </nav>
</template>

<style scoped>
.words {
  display: flex;
  align-items: center;
  gap: var(--space-3);
  margin-right: var(--space-5);
  pointer-events: auto;
}

.word {
  position: relative;
  display: inline-block;
  padding: var(--space-2) 0;
  color: var(--color-fg);
  font-family: var(--font-display);
  font-size: var(--text-sm);
  font-weight: 500;
  letter-spacing: 0.28em;
  line-height: 1;
  text-transform: uppercase;
}

.word:lang(zh) {
  letter-spacing: var(--tracking-zh-wide);
}

.language:lang(en) {
  font-family: var(--font-system);
  letter-spacing: var(--tracking-zh-wide);
}

.separator {
  color: var(--color-fg-3);
}

.word::after {
  content: "";
  position: absolute;
  right: 0;
  bottom: 0;
  left: 0;
  height: 1px;
  background: currentColor;
  transform: scaleX(0);
  transform-origin: left center;
  transition: transform var(--motion-base) var(--ease);
}

.word:hover::after,
.word:focus-visible::after,
.word.isCurrent::after {
  transform: scaleX(1);
}

.isScreen {
  flex-direction: column;
  align-items: flex-start;
  gap: var(--space-4);
  margin: var(--space-5) 0 0;
}

.isScreen .separator {
  display: none;
}

/* The bar folds into the menu button at the theme's own width. */
@media (max-width: 767px) {
  .words:not(.isScreen) {
    display: none;
  }
}
</style>
