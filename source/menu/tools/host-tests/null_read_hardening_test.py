#!/usr/bin/env python3
"""Exercise the ROM-header NULL guards and pin the asset/details guards."""

import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "romsel_dsimenutheme/arm9/source"


def function(source: str, signature: str) -> str:
    start = source.index(signature)
    brace = source.index("{", start)
    depth = 0
    for index in range(brace, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[start:index + 1]
    raise AssertionError(f"unterminated function: {signature}")


header_source = (SOURCE / "ndsheaderbanner.cpp").read_text()
check_dsi = function(header_source, "bool checkDsiBinaries")
get_sdk = function(header_source, "u32 getSDKVersion")

# These guards live in constructors/destructors that depend on the DS graphics
# runtime. Pin their ordering here; the full ARM9 build checks the real types.
texture = function((SOURCE / "graphics/Texture.cpp").read_text(), "Texture::Texture")
# A name that does not open is passed over before anything is read from it, and what was opened is closed once, before any way out.
opened, skipped = texture.index("fopen("), texture.index("if (!file) continue;")
closed = texture.index("fclose(file);")
assert opened < skipped < texture.index("findType(file)") < closed and texture.count("fclose(file);") == 1
assert "return" not in texture[skipped:closed]

font_dtor = function((SOURCE / "graphics/FontGraphic.cpp").read_text(), "FontGraphic::~FontGraphic")
assert "if (file)\n\t\tfclose(file);" in font_dtor

# The screen is perGameSettingsPage (a cold page); perGameSettings is its gate.
# What it says of a game is read from the file by a function of its own; without the file the page does not begin.
settings = (SOURCE / "perGameSettings.cpp").read_text()
reader = function(settings, "bool readGameFile(")
assert reader.index('FILE *f_nds_file = fopen') < reader.index("if (!f_nds_file)\n\t\treturn false;") < reader.index("getSDKVersion(f_nds_file)")
details = function(settings, "void perGameSettingsPage")
open_pos = details.index("if (!readGameFile(filenameForInfo, file))\n\t\treturn;")
assert open_pos < details.index("showdialogbox = true")
# Step 7: repeat belongs to registry rows; opening a missing file cannot
# mutate a global repeat timer at all. The scoped pad owner restores itself.
assert "keysSetRepeat(" not in details
# An .argv file that is not there or names no program gives no name (argvFile.h), and the guard above meets it.
assert details.index("filenameForInfo = argvProgramOf(filename.c_str());") < open_pos
words = function((SOURCE / "argvFile.h").read_text(), "inline std::vector<std::string> argvWords")
assert words.index("if (!file) return words;") < words.index("fread(")
program = function((SOURCE / "argvFile.h").read_text(), "inline std::string argvProgramOf")
assert "words.empty() ? std::string() : words[0]" in program

harness = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;

struct sNDSHeaderExt {
    u8 pad0[0x1C];
    u32 arm9destination;
    u8 pad1[0x20];
    u32 arm7destination;
    u8 pad2[0x18];
    u32 arm9iromOffset;
    u8 pad3[0x0C];
    u32 arm7iromOffset;
};

struct module_params_t { u32 sdk_version; };
static module_params_t *mockModuleParams;
module_params_t *getModuleParams(sNDSHeaderExt *, FILE *) { return mockModuleParams; }

static u32 arm9Sig[3][4];
u8 unitCode[40] = {};
'''

tests = r'''
int main() {
    unitCode[0] = 1;
    assert(!checkDsiBinaries("/definitely/not/a/rom.nds", 0));
    assert(getSDKVersion(nullptr) == 0);

    FILE *rom = tmpfile();
    assert(rom);
    assert(getSDKVersion(rom) == 0);
    sNDSHeaderExt header = {};
    header.arm7destination = 0x02000000;
    assert(fwrite(&header, 1, sizeof(header), rom) == sizeof(header));

    mockModuleParams = nullptr;
    assert(getSDKVersion(rom) == 0);

    module_params_t params = {0x05001234};
    mockModuleParams = &params;
    assert(getSDKVersion(rom) == params.sdk_version);

    header.arm7destination = 0x037F8000;
    rewind(rom);
    assert(fwrite(&header, 1, sizeof(header), rom) == sizeof(header));
    assert(getSDKVersion(rom) == 0);
    fclose(rom);
}
'''

with tempfile.TemporaryDirectory(prefix="null-read-hardening-") as directory:
    path = Path(directory)
    test_source = path / "test.cpp"
    test_source.write_text(harness + check_dsi + "\n" + get_sdk + tests)
    binary = path / "test"
    subprocess.run(
        [
            "clang++", "-std=c++17", "-O1", "-g",
            "-fsanitize=address,undefined", str(test_source), "-o", str(binary),
        ],
        check=True,
    )
    subprocess.run([str(binary)], check=True)



# --- Started without argv (emurig, integration/v59e31): the menu could not
# find its own files and memcpy'd from NULL in glLoadIcon. The whole no-argv
# start path, each case with a negative control that restores the crash.

UNIVERSAL_MAIN = ROOT / "universal/arm9/source/mainAll.cpp"
ICON_HANDLER = SOURCE / "graphics/iconHandler.cpp"


def compile_and_run(directory: Path, name: str, code: str, defines=(), opt="-O1") -> subprocess.CompletedProcess:
    source = directory / f"{name}.cpp"
    source.write_text(code)
    binary = directory / name
    subprocess.run(
        ["clang++", "-std=c++17", opt, "-g", "-fsanitize=address,undefined",
         "-fno-sanitize-recover=all", "-I", str(SOURCE / "graphics"), *defines,
         str(source), "-o", str(binary)],
        check=True,
    )
    return subprocess.run([str(binary)], capture_output=True, text=True)


def remove(text: str, needle: str) -> str:
    assert needle in text, f"negative control cannot find: {needle}"
    return text.replace(needle, "", 1)


# 1. The start path: no argv, argv[0] NULL or empty all look for the menu's
#    own file (dsimenu.srldr), never main.srldr and never NULL; the path then
#    goes through initFilesystem()'s strncmp and nitroFSInit()'s fopen.
main_all = UNIVERSAL_MAIN.read_text()
start_path = "\n".join(function(main_all, sig) for sig in (
    "const char* mainSrldrPath", "const char* ownSrldrPath", "const char* runningPathFor"))
assert "sys().initFilesystem(runningPathFor(argc, argv));" in main_all

start_harness = r'''
#include <cstring>
#include <cstdio>
static bool dsiMode = true;
static bool isDSiMode() { return dsiMode; }
'''
start_tests = r'''
// initFilesystem() does strncmp(runningPath, "sd:/", 4) before nitroFSInit.
static const char *start(int argc, char **argv) {
    const char *path = runningPathFor(argc, argv);
    volatile bool sd = strncmp(path, "sd:/", 4) == 0;
    (void)sd;
    return path;
}
int main() {
    char *nullArgv[] = {nullptr};
    char empty[] = "";
    char *emptyArgv[] = {empty};
    char given[] = "sd:/_nds/TWiLightMenu/dsimenu.srldr";
    char *givenArgv[] = {given};
    const char *own = "sd:/_nds/TWiLightMenu/dsimenu.srldr";
    if (strcmp(start(0, nullptr), own)) return 10;
    if (strcmp(start(1, nullArgv), own)) return 11;
    if (strcmp(start(1, emptyArgv), own)) return 12;
    if (start(1, givenArgv) != given) return 13;
    dsiMode = false;
    if (strcmp(start(0, nullptr), "fat:/_nds/TWiLightMenu/dsimenu.srldr")) return 14;
    puts("start ok");
}
'''

# 2. glLoadIcon (iconHandler.cpp:151 in the crash): a texture that was not
#    found has no pixels (bytes() NULL) and a non-paletted one no palette.
icon_source = ICON_HANDLER.read_text()
load_icon = function(icon_source, "void glLoadIcon(int num, const u16 *_palette, const u8 *_tiles, int texHeight, bool init)")
load_palette = function(icon_source, "void glLoadPalette(int num, const u16 *_palette)")
tex_height = function(icon_source, "static inline GL_TEXTURE_SIZE_ENUM tex_height")
clear_decls = "\n".join(line for line in icon_source.splitlines()
                        if line.startswith(("static u8 clearTiles", "static u16 blackPalette")))
assert "clearTiles" in clear_decls and "blackPalette" in clear_decls

icon_harness = r'''
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "iconPalette.h"
using u8 = uint8_t; using u16 = uint16_t; using uint8 = uint8_t;
#define NDS_ICON_BANK_COUNT 7
#define TWL_TEX_HEIGHT 256
#define BAD_ICON_IDX(i) (i < 0 || i > (NDS_ICON_BANK_COUNT - 1))
enum GL_TEXTURE_SIZE_ENUM { TEXTURE_SIZE_8, TEXTURE_SIZE_16, TEXTURE_SIZE_32, TEXTURE_SIZE_64,
    TEXTURE_SIZE_128, TEXTURE_SIZE_256, TEXTURE_SIZE_512, TEXTURE_SIZE_1024 };
enum GL_TEXTURE_TYPE_ENUM { GL_RGB16 = 3 };
enum { TEXGEN_OFF = 0, GL_TEXTURE_COLOR0_TRANSPARENT = 1 << 29 };
static volatile int REG_VCOUNT = 0;
static int enterCriticalSection() { return 1; }
static void leaveCriticalSection(int) {}
static void navTransitionIconUpload(int, int) {}
static void glReloadIconPalette(int) {}
alignas(4) static u16 _paletteCache[NDS_ICON_BANK_COUNT][16];
static u8 _tileCache[NDS_ICON_BANK_COUNT][4096];
static unsigned uploaded;
using u32 = uint32_t;
static int shadeOf = -1, _iconTexID[NDS_ICON_BANK_COUNT]; static u32 loadOwner;
static void d2TexOwner(int, u32) {}
// The GPU upload reads the whole texture (its allocated size, 8 << sizeY rows
// of 32 4-bit pixels) and 16 palette entries.
static void glLoadTileSetIntoSlot(int, int, int, int, int, GL_TEXTURE_TYPE_ENUM, int, int sizeY,
                                  int, int, const u16 *palette, const uint8 *texture, bool) {
    for (int i = 0; i < (8 << sizeY) * 16; ++i) uploaded += texture[i];
    for (int i = 0; i < 16; ++i) uploaded += palette[i];
}
'''
icon_tests = r'''
int main() {
    static const u8 tiles[4096] = {1};
    alignas(4) static const u16 palette[16] = {0x7FFF};
    glLoadIcon(0, nullptr, nullptr, 256, true);   // the unknown-icon texture was not found
    glLoadIcon(1, palette, nullptr, 32, false);    // pixels missing
    glLoadIcon(2, nullptr, tiles, 32, false);      // not paletted: palette() is NULL
    glLoadPalette(3, nullptr);
    if (_tileCache[0][0] || _paletteCache[2][0]) return 20;  // a clear icon, not garbage
    glLoadIcon(4, palette, tiles, 32, false);
    if (_tileCache[4][0] != 1 || _paletteCache[4][0] != 0x7FFF) return 21;  // real icons unchanged
    puts("icons ok");
}
'''

# 3. Source guards for the parts that need the DS runtime.
MAIN_CPP = SOURCE / "main.cpp"
OWN_FILES = SOURCE / "menuOwnFiles.cpp"
SOUND = SOURCE / "sound.cpp"
ICON_TITLE = SOURCE / "iconTitle.cpp"


def gate_problems(main_text: str, own_text: str) -> list:
    problems = []
    body = function(main_text, "static void menuStartUp")
    gate = body.find("if (!menuOwnFilesFound()) menuOwnFilesMissingScreen();")
    if gate < 0:
        return ["menuStartUp() does not check for the menu's own files"]
    for first_use in ("tfn();", "fontInit();", "langInit();", "graphicsInit();", "iconManagerInit();", "snd();"):
        at = body.find(first_use)
        if at < 0 or at < gate:
            problems.append(f"{first_use} runs before the own-files check")
    found = function(own_text, "bool menuOwnFilesFound(void)")
    if "return sys().useNitroFS();" not in found:
        problems.append("menuOwnFilesFound() is not the NitroFS mount result")
    screen = function(own_text, "void menuOwnFilesMissingScreen(void)")
    if "consoleDemoInit();" not in screen or not screen.rstrip("}").rstrip().endswith("stop();"):
        problems.append("the missing-files screen does not end in stop() on the text console")
    if "nitro:" in screen or "Font" in screen:
        problems.append("the missing-files screen uses a NitroFS file")
    return problems


def stream_problems(sound_text: str) -> list:
    body = function(sound_text, "void SoundControl::loadStream(const bool prepMsg, const bool inSteps)")
    problems = []
    guard = body.find("if (!stream_source) {")
    tail = body.find("fseek(stream_source, seekPos, SEEK_SET);")
    if guard < 0 or tail < 0 or guard > tail or "return;" not in body[guard:tail]:
        problems.append("loadStream() reaches fseek(stream_source) with no stream file")
    # Every file's header is read in one place, which asks first whether there is a file.
    kind = function(sound_text, "static int musicKind(")
    check, header = kind.find("if (!file || "), kind.find("fread(")
    default = body[body.rfind("default: {"):tail]
    if check < 0 or header < check or "if (!musicKind(stream_source, stream)) noMusic(stream_source);" not in default or "fread(" in body:
        problems.append("the default music's WAV header is read before stream_source is checked")
    return problems


def gbc_problems(icon_title_text: str) -> list:
    line = next((l for l in icon_title_text.splitlines() if "void loadGBCIcon" in l), "")
    return [] if "gb && tex().iconGBTexture()->texHeight() >= 64 ? gb+(32*16) : gb" in line else ["loadGBCIcon offsets a NULL bytes() pointer"]


main_text, own_text = MAIN_CPP.read_text(), OWN_FILES.read_text()
sound_text, icon_title_text = SOUND.read_text(), ICON_TITLE.read_text()
problems = gate_problems(main_text, own_text) + stream_problems(sound_text) + gbc_problems(icon_title_text)
assert not problems, problems

with tempfile.TemporaryDirectory(prefix="null-read-no-argv-") as directory:
    path = Path(directory)
    mode3 = ("-DCURRENT_SCREEN_MODE=3",)
    ran = compile_and_run(path, "start", start_harness + start_path + start_tests, mode3)
    assert ran.returncode == 0, ran.stdout + ran.stderr
    ran = compile_and_run(path, "icons", icon_harness + clear_decls + tex_height + load_icon + load_palette + icon_tests)
    assert ran.returncode == 0, ran.stdout + ran.stderr

    # Negative controls: each puts back what the crash had.
    caught = 0
    old_start = remove(start_path, "\tconst bool haveArgv = argc > 0 && argv && argv[0] && argv[0][0];\n\t// Unlaunch names a file its own way: \"sdmc:/\" and short names. No device here has that name.\n\tif (haveArgv && strncmp(argv[0], \"sdmc:\", 5) == 0) return ownSrldrPath(true);\n\treturn haveArgv ? argv[0] : ownSrldrPath(isDSiMode());")
    old_start = old_start.replace("const char* runningPathFor(int argc, char **argv) {\n",
        "const char* runningPathFor(int argc, char **argv) {\n"
        "\treturn argc==0 ? (isDSiMode() ? \"sd:/_nds/TWiLightMenu/main.srldr\" : \"fat:/_nds/TWiLightMenu/main.srldr\") : argv[0];\n", 1)
    ran = compile_and_run(path, "start_control", start_harness + old_start + start_tests, mode3)
    assert ran.returncode == 10, f"old no-argv path not caught: {ran.returncode}"
    caught += 1  # no argv mounted main.srldr, another program's files
    one_null = start_tests.replace("if (strcmp(start(0, nullptr), own)) return 10;", "")
    ran = compile_and_run(path, "start_control_null", start_harness + old_start + one_null, mode3, opt="-O0")
    assert ran.returncode != 0 and "SEGV" in ran.stderr and " in start(" in ran.stderr, f"argv[0] NULL not caught: {ran.returncode} {ran.stderr[:600]}"
    caught += 1  # argv[0] NULL reached strncmp

    unguarded = remove(remove(load_icon, "    if (!_tiles) _tiles = clearTiles;\n"),
                       "    if (!_palette) _palette = blackPalette;\n")
    ran = compile_and_run(path, "icons_control", icon_harness + clear_decls + tex_height + unguarded + load_palette + icon_tests, opt="-O0")
    assert ran.returncode != 0 and "SEGV" in ran.stderr and " in glLoadIcon(" in ran.stderr, f"glLoadIcon NULL tiles not caught: {ran.returncode} {ran.stderr[:600]}"
    caught += 1  # the emurig crash: memcpy from NULL in glLoadIcon
    unguarded_palette = remove(load_palette, " ? _palette : blackPalette")
    ran = compile_and_run(path, "palette_control", icon_harness + clear_decls + tex_height + load_icon + unguarded_palette + icon_tests, opt="-O0")
    assert ran.returncode != 0 and "load of null pointer" in ran.stderr and "iconPalette.h" in ran.stderr, f"glLoadPalette NULL not caught: {ran.returncode} {ran.stderr[:600]}"
    caught += 1

    for name, mutated in (
        ("no own-files check", gate_problems(remove(main_text, "if (!menuOwnFilesFound()) menuOwnFilesMissingScreen();"), own_text)),
        ("check after the fonts", gate_problems(main_text.replace("\tif (!menuOwnFilesFound()) menuOwnFilesMissingScreen();", "", 1)
                                                 .replace("\tlangInit();", "\tif (!menuOwnFilesFound()) menuOwnFilesMissingScreen();\n\tlangInit();", 1), own_text)),
        ("no music guard", stream_problems(remove(sound_text, "if (!stream_source) {"))),
        ("header read unguarded", stream_problems(remove(sound_text, "!file || "))),
        ("GBC offset", gbc_problems(icon_title_text.replace("gb && tex()", "tex()"))),
    ):
        assert mutated, f"negative control not caught: {name}"
        caught += 1

print(f"PASS: missing ROM, missing module params, asset closes, details open; no-argv start: own file, "
      f"icons, palette, music, own-files check before any asset (ASan/UBSan); negative controls: all {caught} caught")
