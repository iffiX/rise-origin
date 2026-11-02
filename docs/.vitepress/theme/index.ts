import DefaultTheme from "vitepress/theme-without-fonts";
import type { Theme } from "vitepress";
import "./fonts.css";
import "./tokens.css";
import "./origin_tokens.css";
import "./site.css";
import Facts from "./components/Facts.vue";
import HomePage from "./components/HomePage.vue";
import MediaVideo from "./components/MediaVideo.vue";
import SiteLayout from "./components/SiteLayout.vue";

export default {
  extends: DefaultTheme,
  Layout: SiteLayout,
  enhanceApp({ app }) {
    app.component("Facts", Facts);
    app.component("HomePage", HomePage);
    app.component("MediaVideo", MediaVideo);
  },
} satisfies Theme;
