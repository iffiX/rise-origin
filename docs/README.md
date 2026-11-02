# Maintaining the documentation site

`docs/` is a standalone VitePress project that builds to static files. It is served under `/origin/` on risesim.com, and this page is excluded from the build through `srcExclude` in `.vitepress/config.mts`.

The writing rules, the page outline and the visual style are in `skills/doc-author`.

## Build and preview

Every command runs in `docs/`, with Node 24 from `.nvmrc`:

```bash
npm ci
npm run media
npm run dev
```

`dev` serves the site on `http://127.0.0.1:5173/origin/`. `RISE_ORIGIN_DOCS_BASE` changes the base path, which is `/origin/` by default.

```bash
npm run check
npm run build
npm run preview
```

`check` runs Prettier, ESLint and the type check. `build` writes `.vitepress/dist/`, and `preview` serves that folder.

## Media

`.vitepress/clips.json` lists every clip the first page shows. `npm run media` reads each clip's source video and writes a 640 px copy to `public/media/wall/` and a 1920 px copy to `public/media/chapters/`, each with a WebP poster. Crop, scale and encode are the only edits.

- `public/media/` is git-ignored, and `npm run build` fails without it, because a Markdown page refers to an image there.
- `RISE_MEDIA_ROOT` is the folder that holds the source repositories. It is the parent of this repository by default.
- A clip's output is skipped when it is newer than its source. Delete the output to encode it again.
- `npm run media` prints a line when a file passes its budget: 2 MB for a wall tile, 15 MB for a chapter video.

## Hosting

One Cloudflare Worker serves all of risesim.com. It is built and deployed from the `rise-public-image` repository, which copies `.vitepress/dist` to `/origin/`.

| Rule | Reason |
| --- | --- |
| Every video sits under `public/media/`. | Worker static files ignore Range requests, and iPhone Safari needs them. A Worker function adds Range support on `/origin/media/*` alone. |
| One file is at most 25 MiB. | That is the Worker's limit for a static file. |
| `.vitepress/theme/tokens.css` is shared, and the home page's build fails when its copy differs. Tell the owner of `rise-public-image` before changing a value. | The two sites have to read as one. Values only `/origin` uses belong in `origin_tokens.css`. |
| The top nav holds only this site's own words, as `content/site_nav.ts` sets, and the brand links to `/origin/`. | This site reads as its own VitePress site, and the rest of risesim.com has its own nav. |
