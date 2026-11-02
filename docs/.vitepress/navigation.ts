import type { DefaultTheme } from "vitepress";

/**
 * The sidebar, one set per locale.
 *
 * The two locales hold the same pages in the same order; only the labels and
 * the `/zh-CN/` prefix differ. A page added to one is added to the other.
 */

export const GITHUB_URL = "https://github.com/iffiX/rise-origin";

export const sidebarEn: DefaultTheme.SidebarItem[] = [
  {
    text: "Overview",
    items: [
      { text: "What rise-origin is", link: "/overview" },
      { text: "Quick start", link: "/quick-start" },
    ],
  },
  {
    text: "Examples",
    items: [{ text: "All examples", link: "/examples/" }],
  },
];

export const sidebarZh: DefaultTheme.SidebarItem[] = [
  {
    text: "概览",
    items: [
      { text: "rise-origin 是什么", link: "/zh-CN/overview" },
      { text: "快速上手", link: "/zh-CN/quick-start" },
    ],
  },
  {
    text: "例子",
    items: [{ text: "全部例子", link: "/zh-CN/examples/" }],
  },
];
