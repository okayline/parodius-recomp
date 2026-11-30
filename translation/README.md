# English translation

kura translates; this folder is the source for it. Nothing here is wired into
the game yet. That comes once the port boots (see "Later" below).

## Where to edit: the Google Sheet

kura edits the **"Parodius translation" Google Sheet** (tab `script`):
https://docs.google.com/spreadsheets/d/1X5RY5JroV1LUiT2Ch5QvqPYiOe26MW3QsUkM55u293w/edit

`script.tsv` here is the repo copy. To update it, ask Claude to "sync the
translation": it reads the sheet and runs `tools/sheet_to_tsv.py`. New lines
Claude finds in the game go into the sheet first, then get synced. Don't edit
`script.tsv` by hand while the sheet is the working copy, or the next sync
overwrites it.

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
| `max` | Room on screen, filled in by Claude once the line is found in the ROM, e.g. `16x2` = 16 characters per line, 2 lines. The game draws text from a fixed-size box of tiles, so a translation longer than that won't fit unless the code is changed. Empty = not known yet. |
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
