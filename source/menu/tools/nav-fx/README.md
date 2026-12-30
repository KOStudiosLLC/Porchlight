# Carry FX, pick P

`navFx.h` is the bounded scene model; `navFx.cpp` owns bottom-screen bank G,
OAM 0–7 and OBJ palette 0. Fire a beat at a tile's centre / floor (default
128,148), facing left or right. `delay` counts VBlanks after the next one.
The scene never requests a 3D redraw. Sound cues leave from `navFxService`
on the main thread, with an eight-frame gate and no late backlog.

The art and scripts come from the lead's 2026-09-25 FX vocabulary pick P.
`reference_art.py` and `reference_model.py` retain the authored sources for
reproducibility and independent pixel comparisons. Run `python3 -B
tools/nav-fx/build.py` (NumPy required) to regenerate the two small headers.
No image is scaled or rotated; the DS flips the padded OBJ around the authored
piece's own bounds. Scripts are whole-pixel tables.

The mission's 18-frame maximum overrides the reference model's older
26-frame note: the hold is shorter and its pop-out drawing is retained.
P's bank is copied verbatim (109,588 bytes, seven samples). Playback follows
the reply's rate 1024, volume 255, pan 128 contract, including home/Back beats;
the older preview's extra per-event gain trims are not applied to Maxmod.

Checks:

- `python3 -B tools/host-tests/nav_fx_test.py`: actual C++ OAM compared against
  the authored model frame by frame, both directions, every beat; bounded
  rapid-input stress, sound gate, cancellation, palette and clock wrap.
- `python3 -B tools/host-tests/nav_fx_platform_test.py`: real platform glue
  with recorded OBJ memory and audio calls; lifecycle, upload and IRQ rules.

The lane's STATUS.md records ARM build identity, actual emulator captures,
render timing and remaining physical-device validation. The lead merges and
handles any card build.
