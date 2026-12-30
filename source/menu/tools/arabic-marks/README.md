# Two Arabic marks for the menu font

`gen_arabic_marks.py` derives small and large 2bpp bitmaps for U+0651 SHADDA and U+064D KASRATAN from the pinned Noto Sans Arabic 2.013 Regular font. `OFL.txt` is the required SIL Open Font License 1.1 notice. The default NFTR base glyphs and translation catalogs are unchanged. The compact NFTR has no required Arabic base forms; callers select the full face by coverage.

Run the generator with Python 3 and Pillow from this checkout:

```sh
env -u PYTHONPATH python3 -B tools/arabic-marks/gen_arabic_marks.py
```

It verifies the pinned font and license SHA-256 values, reads the shipped NFTR maps and width triples with the same bounded offsets as `FontGraphic.cpp`, then writes `romsel_dsimenutheme/arm9/source/graphics/navArabicMarks.h` and `tools/arabic-marks/manifest.json`. Neither output has timestamps. Repeat the command and compare hashes to check reproducibility. The generator rejects unknown map types, cycles, truncated tile/width data and unfit mark widths.

The focused host guard is `tools/host-tests/sheet_arabic_marks_test.py`. It compiles the actual renderer under ASan/UBSan against the shipped fonts and exact Arabic catalog values. `--negative-controls` checks that eight targeted regressions fail its oracles; `--capture DIR` saves native and 3x nearest-neighbor raster examples. The full 34-language matrix, ARM build, emulator and aggregate have separate scheduling gates.
