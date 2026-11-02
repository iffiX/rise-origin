<script setup lang="ts">
import { computed } from "vue";
import { useData } from "vitepress";

const props = defineProps<{
  backends?: string;
  since?: string;
  status?: string;
}>();

const ALL_BACKENDS = ["cuda12", "cuda13", "cpu"];
const { lang } = useData();

const isChinese = computed(() => lang.value === "zh-CN");
const supported = computed(() =>
  (props.backends ?? "").split(",").map((name) => name.trim()),
);
</script>

<template>
  <dl class="facts">
    <div v-if="backends" class="item">
      <dt>{{ isChinese ? "后端" : "Backends" }}</dt>
      <dd>
        <span
          v-for="name in ALL_BACKENDS"
          :key="name"
          class="backend"
          :class="{ isMissing: !supported.includes(name) }"
        >
          {{ name }}
        </span>
      </dd>
    </div>
    <div v-if="since" class="item">
      <dt>{{ isChinese ? "起始版本" : "Since" }}</dt>
      <dd>{{ since }}</dd>
    </div>
    <div v-if="status" class="item">
      <dt>{{ isChinese ? "状态" : "Status" }}</dt>
      <dd class="status">{{ status }}</dd>
    </div>
  </dl>
</template>

<style scoped>
.facts {
  display: flex;
  flex-wrap: wrap;
  gap: var(--space-1) var(--space-5);
  margin: var(--space-4) 0 var(--space-5);
  font-family: var(--font-mono);
  font-size: var(--text-label);
  letter-spacing: 0.06em;
  line-height: 1.9;
}

.item {
  display: flex;
  gap: var(--space-2);
}

dt {
  color: var(--color-fg-3);
  text-transform: uppercase;
}

dd {
  display: flex;
  gap: var(--space-2);
  margin: 0;
  color: var(--color-fg);
}

.backend.isMissing {
  color: var(--color-fg-3);
  text-decoration: line-through;
}

.status {
  color: var(--color-accent);
}
</style>
