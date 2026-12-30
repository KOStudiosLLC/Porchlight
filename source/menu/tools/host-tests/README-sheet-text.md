# Sheet text checks

`python3 tools/host-tests/sheet_text_test.py` compiles the real `FontGraphic`,
`TextEntry`, shared sheet fitter and source-extracted prompt/preference/error
builders under ASan/UBSan. It reads all 279 default keys resolved through all
34 shipped catalogs, including English fallbacks, with the runtime `getString`
escape conversion. Translation data is loaded at runtime, not generated as
thousands of C++ constructors.

The installed `Default/small.nftr` and `Default/large.nftr` are common to all
locales; the compact face is `ds.nftr`. The fitter checks glyph coverage before
changing faces and uses the existing system face for extended Cyrillic missing
from those NFTRs. Normal NFTR sizes may fall to 6/8; system text keeps its native
size. No translation is rewritten or allowlisted by this guard.

The matrix includes the catalog superset plus actual warning/error anchors,
paired per-game labels and values in 14-pixel rows with cursor/footer neighbors,
remapping, default-directory dialogs, SELECT menu variants, cheat dialogs,
composed file-operation refusals/recovery messages, preferences, Recent removal,
and order-notice storage/capsule bounds. File prompts keep 255-character names
through complete-line pages; concatenating every page must preserve all text.
Preferences replay all four source-defined row combinations and every reset-order sort phrase.
The two filename detail lines use the real scrolling window and a script-safe
compact measurement. The catalog-body sweep is a coverage backstop, not a replay
of every conditional screen. HBL/Saturn stationary geometry and arbitrary user
font overrides are outside this sliding-sheet matrix.

The independent oracle compares full text before/after fitting, checks required
glyphs, per-line advances, actual ink against row/panel/art boxes, and overlap.
It rejects a deliberately too-long message, overlapping/outside runs, and a
static text layer on a moving panel. A separate pixel reference checks scaled
Latin, Hebrew and CJK glyphs. Findings include locale, key, source, surface and
exact text; any finding exits nonzero, including unchanged upstream exceptions.

`--baseline-layout cand/v59e42` substitutes that ref's shared fitter and original
file-prompt prewrap (and the original unfitted SD error path), without editing a
checkout. It uses the current renderer at normal size to compare layout; it is
not an execution of a historical ROM. `--capture DIR` writes selected 256x192
real-font host rasters as PGM files. These are host composition evidence.

A related registered guard covers the actual bottom bars
(`system_text_layout_test`, every Back translation, normal/carry states, installed
Default/nitro fonts and both stroke weights). New Open/Play/Prev/Next translations
trigger an inventory assertion so their locale replay cannot silently be missed.

`sheet_pair_clearance_test.py` isolates the native Kazakh Run in / Default
pair at both row heights. It preserves complete text and disjoint ink with a
one-pixel gap when the preferred four-pixel gap would truncate a column. A
copy with the former gap rule must fail the full-text check.

`python3 tools/host-tests/sheet_publication_test.py` executes the production
text publisher on the production text layer (the `d2Text` functions and their
set-up lines, lifted from `graphics/draw2d.cpp`) over recorded video memory. It
checks the empty/fresh path, staging interrupted by VBlank, complete
publication, content clipping, the text on screen at the last-submitted panel
position with clear lines under a scrolled page, late IRQ holding, and
dismissal. Five injected mutations must fail: a late handler that publishes, a
layer left on the old page, a scroll taken from the next animation position, a
sheet published unclipped, and a skipped written bitmap. The bottom screen has
no rotation layer now, so no DMA carries the scroll and no channel is reserved:
the handler that shows the drawing writes it, and the test refuses a publisher
that programs a DMA channel. Run `irq_stack_guard.py` against the real
ARM ELF too; host shims cannot validate its IRQ call graph.

For an isolated emurig recording with lossless bottom-screen PNGs:

```sh
python3 tools/host-tests/sheet_frame_audit.py RUN --start 1040 --end 1160 \
  --reference 1100 --out frames.json
```

The interval is start-inclusive/end-exclusive. The reference must be the
same page settled fully on screen. The checker finds the Cinnamoroll border
independently, checks translated reference ink and unexpected gray ink inside
the content rectangle, and lists every offending frame. `--negative` leaves
text at its final position while the panel moves and must exit nonzero.
`--exclude x0,y0,x1,y1` excludes a known source-owned art rectangle; record all
exclusions in the evidence. This checker intentionally fails unsupported
reference themes instead of guessing a panel shape.

A composited image does not identify separate overlapping text runs. The
real-font mask test checks that part of the contract; the host geometry test covers every integer panel offset, and the publisher
test checks bitmap clipping and hidden text.
Do not call the tested scene matrix exhaustive, or promote it to hardware
acceptance. Record the ROM hash, reference frame, theme and every omitted
conditional flow alongside captures.

`sheet_viewport_test.py` exercises adaptive room with every production per-game
pair in Kazakh, the two longest cheat footers and the source cursor/scroll/page
branches for 1–32 entries. Settings reserves two 28-pixel rows only after a fit
probe requires them; cheats reserves seven rows and a y=150 footer for a visit
whose footer needs two lines. Five mutations restore old pitch, footer, cursor
window, cheat window or a break that separates a button from its action; all must fail. Original catalog wording is preserved.
