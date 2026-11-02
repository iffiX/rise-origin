import { fileURLToPath } from "node:url";
import { createCssVariablesTheme } from "shiki";
import { defineConfig } from "vitepress";
import { mediaPlugin } from "./media_plugin.ts";
import { GITHUB_URL, sidebarEn, sidebarZh } from "./navigation.ts";

const basePath = process.env.RISE_ORIGIN_DOCS_BASE || "/origin/";
const base = `${basePath.replace(/\/$/, "")}/`;
const publicDir = fileURLToPath(new URL("../public", import.meta.url));

if (!base.startsWith("/") || /[?#\s]/.test(base)) {
  throw new Error(
    "RISE_ORIGIN_DOCS_BASE must be an absolute URL path, e.g. /origin/.",
  );
}

/** Chinese needs a word segmenter; the default tokenizer splits on spaces. */
function segmentChinese(text: string): string[] {
  const segmenter = new Intl.Segmenter("zh-CN", { granularity: "word" });
  return Array.from(segmenter.segment(text))
    .filter((segment) => segment.isWordLike)
    .map((segment) => segment.segment);
}

export default defineConfig({
  lang: "en-US",
  title: "rise-origin",
  description:
    "rise-origin: a GPU multiphysics engine for soft bodies, rigid bodies and fluids.",
  base,
  appearance: "force-dark",
  cleanUrls: true,
  lastUpdated: false,
  srcExclude: ["README.md"],
  sitemap: { hostname: `https://risesim.com${base}` },
  markdown: {
    theme: createCssVariablesTheme({
      name: "rise-mono",
      variablePrefix: "--shiki-",
      fontStyle: false,
    }),
    config: (md) => mediaPlugin(md, publicDir),
  },
  head: [
    ["meta", { name: "theme-color", content: "#0a0b0c" }],
    [
      "link",
      { rel: "icon", type: "image/svg+xml", href: `${base}favicon.svg` },
    ],
    ["link", { rel: "author", href: "https://www.beyond-infinity.top/" }],
    ["meta", { name: "author", content: "Muhan Li (iffiX)" }],
  ],
  locales: {
    root: {
      label: "English",
      lang: "en-US",
      themeConfig: {
        sidebar: sidebarEn,
        outline: { level: [2, 3], label: "On this page" },
        docFooter: { prev: "Previous", next: "Next" },
        editLink: {
          pattern: `${GITHUB_URL}/edit/main/docs/:path`,
          text: "Edit this page on GitHub",
        },
      },
    },
    "zh-CN": {
      label: "简体中文",
      lang: "zh-CN",
      link: "/zh-CN/",
      title: "rise-origin",
      description: "rise-origin：支持软体、刚体和流体的 GPU 多物理场引擎。",
      themeConfig: {
        sidebar: sidebarZh,
        outline: { level: [2, 3], label: "本页目录" },
        docFooter: { prev: "上一页", next: "下一页" },
        sidebarMenuLabel: "章节目录",
        returnToTopLabel: "返回顶部",
        skipToContentLabel: "跳到正文",
        langMenuLabel: "切换语言",
        notFound: {
          code: "404",
          title: "找不到这个页面",
          quote: "可以从首页开始，或者搜索需要的内容。",
          linkLabel: "返回首页",
          linkText: "返回首页",
        },
        editLink: {
          pattern: `${GITHUB_URL}/edit/main/docs/:path`,
          text: "在 GitHub 上编辑此页",
        },
      },
    },
  },
  themeConfig: {
    siteTitle: "rise-origin",
    search: {
      provider: "local",
      options: {
        miniSearch: {
          options: { tokenize: segmentChinese },
        },
        locales: {
          "zh-CN": {
            translations: {
              button: { buttonText: "搜索文档", buttonAriaLabel: "搜索文档" },
              modal: {
                displayDetails: "显示详细内容",
                resetButtonTitle: "清空搜索",
                backButtonTitle: "关闭搜索",
                noResultsText: "没有找到相关文档",
                footer: {
                  selectText: "选择",
                  navigateText: "切换",
                  closeText: "关闭",
                },
              },
            },
          },
        },
      },
    },
  },
});
