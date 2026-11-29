# Page layout

Page layout is how a finished docs page looks on screen: where each picture and
video sits, how large it is, and how the reader moves through it. The reader
alternates between code and a world on screen, so the layout decides this for
them; a writer never sizes a picture by hand. What a page holds is in `outline.md`,
and the colours and type are in `visual.md`.

## Pictures and videos

| Rule | Reason |
| --- | --- |
| A step whose result is a world on screen has a picture or a video, placed right after the step's text. | The reader matches the page against the screen, and a step with no picture is where they stop. |
| A terminal is text and code is text, never a picture. | A reader copies a command, and a picture of text cannot be copied or searched. |
| A render comes from a script a reader can run, and the caption names it, such as `examples/basic/boxes.py`. | A picture nobody can reproduce is a claim nobody can check. |
| A render is cropped, scaled and encoded, and nothing else: no colour grade, no paint-over, no sped-up clip without saying so. | The page's claim is that the engine produced this. |
| A sensor picture stays where the body puts the sensor, with its aperture and tint. | The picture documents what the sensor sees, and a prettier view documents something else. |
| Every render is 16:9 at 1920 by 1080. Every viewer screenshot is taken at the same window size and density, 1280 by 800 at 2x. | The same thing keeps the same size on every page. |
| A section's first viewer picture shows the whole window. Later pictures in that section are cropped to the area being used. | The whole window tells the reader where they are, and a crop lets them read the words. |
| One picture marks one control, in one 1 px `--color-accent` box. | A second box leaves the reader guessing which to use first. |
| No picture or log holds a real key, token, password, public address or home directory path. | Pictures are published. |
| Words the reader needs are in the text as well as the picture; a picture's description says what it shows. | A picture does not load everywhere, and search and screen readers read the text. |
| A video on a docs page is at most 20 s and 15 MB, muted, looped, with a poster, and it starts when it nears the screen. | A docs page is read, and it is often read over a slow connection. |

## The arrangements

Pictures in a row share one height, and each one's width follows its own shape. A
page uses only these arrangements.

| The step shows | Arrangement | Why |
| --- | --- | --- |
| One world or one whole viewer window | The full content width | The reader needs to see the whole frame. |
| One motion | One video at the full content width | A sequence of stills cannot show a joint flexing or water settling. |
| Two settings compared | Two pictures side by side, a caption under each naming the value | The reader sees the action and its result without scrolling. |
| Several moments of one run | At most four in a row, a caption under each giving the time | The reader follows one motion on paper. |
| Several values of one setting | A table, one value per row: a small picture, the value, what changes | The reader compares values in one view. |
| Many runnable examples | A grid of 16:9 pictures, three in a row, each with the example's name and its script | The reader picks one by eye. |

A row holds at most two full pictures or four stills. A row's pictures belong to
one logical sequence; unrelated pictures never share a row just to save space.

On a screen narrower than 640 px, a row stacks one picture per line, stills go two
per line, and the text comes before its picture.

## Writing them in Markdown

A writer writes standard Markdown, and the site's build does the rest.

```md
1. Set the voxel size to 1 cm and run the script.

   ![Sixteen boxes settling into a pile, half rigid and half soft](/media/boxes_settle.webp "voxel_size = 0.01")
   ![The same pile at twice the voxel size, with coarser edges](/media/boxes_coarse.webp "voxel_size = 0.02")
```

| Written | Becomes |
| --- | --- |
| Image lines with no blank line between them | One row |
| The image's title, in quotes | The numbered caption under it |
| An image inside a table cell | A small picture, 220 px wide, that still opens larger |
| An image whose file is a video | A muted looping video with a poster |
| Text between square brackets | The description for search and screen readers, shown when the picture is enlarged |

The build reads each picture's size, so a row keeps its shape while pictures load
and the page does not jump. Pictures below the first screen load when the reader
reaches them.

## Enlarging

Every picture opens larger on a click. In the enlarged view the arrow keys and a
swipe move through all the page's pictures in order, a pinch zooms on a phone, and
the description shows below. Escape, the close button or a click outside closes it.

## The facts strip

A page about one feature shows one small row right after its opening line, in the
readout style of `visual.md`: the supported backends and the rise-origin version
that first has the feature. A backend it lacks stays in the row, struck through and
grey, so the reader sees the absence at once.

```md
<Facts backends="cuda12,cuda13" since="0.5.0" />
```

A choice inside a page states the same facts in columns of its own table.

## Steps

A numbered list renders as a rail: a numbered circle per step and a line joining
them, so a picture never hides which step it belongs to. A command and its output
count as one numbered step. Steps that one row of pictures can show together count
as one numbered step when they are one action on one window.

## The rest of the page

| Item | Rule | Reason |
| --- | --- | --- |
| Line length | Text is at most 720 px wide, while pictures and videos can use the whole content width. | Long lines are hard to follow, and renders need the room. |
| Right-hand outline | A page with headings shows it beside content up to 800 px wide. | The reader of a long page needs to see where they are. |
| Commands | A code block with a copy button, and output in its own `text` block. | A reader copies a command. |
| A difference between backends | Tabs for `cuda12` and `cuda13` when a step differs. A one-sentence difference stays in the sentence. | A reader on one GPU never reads the other. |
| Something most readers skip | Folded under a title that says what is inside. | The main path stays short, and the detail stays one click away. |
| A table | Used for options, comparisons and states, never to hold steps. | A step in a table cell has no room for its code. |
| Long code | A block of more than 30 lines is cut to the part being explained, with a link to the whole file under `examples/`. | The reader follows the part the step is about. |
| Theme | The site has one dark theme, as `visual.md` sets. | The owner's site has one, and a render reads best on black. |
| Moving on | Each page has previous and next links at its foot, in sidebar order. | The reader of a sequence never has to go back to the sidebar. |

## Checks

- Each step whose result is a world on screen has a picture or video, or a placeholder listed in the page's notes.
- Each render's caption or page names the script it came from.
- No row breaks the limits here.
- The page reads correctly at 1920, 1440 and 390 px wide, with no sideways scroll.
- Every picture opens larger, and the arrow keys walk the page's pictures in order.
