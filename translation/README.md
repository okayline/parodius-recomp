# English translation

kura translates; this folder is the source for it. Nothing here is wired into
the game yet. That comes once the port boots (see "Later" below).

## script.tsv

One line per piece of text, tab-separated, so it opens cleanly in a
spreadsheet (Google Sheets, LibreOffice: open, choose "tab" as the separator)
and diffs well in git.

| Column | What goes in it |
|---|---|
| `id` | A short unique name, e.g. `menu.start`, `stage1.intro.01`. Never reuse or renumber one: code will point at these. |
| `scene` | Where it shows up: title, options menu, character select, stage 1, ending… |
| `kind` | `menu` (menu/UI text), `comment` (the on-screen announcer text during play), `voice` (a spoken line; text here is a transcript, the audio itself is a separate, later job), `story`, `credits`, `other`. |
| `japanese` | The text exactly as the game shows it, line breaks written as `\n`. |
| `english` | The translation. Leave empty until done. |
| `max` | The space it has, if known (characters per line × lines). Left empty for now; filled in once the text is found in the ROM. |
| `notes` | Puns, references, who is speaking, "keep the joke", questions. |
| `status` | `todo`, `draft`, `done`, or `check` (needs a second look in game). |

Tips:
- Type the Japanese from the real game (playing it or a recording), not from memory, so the line can later be matched to the bytes in the ROM.
- Screenshots of a scene are welcome in `translation/screens/` (small PNGs; no ROM data).
- Parodius is full of parody and puns; a note on what the joke is helps more than a literal translation.

## Later: how it gets into the game

snesrecomp's runtime localization (`snesrecomp/docs/RUNTIME_LOCALIZATION.md`)
swaps translated bytes in memory while the game runs; the ROM file is never
changed. Steps, once the port boots:

1. Find each line in the ROM: its encoding, its font tiles, where it sits.
2. Decide per surface: byte text, tilemap, or text drawn as graphics (logos, big menu words).
3. Fit the English into the space (or move text where needed), add an English font if the game only has kana/kanji glyphs.
4. A script turns `script.tsv` into the runtime table; English becomes a launcher option next to the original Japanese.
