<script setup lang="ts">
import DefaultTheme from "vitepress/theme-without-fonts";
import DocsNav from "./DocsNav.vue";
import MediaLightbox from "./MediaLightbox.vue";

const { Layout } = DefaultTheme;
</script>

<template>
  <Layout>
    <template #nav-bar-content-before>
      <DocsNav />
    </template>
    <template #nav-screen-content-before>
      <DocsNav is-screen />
    </template>
    <template #layout-bottom>
      <MediaLightbox />
    </template>
  </Layout>
</template>
