/** The top nav of this site, shared by its first page and its doc pages. */
export interface NavWord {
  text: string;
  href: string;
  isWeb?: boolean;
  section?: "docs" | "examples";
}

export interface SiteNav {
  brand: NavWord;
  words: readonly NavWord[];
  language: NavWord;
  menuLabel: string;
}

const GITHUB_URL = "https://github.com/iffiX/rise-origin";

export const SITE_NAV_EN: SiteNav = {
  brand: { text: "rise-origin", href: "/" },
  words: [
    { text: "Docs", href: "/overview", section: "docs" },
    { text: "Examples", href: "/examples/", section: "examples" },
    { text: "GitHub", href: GITHUB_URL, isWeb: true },
  ],
  language: { text: "中文", href: "/zh-CN/" },
  menuLabel: "Menu",
};

export const SITE_NAV_ZH: SiteNav = {
  brand: { text: "rise-origin", href: "/zh-CN/" },
  words: [
    { text: "文档", href: "/zh-CN/overview", section: "docs" },
    { text: "例子", href: "/zh-CN/examples/", section: "examples" },
    { text: "GitHub", href: GITHUB_URL, isWeb: true },
  ],
  language: { text: "EN", href: "/" },
  menuLabel: "菜单",
};

/** A word's link attributes. */
export function navAttributes(
  word: NavWord,
  withBase: (path: string) => string,
): { href: string; target?: string; rel?: string } {
  if (word.isWeb) {
    return { href: word.href, target: "_blank", rel: "noreferrer" };
  }
  return { href: withBase(word.href) };
}
