<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref } from "vue";
import { withBase } from "vitepress";
import { SITE_NAV_EN, SITE_NAV_ZH, navAttributes } from "../content/site_nav";

const props = defineProps<{ locale: "en" | "zh" }>();

const nav = computed(() => (props.locale === "zh" ? SITE_NAV_ZH : SITE_NAV_EN));
const isMenuOpen = ref(false);
const isScrolled = ref(false);

function updateScrolled() {
  isScrolled.value = window.scrollY > 0;
}

onMounted(() => {
  updateScrolled();
  window.addEventListener("scroll", updateScrolled, { passive: true });
});

onBeforeUnmount(() => window.removeEventListener("scroll", updateScrolled));
</script>

<template>
  <header class="nav" :class="{ isScrolled }">
    <a class="name" lang="en" v-bind="navAttributes(nav.brand, withBase)">
      {{ nav.brand.text }}
    </a>
    <nav class="links">
      <ul class="list">
        <li class="item">
          <a class="link language" :href="withBase(nav.language.href)">
            {{ nav.language.text }}
          </a>
        </li>
        <li v-for="word in nav.words" :key="word.text" class="item">
          <a class="link" v-bind="navAttributes(word, withBase)">
            {{ word.text }}
          </a>
        </li>
      </ul>
    </nav>
    <button
      class="menuButton"
      type="button"
      :aria-expanded="isMenuOpen"
      @click="isMenuOpen = !isMenuOpen"
    >
      {{ nav.menuLabel }}
    </button>
    <div v-if="isMenuOpen" class="sheet">
      <a class="sheetLink" :href="withBase(nav.language.href)">
        {{ nav.language.text }}
      </a>
      <a
        v-for="word in nav.words"
        :key="word.text"
        class="sheetLink"
        v-bind="navAttributes(word, withBase)"
      >
        {{ word.text }}
      </a>
    </div>
  </header>
</template>

<style scoped>
.nav {
  position: fixed;
  top: calc(var(--edge) - var(--space-3));
  right: var(--edge);
  left: var(--edge);
  z-index: 20;
  display: flex;
  align-items: center;
  justify-content: space-between;
  height: var(--nav-height);
  color: var(--color-fg);
  font-family: var(--font-display);
  font-size: var(--text-sm);
  font-weight: 500;
  letter-spacing: 0.28em;
  line-height: 1;
  text-transform: uppercase;
  pointer-events: none;
}

/* Once the page scrolls, a strip of the page colour keeps scrolled text from running under the nav. */
.nav.isScrolled::before {
  content: "";
  position: fixed;
  top: 0;
  right: 0;
  left: 0;
  z-index: -1;
  height: calc(
    var(--edge) - var(--space-3) + var(--nav-height) + var(--space-2)
  );
  background: var(--color-base);
  pointer-events: none;
}

.name,
.links,
.menuButton,
.sheet {
  pointer-events: auto;
}

.name {
  color: var(--color-fg);
  font-weight: 600;
  letter-spacing: 0.32em;
}

.list {
  display: flex;
  align-items: center;
  gap: var(--space-3);
  margin: 0;
  padding: 0;
  list-style: none;
}

.item {
  display: inline-flex;
  align-items: center;
}

.item + .item::before {
  content: "·";
  margin-right: var(--space-3);
  color: var(--color-fg-3);
}

/* Every word is at full brightness. Hover grows an underline from the left, and the current
   section keeps it. */
.link {
  position: relative;
  display: inline-block;
  padding: var(--space-2) 0;
  color: var(--color-fg);
}

.link::after {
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

.link:hover::after,
.link:focus-visible::after,
.link.isCurrent::after {
  transform: scaleX(1);
}

.link:lang(zh) {
  letter-spacing: var(--tracking-zh-wide);
}

.language:lang(en) {
  font-family: var(--font-system);
  letter-spacing: var(--tracking-zh-wide);
}

.menuButton {
  display: none;
  min-height: var(--hit-size);
  padding: 0 0 0 var(--space-4);
  border: 0;
  background: none;
  color: var(--color-fg);
  font: inherit;
  letter-spacing: inherit;
  text-transform: inherit;
  cursor: pointer;
}

.sheet {
  position: absolute;
  top: 100%;
  right: 0;
  display: flex;
  flex-direction: column;
  gap: var(--space-4);
  padding: var(--space-5);
  border: var(--line);
  background: var(--color-base);
}

.sheetLink {
  color: var(--color-fg);
}

@media (max-width: 760px) {
  .links {
    display: none;
  }

  .menuButton {
    display: block;
  }
}
</style>
