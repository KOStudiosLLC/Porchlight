#!/bin/bash
# build.sh <new folder>: builds Porchlight's kit out of this source folder. Needs, and checks:
#   DEVKITPRO   devkitARM (gcc 16.1.0), calico 1.2.0-1, ndstool, mmutil (default /opt/devkitpro)
#   python3     with Pillow (PYTHON names another one)
#   docker      for the loader, which is built in devkitPro's own image, named below by its sum
#   OFFICIAL    the official TWiLight Menu++ of the version that installer/make_kit.py names, unpacked
#   UPSTREAM    a clone of github.com/DS-Homebrew/nds-bootstrap (its ready-made inputs are taken from there); without it, it is fetched
# Optional: SOUNDS=<folder>, the sounds that are not in this folder (things.bin, endings.bin, swap.bin, pageswap.bin, porchClick.h, mothSounds.h, startair.bin, V1.snd; README.md says why). Without them it all builds and works, silent there. JOBS.
set -euo pipefail
die() { echo "build: $*" >&2; exit 1; }
step() { echo "== $(date -u +%H:%M:%SZ) $*"; }
quiet() { local log=$1; shift; "$@" >> "$log" 2>&1 || { tail -25 "$log" >&2; die "step failed: $* (log $log)"; }; }
[ $# = 1 ] || die "usage: build.sh <new folder>"
S=$(cd "$(dirname "$0")/.." && pwd); export VERSION; VERSION=$(cat "$S/VERSION"); export SOURCE_DATE_EPOCH; SOURCE_DATE_EPOCH=$(cat "$S/build/DATE"); J=${JOBS:-4}
IMAGE=${IMAGE:-devkitpro/devkitarm@sha256:a998edf6b06416b5c053edbcd879abfa22b1b88e9cd3f267f5c4ee9fec71a93a}; BASE=3791a9e6ceb03ed0c06463bf205a60583afa3e14
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}; export DEVKITARM=$DEVKITPRO/devkitARM PYTHONDONTWRITEBYTECODE=1; PY=${PYTHON:-$(command -v python3)}
[ ! -e "$1" ] || die "$1 exists already"; mkdir -p "$1"; out=$(cd "$1" && pwd)

step "tools"
[ -n "${OFFICIAL:-}" ] && [ -f "$OFFICIAL/_nds/TWiLightMenu/main.srldr" ] || die "set OFFICIAL to the unpacked official TWiLight Menu++"
"$PY" -I -c 'import PIL' 2>/dev/null || die "$PY has no Pillow"
docker image inspect "$IMAGE" > /dev/null 2>&1 || docker pull --platform linux/amd64 "$IMAGE" || die "no docker, or no image $IMAGE"
"$PY" -I - "$S/menu/universal/wlan_diag/sdk-inputs.json" <<'P' || die "a tool is not the one this was built with (see above)"
import hashlib, json, os, sys; from pathlib import Path
pin = json.loads(Path(sys.argv[1]).read_text()); d = Path(os.environ['DEVKITPRO']); sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest(); t = hashlib.sha256()
for f in ('include', 'lib', 'share'):
    for p in sorted((d / 'calico' / f).rglob('*')):
        if p.is_file(): t.update(p.relative_to(d / 'calico').as_posix().encode() + b'\0'); t.update(hashlib.sha256(p.read_bytes()).digest())
if sha(d / 'devkitARM/bin/arm-none-eabi-gcc') != pin['gcc_sha256']: print('note: another build of gcc than ours; the result will work but differ in its bytes')
if t.hexdigest() != pin['calico_tree_sha256']: sys.exit('calico is not ' + pin['installed_package'])
P
for t in ndstool grit mmutil; do command -v "$t" > /dev/null || [ -x "$DEVKITPRO/tools/bin/$t" ] || die "no $t"; done

"$PY" -B "$S/build/helper_fits.py" "$S/menu" "$S/boot-helper/load.bin" || die "another boot helper is needed"

step "version history"
"$PY" -B "$S/build/whatsnew.py" "$S/versions.txt" "$VERSION" "$out/versions.bin" || die "check versions.txt and VERSION"

step "a copy to build in"
cp -R "$S/menu" "$S/loader" "$out/"; m=$out/menu; mkdir "$m/.local"; cp -R "$DEVKITPRO/calico" "$m/.local/calico"; cp "$S/boot-helper/load.bin" "$m/.local/load.bin"
cat > "$m/.local/build.env" <<T
export PATH="$(cd "$(dirname "$PY")" && pwd):${TOOLS:+$TOOLS:}$DEVKITARM/bin:$DEVKITPRO/tools/bin:\$PATH"
DSI_CALICO="$m/.local/calico"
DSI_BOOT_HELPER="$m/.local/load.bin"
T
. "$m/.local/build.env"

