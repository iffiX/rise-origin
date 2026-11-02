import { readFileSync } from "node:fs";
import { join } from "node:path";
import { imageSize } from "image-size";
import type MarkdownIt from "markdown-it";

const VIDEO_PATTERN = /\.(mp4|webm)$/;

function escapeAttribute(value: string): string {
  return value
    .replace(/&/g, "&amp;")
    .replace(/"/g, "&quot;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;");
}

/** A public image's size, so a row keeps its shape while it loads. */
function readSize(publicDir: string, src: string) {
  try {
    return imageSize(readFileSync(join(publicDir, src)));
  } catch {
    return null;
  }
}

/**
 * Image lines with no blank line between them become one row of figures. An
 * image's title becomes its numbered caption, and an image whose file is a
 * video becomes a muted looping video.
 *
 * @param md The Markdown renderer.
 * @param publicDir The docs `public` folder.
 */
export function mediaPlugin(md: MarkdownIt, publicDir: string): void {
  md.core.ruler.after("inline", "media_rows", (state) => {
    state.tokens.forEach((token, index) => {
      if (token.type !== "inline" || !token.children?.length) return;
      const isOnlyMedia = token.children.every(
        (child) =>
          child.type === "image" ||
          child.type === "softbreak" ||
          (child.type === "text" && child.content.trim() === ""),
      );
      const isInCell = state.tokens[index - 1]?.type !== "paragraph_open";
      if (!isOnlyMedia || isInCell) return;
      const open = state.tokens[index - 1];
      const close = state.tokens[index + 1];
      open.tag = "div";
      open.attrSet("class", "media-row");
      close.tag = "div";
      token.children = token.children.filter((c) => c.type === "image");
      for (const child of token.children) child.meta = { isFigure: true };
    });
    return false;
  });

  const renderImage = md.renderer.rules.image;
  md.renderer.rules.image = (tokens, index, options, env, self) => {
    const token = tokens[index];
    const src = token.attrGet("src") ?? "";
    const alt = token.content;
    const title = token.attrGet("title");
    token.attrs = (token.attrs ?? []).filter(([name]) => name !== "title");
    const size = readSize(publicDir, src);
    if (size) {
      token.attrSet("width", String(size.width));
      token.attrSet("height", String(size.height));
    }
    if (!token.meta?.isFigure) {
      return renderImage
        ? renderImage(tokens, index, options, env, self)
        : self.renderToken(tokens, index, options);
    }
    const body = VIDEO_PATTERN.test(src)
      ? `<MediaVideo src="${escapeAttribute(src)}" poster="${escapeAttribute(
          src.replace(VIDEO_PATTERN, ".webp"),
        )}" alt="${escapeAttribute(alt)}" />`
      : renderImage
        ? renderImage(tokens, index, options, env, self)
        : self.renderToken(tokens, index, options);
    const ratio = size ? size.width / size.height : 16 / 9;
    const caption = title
      ? `<figcaption>${md.utils.escapeHtml(title)}</figcaption>`
      : "";
    return `<figure class="media-figure" style="--media-ratio: ${ratio.toFixed(3)}">${body}${caption}</figure>`;
  };
}
