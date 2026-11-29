# Visual style

The docs site and the subsite at risesim.com/origin are black, and light makes
the focus. In every frame one subject is the brightest thing on screen and
everything else falls off into black. They share one look with the owner's site,
https://www.beyond-infinity.top/: a near-black page, one off-white, greys made by
opacity, one rust accent that marks state, thin wide-tracked capitals, and
hairlines where other sites use boxes.

The owner settled that look with the reason "so that in every scene light creates
the focus, as in the Westworld titles". The base colour is not reopened.

## Tokens

Every colour, font, size, length and duration is a custom property on `:root` in
one file. A colour literal anywhere else is a bug. A derived colour is a
`color-mix()` of tokens. The names and values below are the owner's site's own,
and they are the contract with the rest of risesim.com, so a value changes on
every site or on none.

```css
:root {
  --color-base: #0a0b0c;                     /* the page, the fade of every video */
  --color-fg: #f2f2ef;                       /* titles, primary lines, readout values */
  --color-fg-2: rgba(242, 242, 239, 0.72);   /* body text, secondary lines */
  --color-fg-3: rgba(242, 242, 239, 0.48);   /* labels, captions, readout labels */
  --color-rule: rgba(242, 242, 239, 0.22);   /* hairlines */
  --color-accent: #e03e00;                   /* state only, see the accent table */

  --font-display: "Rajdhani", "Glow Sans SC", system-ui, sans-serif;
  --font-body: "IBM Plex Sans Variable", "IBM Plex Sans", "Noto Sans SC", system-ui, sans-serif;
  --font-mono: "IBM Plex Mono", ui-monospace, monospace;
  --font-system: system-ui, sans-serif;      /* Chinese words on an English page */

  --tracking-zh-wide: 0.16em;                /* where English tracks capitals at 0.28em to 0.32em */
  --tracking-zh: 0.06em;                     /* names, titles and labels in Chinese */

  --text-2xs: 0.625rem;
  --text-xs: 0.6875rem;
  --text-sm: 0.8125rem;
  --text-md: 1rem;
  --text-caption: 0.9375rem;
  --text-link: 0.8125rem;
  --text-label: 0.75rem;
  --text-figure: 1.0625rem;
  --text-brief: 1.125rem;
  --text-lg: 1.25rem;
  --text-xl: 1.5rem;
  --text-2xl: clamp(1.75rem, 3vw, 2.75rem);
  --text-3xl: clamp(2.5rem, 5.6vw, 6rem);

  --space-1: 4px;
  --space-2: 8px;
  --space-3: 12px;
  --space-4: 16px;
  --space-5: 24px;
  --space-6: 32px;
  --space-7: 48px;
  --space-8: 64px;
  --space-9: 96px;
  --space-10: 128px;
  --edge: clamp(20px, 4vw, 64px);            /* floating text's distance from the viewport edge */

  --line: 1px solid var(--color-rule);
  --nav-height: 44px;
  --bracket-arm: 14px;
  --hit-size: 44px;
  --dot-size: 6px;
  --dot-size-current: 10px;
  --pause-size: 28px;

  --motion-fast: 120ms;
  --motion-base: 240ms;
  --motion-slow: 480ms;
  --ease: cubic-bezier(0.2, 0, 0, 1);
}
```

The accent is `#e03e00` because it holds 4.56:1 on the base, just over the WCAG AA
4.5:1 for small text.

## Light makes the focus

| Rule | How |
| --- | --- |
| One subject, the brightest thing | A frame or a screen has one subject. Text over a video sits on a dark part of the frame. |
| Brightness falls off into black | Video edges fade to `--color-base` through `mask-image`. |
| The frame edges are near black | A 64 px square at each top corner has a mean under 24 of 255 on every screenshot, so the top nav stays readable. |
| Overlap brightens, colour does not | The chrome holds no coloured light and no colour grade; its only non-grey is the accent, one element per frame. |
| An engine render keeps its own colours | A render is the one exception to the palette, as the portrait is on the owner's site. It keeps the colours the engine produced, and the world around it stays white on black. |

## The accent has four meanings and no fifth