cp -R "$S/start" "$out/start-src" 2>/dev/null || true
if [ -n "${SOUNDS:-}" ]; then for x in startair.bin:start-src porchClick.h:menu/romsel_dsimenutheme/arm9/start-picture/porch mothSounds.h:menu/romsel_dsimenutheme/arm9/start-picture/porch V1.snd:loader/retail/beadsound; do [ ! -d "$out/${x#*:}" ] || cp "$SOUNDS/${x%:*}" "$out/${x#*:}/"; done; fi

step "menu and Home"
# Porchlight's own updates: the page they come from is one line in build/updates-page; whose are taken stands in menu/romsel_dsimenutheme/arm9/source/porchlight/porchKeys.h.
page=$(cat "$S/build/updates-page"); [[ "$page" =~ ^[a-z0-9.-]+$ ]] || die "build/updates-page names no page"
updates=(PORCH_UPDATES=1 UPDATES_PAGE="$page"); [ -z "${TRIAL_KEY:-}" ] || updates+=(PORCH_TEST_KEY=1)      # TRIAL_KEY=1: updates signed with the key everybody has. Such a kit does not pass the check at the end
JOBS=$J quiet "$out/menu.log" bash "$S/build/menu.sh" "$m" "$out/built-menu" "${updates[@]}" HG_HARDWARE_SESSION=1 HG_SAYS_ABI_MINOR=9 WIDE_TILES=1 HOME_WRITES=1 QUICK_SWAP=1 $([ ! -d "$m/romsel_dsimenutheme/arm9/start-picture" ] || echo START_PICTURE=1)

step "Settings and Manual"
"$PY" -B - "$S/installer" "$OFFICIAL" "$m/manual/nitrofiles" <<'P'
import sys; from pathlib import Path; sys.path.insert(0, sys.argv[1]); import kit
d = Path(sys.argv[2], '_nds/TWiLightMenu/manual.srldr').read_bytes()                     # the manual's pages: DS-Homebrew/twilight-manual, GPL-3.0
for n, (a, b) in kit.files_in(d).items():
    if n.startswith('pages/'): p = Path(sys.argv[3], n); p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(d[a:b])
P
quiet "$out/pages.log" "$PY" -B "$m/tools/manual-page/draw.py" "$m/manual/nitrofiles/pages"
for p in settings manual; do                                                              # the sounds' header comes too late for a first run, and the ones made from the files in data/ for a second one, if the computer is busy: only the third counts
  (cd "$m/$p"; for n in 1 2; do make -k all PATH="$PATH" GIT_VER="Porchlight $VERSION" CALICO="$DSI_CALICO" "${updates[@]}" LEGACY_BOOT_HELPER="$DSI_BOOT_HELPER" -j"$J" > "$out/$p.first$n.log" 2>&1 || true; done
   quiet "$out/$p.log" make all PATH="$PATH" GIT_VER="Porchlight $VERSION" CALICO="$DSI_CALICO" "${updates[@]}" LEGACY_BOOT_HELPER="$DSI_BOOT_HELPER" -j"$J")
  [ -s "$m/$p/$p.nds" ] || die "no $p.nds"; done

step "updates"
quiet "$out/updates.log" make -C "$m/updates" LEGACY_BOOT_HELPER="$DSI_BOOT_HELPER" CALICO="$DSI_CALICO" "${updates[@]}"; [ -s "$m/updates/updates.nds" ] || die "no updates.nds"

