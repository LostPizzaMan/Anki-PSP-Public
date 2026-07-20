# Anki PSP

A spaced-repetition flashcard app (Anki-style, SM-2 algorithm) for the Sony PSP,
written in C against the open-source [PSPSDK](https://github.com/pspdev/pspdev).

## Features

- SM-2 scheduling with Anki's four answer grades (Again / Hard / Good / Easy),
  ease factor per card, and predicted next intervals shown on the grade buttons.
- Plain-text decks, one card per line, `front|back` (or TAB-separated).
  `#` lines are comments. Drop `.txt` files in `decks/` next to the EBOOT.
- UTF-8 with Japanese support. Card text renders with an embedded GNU Unifont
  (Japanese variant) covering Latin (incl. accents), Greek, kana, and all CJK
  Unified Ideographs, with CJK-aware line wrapping. Unsupported characters
  show as an empty box.
- Progress persistence. Scheduling state is saved to a `.srs` sidecar file
  after every answer. Cards are identified by a hash of their front text, so you
  can edit or reorder a deck without losing progress on untouched cards.
- Sessions of all due cards plus up to 20 new cards. "Again" cards come back
  around until you pass them.
- Due and new card counts shown per deck in the deck list, refreshed after
  every session.
- Clock-change warning. Each save records the day it was written; if the PSP
  clock is ever earlier than your last study day (e.g. it reset after the
  battery died), the deck list shows a warning so you know the schedule is off
  until the date/time is fixed.

## Controls

| Button | Action |
|---|---|
| D-pad Up/Down | Choose deck |
| Cross (X) | Open deck / show answer / grade **Good** |
| Square | Grade **Again** |
| Triangle | Grade **Hard** |
| Circle | Grade **Easy** |
| Select | Back to deck list |
| Home | Quit |

## Building

Requires the PSPSDK toolchain. Easiest way is the official Docker image:

```sh
docker run --rm -v "$(pwd):/src" -w /src pspdev/pspdev:latest make
```

(on Windows PowerShell: `docker run --rm -v "${PWD}:/src" -w /src pspdev/pspdev:latest make`)

This produces `EBOOT.PBP`.

## Installing

### Real PSP (needs custom firmware)

Copy to your memory stick:

```
ms0:/PSP/GAME/AnkiPSP/EBOOT.PBP
ms0:/PSP/GAME/AnkiPSP/decks/*.txt
```

### PPSSPP emulator

Put `EBOOT.PBP` and the `decks/` folder in the same directory and open the
EBOOT in [PPSSPP](https://www.ppsspp.org/). Progress `.srs` files are written
next to the deck files.

## Deck format

```
# comment
front of card|back of card
question<TAB>answer
```

Deck files must be UTF-8 (with or without BOM). Card text can freely mix
Japanese and Latin scripts. Keep deck *filenames* ASCII, since the menu uses a
small ASCII-only font for them.

## Fonts

- UI chrome: [font8x8](https://github.com/dhepper/font8x8) (public domain).
- Card text: [GNU Unifont](https://unifoundry.com/unifont/) `unifont_jp`
  (dual-licensed SIL OFL 1.1 / GPLv2+ with font embedding exception).
  `src/unifont_data.c` is a bitmap dump of the glyph ranges the app uses,
  converted from `unifont_jp-17.0.05.bdf`.

## Scheduling details

Anki-style: new cards drill through learning steps (1 min, then 10 min) inside
the session before graduating to day-based SM-2 review intervals.

- Learning (new cards): Again restarts the steps, Hard repeats the
  current step, Good advances (graduating to 1 day after the last step),
  Easy graduates immediately at 4 days. Learning cards cycle back within
  the same session and may be shown up to an hour early.
- Review: Hard = interval x 1.2 (ease -0.15), Good = interval x ease,
  Easy = interval x ease x 1.3 (ease +0.15); intervals always grow by at
  least one day. Again is a lapse: ease -0.20, interval halved, and the
  card passes through a 10-minute relearning step before returning to
  review. Ease never drops below 1.3.