| Meaning | Where |
| --- | --- |
| In progress | A status readout for something not yet released. |
| Current position | The active pager dot, the marker on the current sidebar item, the current chapter of the subsite. |
| Keyboard focus | `outline: 2px solid var(--color-accent); outline-offset: 2px`. |
| A distinction | One note on one thing, such as a venue's `Spotlight`. |

The accent is a text colour only for a distinction, and never a fill under text.
Links are `--color-fg` with an underline. Hover grows the underline or brightens
the line, so the accent always marks state.

## Type

| Role | Face | Size | Weight | Tracking | Case, line height |
| --- | --- | --- | --- | --- | --- |
| Display (the product name on the subsite) | Rajdhani | `--text-3xl` | 300 | 0.12em | uppercase, 0.98 |
| Page title (H1) | Rajdhani | `--text-2xl` | 300 | 0.12em | uppercase, 1.05 |
| Section title (H2) | Rajdhani | `--text-xl` | 500 | 0.12em | uppercase, 1.2 |
| Subsection (H3) | Rajdhani | `--text-lg` | 500 | 0.06em | sentence case, 1.3 |
| Minor heading (H4) | IBM Plex Sans | `--text-md` | 600 | 0 | sentence case, 1.5 |
| Eyebrow, nav, pager, kicker | Rajdhani | `--text-sm` | 500 | 0.28em to 0.32em | uppercase |
| Link button (`DOCS ↗`, `GITHUB ↗`) | Rajdhani | `--text-link` | 600 | 0.22em | uppercase, 1 px `--color-fg-3` frame, `--hit-size` tall |
| Body and caption | IBM Plex Sans | `--text-md`, `--text-caption` on phones | 400 | 0 | sentence case, 1.65, at most 62ch, at most 34ch over a video, `--color-fg-2` |
| Readout | IBM Plex Mono | 12 px, 11 px on phones | 400, 500 for a live value | 0.06em | labels uppercase in `--color-fg-3`, values in `--color-fg`, tabular digits |
| Code | IBM Plex Mono | `--text-sm` | 400 | 0 | as written, never uppercase |

| Rule | Reason |
| --- | --- |
| Rajdhani is never under 11 px and never used for running text. | Its narrow caps stop being readable. |
| Body text is weight 400. Rajdhani 300 appears only at display and page title size. | Weight 300 vanishes on black at small sizes. |
| Code inside a heading keeps its case and face: `text-transform: none` on `h1 code` to `h4 code`. | `RS_WorldHandle` in capitals names a different thing. |
| Chinese display text uses Glow Sans SC, Chinese body text uses Noto Sans SC, and `:lang(zh)` swaps the English tracking for `--tracking-zh-wide` or `--tracking-zh`. | Chinese at 0.3em tracking falls apart into single characters. |
| An English string on a Chinese page that keeps English tracking carries `lang="en"`. | `:lang(zh)` then does not reach it. |
| The fonts are self-hosted: `@fontsource/rajdhani`, `@fontsource-variable/ibm-plex-sans`, `@fontsource/ibm-plex-mono`, `@fontsource/noto-sans-sc`, and Glow Sans SC with its OFL licence. | A font CDN adds a request and a third party on every load. |

## Chrome

The page is the content, and text floats over it at `--edge`. Nothing is boxed
except the frames named here.

| Element | Specification |
| --- | --- |
| Top nav | Floats at `--edge`, `--nav-height` tall, with no background and no border. The name on the left is Rajdhani 600 at 0.32em. The words on the right are Rajdhani 500 capitals at 0.28em, all at full brightness, joined by `·` in `--color-fg-3`. Hover and focus grow a 1 px underline from the left over `--motion-base`, and the current page keeps it. The bar folds into a menu button at the width where the words stop fitting. |
| Language button | `中文` on an English page in `--font-system`, `EN` on a Chinese page, leading to the same page in the other language. |
| Hairline | `--line`. Rows and sections are divided by hairlines and by space, never by fills. |
| Title frame | Two half-brackets around a title block, 1 px `--color-fg`, arms of `--bracket-arm`. |
| Figure box | One 1 px `--color-rule` box under a video, holding its caption on the left and its readouts on the right. |
| Readout | A mono label and value with a real source: a measurement or a fact from the page's data. There is no free-text value, so a decorative number is a bug. At most four lines on a desktop frame, two on a phone. |
| Pager | `← PREVIOUS · NAME` on the left, `NEXT · NAME →` on the right, dots of `--dot-size` between them, the current one `--dot-size-current` in the accent. |
| Pause button | A 1 px circle of `--pause-size`. Anything that moves for more than five seconds has one. |
| Decoding text | A label settles from random characters into its text, left to right, over 360 ms. It holds its final size while it scrambles, so nothing moves. A Chinese label scrambles with the other characters of its own text, so each glyph stays one em wide. |

