# Complete booklet faces

`build_case_interior.py` packs cached, authentic PDF pages and cartridge images.
It is the in-repository successor to the workspace's `ds/tools/build_case_interior.py`.
The old tool's Mario Kart DS percentage crop removed part of the page and then
stretched the remainder to a square. Do not use that old tool for regeneration.

A booklet whose printed sheets carry corner marks is cut along them
(`printer_marks.py`): every page is the page, all of one size, split at the
fold. Without marks on every sheet the PDF's own rectangle is used, uncut.
Cut 25 Dec 2026: AMCE, ASPE and YKWE, 86 sheets, each 210 x 105 mm.

The reader's TWMT pyramids retain the existing full pages. Booklet front/back
textures now contain the complete page proportionally inside 128x128, with
white margins and Lanczos reduction. There is no title-specific crop. The
manifest records the original dimensions, full crop rectangle and fitted size.
Cartridge labels and page order/count are unchanged.

Run with Python, Pillow and NumPy, and Poppler's `pdftoppm` if renders are not
already cached:

```sh
python3 tools/manual-assets/build_case_interior.py /path/to/isolated-asset-base AMCE ASPE YKWE
```

The base contains `manual-source/<ID>.pdf` and `<ID>.json`, optional cached
`manual-render/<ID>/spread-*.png` plus `complete.json`, and optional
`caseart-source/<ID>-cart.png`. Use an isolated base; the tool writes
`stage-manuals/<ID>/` and `stage-caseinside/<ID>.bin`. It never writes a card.

Integration requires the rebuilt menu **and** changed `stage-caseinside/*.bin`
files at `/_nds/TWiLightMenu/caseinside/` in the delivery payload. A menu ROM
cannot recover content already removed from an installed asset. Existing
reader-page `.bin` files need no replacement when their hashes match the new
manifest. The X16 packet under `ds/lanes-20260926/pixel-scaling/manual/` contains
the generated assets and before/after identity evidence for AMCE, ASPE and YKWE.

`python3 tools/host-tests/manual_page_test.py` guards full-page fit, native
pixels, area sampling, both cache modes and the four edges of booklet faces.