step "loader"                                                                             # one part after the other: its parts take files from each other without saying so
l=$out/loader; up=${UPSTREAM:-$out/upstream}; [ -n "${UPSTREAM:-}" ] || git clone -q https://github.com/DS-Homebrew/nds-bootstrap "$up"
cut -c67- "$S/build/loader-files.SHA256SUMS" | sed 's#^\./##' > "$out/loader-files.txt"
git -C "$up" archive --format=tar "$BASE" | tar -x -C "$l" -T "$out/loader-files.txt" -f -; (cd "$l" && shasum -a 256 -c --quiet "$S/build/loader-files.SHA256SUMS") || die "nds-bootstrap's inputs differ from the list"
mkdir -p "$l/retail/nitrofiles_dec" "$l/retail/bin" "$out/tools"; cp "$S/build/lzss" "$out/tools/lzss"; chmod +x "$out/tools/lzss"
flags=(LZSS=/build-tools/lzss HOME_EXPERIMENT=0 HOME_RESIDENT_PROOF=1 HOME_DISPLAY_PROOF=1 HOME_THEMED=1 HOME_SWITCH=1 HOME_ADMIT_CLONEBOOT=1 HOME_CATALOGUE_IO=1 HOME_SERVED_READ=1 HOME_GUEST=1 HOME_AUDIO_PROBE=1 \
  HOME_DSP_CLOCK=1 HOME_HARDWARE=1 HOME_LID_STOP=1 HOME_PLAY_COUNTS=1 HOME_PREPARE=1 HOME_HUD=1 HOME_KEEPER=1 KPR_CHECK=0 HOME_HOP=1 GIT_VER="porchlight-$VERSION")
quiet "$out/loader.log" docker run --rm --platform linux/amd64 --network none --cpus "${CPUS:-4}" --memory 3g -v "$l:/work" -v "$out/tools:/build-tools:ro" -w /work "$IMAGE" sh -ec 'make -j1 -C retail all "$@" && make -B -C retail/homehop HOP_TEST=""' sh "${flags[@]}"
[ -s "$l/retail/bin/nds-bootstrap.nds" ] || die "no loader"

if [ -d "$m/booter" ]; then step "the start"; IMAGE=$IMAGE PY=$PY bash "$S/build/start.sh" "$m" "$out/start-src" "$S/start/boot-helper/load.bin" "$out/start"; cp "$out/start/BOOT.NDS" "$out/BOOT.NDS"; fi

step "title"
IMAGE=$IMAGE bash "$S/build/title.sh" "$S/title" "$out/start/tree/booter/data/menuhelper.bin" "$out/title" || die "title program"
step "kit"
n=$out/_nds; mkdir -p "$n/TWiLightMenu/gameinfo" "$n/nds-bootstrap/home"
cp "$m/settings/settings.nds" "$n/TWiLightMenu/settings.srldr"; cp "$m/manual/manual.nds" "$n/TWiLightMenu/manual.srldr"
cp "$out/title/main.srldr" "$n/TWiLightMenu/main.srldr"
cp "$m/updates/updates.nds" "$n/TWiLightMenu/updates.srldr"
home=$n/nds-bootstrap/home
cp "$l/retail/homehop/homehop.bin" "$home/" || die "quick swap program missing from loader build"
cp "$out/built-menu/guest.hgi" "$home/"
"$PY" -B "$m/tools/home-guest/pack_pieces.py" "$home/guest.hgi" "$out/built-menu/files/guest/cold" "$home/pieces.bin" || die "packing Home pages"
"$PY" -B "$m/tools/groups/groups.py" "$n/TWiLightMenu/gameinfo/groups.bin" || die "building the public genre table"
cp "$S"/facts/library{.pack,-credits.md} "$out/versions.bin" "$n/TWiLightMenu/gameinfo/"
DESK=${TRIAL_KEY:+1} "$PY" -B - "$S/installer" "$out" "$OFFICIAL" "$VERSION" "${SOUNDS:-}" <<'P'
import sys; from pathlib import Path
here, out, official, version, sounds = sys.argv[1:]; sys.path.insert(0, here); import kit as K, make_kit as M
out = Path(out); n = out / '_nds'; have = {x: (Path(official) / x).read_bytes() for x in M.SOURCES}; b = '_nds/nds-bootstrap-nightly.nds'
menu = (out / 'built-menu/dsimenu.srldr').read_bytes()
if sounds: menu = K.with_files(menu, {'sound/' + n: Path(sounds, n).read_bytes() for n in ('things.bin','endings.bin','swap.bin','pageswap.bin')})
(n / 'TWiLightMenu/dsimenu.srldr').write_bytes(menu)
(n / 'nds-bootstrap-nightly.nds').write_bytes(M.packed((out / 'loader/retail/bin/nds-bootstrap.nds').read_bytes(), set(M.add(b, have))))
M.make(n, official, out / 'kit', version)
P
(cd "$out/kit" && find . -type f ! -name SHA256SUMS | LC_ALL=C sort | while IFS= read -r f; do shasum -a 256 "$f"; done > "$out/SUMS" && mv "$out/SUMS" SHA256SUMS)
step "the kit is whole but for its signed list: installer/make_update.py makes that, installer/make_kit.py --list puts it in, --check says whether it may go out"
step "ready: $out/kit"