## Motion

Only these move: a video, a readout's value, the pager, the menu sheet, the nav's
hover underline, and the load sequence. Every duration is a motion token with the
one easing.

The load sequence runs once per arrival. The eyebrow and the name decode over
480 ms, the body sentences fade in and rise 8 px over `--motion-slow`, and the
corner lines fade in over `--motion-base`. Nothing else has an entrance animation.

Under `prefers-reduced-motion: reduce` there is no load sequence, no autoplay and
no scrolling wall: everything shows at once, each video as its poster, and the
pager still steps.

## The docs site

The docs site is VitePress under `docs/`, with no `guide` level in the path. It
imports `vitepress/theme-without-fonts`, because the default theme bundles Inter,
and sets `appearance: "force-dark"`, because the owner's site has one theme. The
site's path comes from a `base` setting, so every internal link and asset goes
through `base`; an address written from the root breaks under `/origin/`.

| VitePress variable | Value |
| --- | --- |
| `--vp-c-bg`, `--vp-c-bg-alt`, `--vp-c-bg-elv` | `var(--color-base)` |
| `--vp-c-bg-soft`, `--vp-code-block-bg` | `color-mix(in srgb, var(--color-fg) 5%, var(--color-base))` |
| `--vp-c-text-1` | `var(--color-fg)` |
| `--vp-c-text-2` | `var(--color-fg-2)` |
| `--vp-c-text-3` | `var(--color-fg-3)` |
| `--vp-c-divider`, `--vp-c-border`, `--vp-c-gutter` | `var(--color-rule)` |
| `--vp-c-brand-1`, `--vp-c-brand-2`, `--vp-c-brand-3` | `var(--color-fg)` |
| `--vp-font-family-base` | `var(--font-body)` |
| `--vp-font-family-mono` | `var(--font-mono)` |

| Element | Rule | Reason |
| --- | --- | --- |
| Heading | The type table's roles. The source stays in sentence case, and CSS draws the capitals. | Search and screen readers read the source. |
| Sidebar and outline | Body face in `--color-fg-2`. The current item is `--color-fg` with a 1 px accent marker on its left. | The accent means current position. |
| Link in prose | `--color-fg` with a 1 px underline. | The accent marks state, and a coloured link adds a second meaning. |
| Code | Greyscale highlighting: keywords in `--color-fg`, the rest in `--color-fg-2`, comments in `--color-fg-3`. A 1 px `--color-rule` frame, square corners. | The only non-grey is the accent, and the reader's eye stays on the render. |
| Table | Hairline rows, no fill and no stripes, headers in the eyebrow role at 0.12em. | Fills read as cards. |
| Alert | A 1 px `--color-rule` line on the left, no fill and no colour, its title in the eyebrow role. | A coloured box is the loudest thing on a black page. |
| Corners and shadows | Every `border-radius` and `box-shadow` of the default theme is overridden to none, circles excepted. | The default theme's rounded cards are the first thing that breaks the look. |

## The subsite: a wall of worlds

This section is a proposal until the owner approves it. The whole of risesim.com
is built in the `rise-public-image` repository and served by one Cloudflare Worker;
this repository supplies only what sits under `/origin`, so the top nav and the
site-wide tokens are shared with it.

The reader has seen a paper or the RISE site and decides in one screen whether this
engine is real. The worlds on screen make that case, so the text stays short and
every number on the page is measured.

| Part | What it is |
| --- | --- |
| First screen | A full-screen wall of 16:9 video tiles in columns, three on a desktop and one on a phone. The columns scroll slowly and steadily, alternate columns in opposite directions. The tiles play in greyscale at low brightness and fade to `--color-base` at the frame's edges and behind the text. |
| The lit tile | One tile at a time returns to its own colours and full brightness, and a readout names it. The light moves across the wall, so one subject is always the brightest thing on screen. A tile under the pointer takes the light. |
| Text on the first screen | At the left, at `--edge`: an eyebrow, the name at display size, two lines of body, then `DOCS ↗` and `GITHUB ↗`. It is the same block as the home of the owner's site. |
| Chapters below | One full-screen video per thing the engine does, at its own colours, as the brightest thing on screen. Each has a title in half-brackets, one or two sentences, and a figure box with its readouts. At most seven chapters. |
| Pager | A column of dots marks the current chapter in the accent. A pause button stops the wall and the chapters. |

| Rule | Reason |
| --- | --- |
| Every clip is engine output, and its script is named on its docs page. Crop, scale and encode are the only edits. | The page's claim is that the engine produced this. |
| Greyscale comes from CSS `filter: grayscale(1)`, never from the file. | The lit tile and the chapters show the same file at its own colours. |
| A readout states what was measured: the voxel count, the GPU, and the frame time. A clip rendered offline shows its time per frame, and `REALTIME` appears only where it was measured. | A pre-rendered clip passed off as live is the one thing that sinks the page. |
| Visible text never says act, scene, beat, film, demo or take. | It is a record of what the engine does, and the owner's site has the same rule: "这又不是表演". |
| A video has no audio track and carries `muted`, `loop`, `playsinline` and a `poster`. | Autoplay needs `muted`, and a phone needs `playsinline`. |

| Budget | Limit | Reason |
| --- | --- | --- |
| Videos decoding at once | 6 on a desktop, 2 on a phone; the rest show their poster, and `IntersectionObserver` pauses a video off screen | Each one costs a hardware decoder. |
| Wall tile | 640 px wide, at most 8 s, at most 2 MB | A wall of larger tiles stalls before the reader has seen one. |
| Chapter video | 1920 px wide, at most 20 s, at most 15 MB, `preload="none"` until it nears the screen | The first screen loads none of them. |
| Any one file | Under the Worker's static asset limit of 25 MiB | A larger file fails the deploy. |
| Formats | AV1 first and H.264 as the fallback, a WebP poster for each | Every phone can play H.264. |
| Slow connection or `Save-Data` | Posters only | The page still reads correctly with no video. |

## Banned

| Banned | Check, run over the theme and the subsite's source |
| --- | --- |
| Any CSS gradient except a `mask-image` fade | `grep -rnE 'linear-gradient\|conic-gradient\|radial-gradient' $S`, and each hit is a `mask-image` |
| CSS shadow, glow, blur | `grep -rnE 'box-shadow\|text-shadow\|drop-shadow\|backdrop-filter\|blur\(' $S`, and each hit sets it to none |
| Colour literal outside the tokens | `grep -rnE '#[0-9a-fA-F]{3,8}\b\|rgba?\(' $S`, and every hit is in the tokens file |
| Rounded corners | `border-radius` only on circles: dots, the pause button |
| Cards, plates, frames other than the two named | review item |
| Icon libraries and emoji | no icon package in `package.json`; at most eight local 1 px-stroke SVG glyphs |
| Parallax, cursor followers, noise overlays, CSS particles | review item |
| Inter and Inter Tight | `grep -rnE 'Inter( Tight)?\b' $S docs/package.json` |
| A colour grade or a filter on a chapter video | review item; the wall's greyscale is the one filter |

## Checks

- The page reads correctly at 1920, 1440 and 390 px wide, with no sideways scroll.
- The corner check passes on every screenshot.
- Body text and labels hold WCAG AA contrast on `--color-base`, over a video too.
- With reduced motion on, nothing moves and every video shows its poster.
- With the network throttled to slow 4G, the first screen's text appears before any video starts.
- The page holds no more than the two named frames, and the accent keeps to its four meanings.
