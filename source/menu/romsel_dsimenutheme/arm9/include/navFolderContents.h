#pragma once
#include <cstdint>
#include <string_view>
#include <vector>

// A bounded, cancellable sample of a folder's immediate children - real
// banner art where it can be had cheaply, a generic folder glyph for a child
// that is itself a directory or genuinely has none - used only to decorate
// the animated folder object's interior (see navObjectMotion.h's
// folderBody). Never the row browser, never the active catalogue: this reads
// its own small, separate state and never touches ms(), cwd, idxBuf, cat, or
// catEntries.
//
// Two sources, tried in order, per identity, each a small staged state
// machine advanced one bounded step per tick() - never more than one file
// open, one bounded read, or one bounded in-memory scan chunk per call:
//  1. The CHILD folder's own pre-generated catalogue (.idx under the same
//     cat/ directory the row browser reads, keyed the same way navCatalogue
//     keys the active folder). Validated with the exact same
//     NavCatalogueFormat::headerSane/entrySane/crc32 the row browser trusts,
//     bounded to CatalogueBudgetBytes read in CatReadChunkBytes steps. A
//     selected entry is re-checked against a live stat() of the same name
//     (existence, directory-ness, size, mtime) before its cached icon is
//     used - the file's own CRC only proves the catalogue wasn't corrupted,
//     not that it still describes what is on disk now; a stale entry is
//     skipped, never shown with the wrong art. A larger, missing or
//     corrupt/stale-everywhere catalogue falls through to source 2.
//  2. A bounded, chunked fallback: up to MaxChildren candidates found by a
//     capped readdir (stopping as soon as MaxChildren are found, extension-
//     filtered so incidental non-ROM files are not counted as children),
//     each an independent, cancellable, main-thread read of just its
//     NDS/DSi banner icon and palette - two bounded steps per candidate
//     (header, then banner), never more, and never trusted without checking
//     the read actually completed and the banner's own version field is
//     sane.
//
// Either way, every returned icon/palette is this module's own snapshot copy
// - nothing here ever hands back a pointer into a reusable slot, a mapped
// catalogue buffer, or anyone else's storage - and every path this module
// acts on is copied into its own storage at begin(), never retained from the
// caller's own buffer past that call.
namespace NavFolderContents {

constexpr int MaxChildren = 3;
enum class Kind { Folder, File };

struct Child {
    Kind kind = Kind::Folder;
    int system = 0;               // a file without a picture of its own: whose game it is (navListing.h rowIconType()), as on its tile
    bool hasIcon = false;         // false: render the generic glyph for `kind`, never a stand-in banner
    uint8_t icon[512] = {};       // valid only when hasIcon
    uint16_t palette[16] = {};    // valid only when hasIcon
};

bool gamePicture(const char *path, Child &to);

struct Sample {
    Child children[MaxChildren];
    int count = 0;      // 0..MaxChildren actually sampled, stable once ready
    bool ready = false; // the scan for this identity has finished; count/children are final
    int given = 0;      // before that: so many of them, from the first one on, are already as they will be, and `count` is final (0: not known yet)
    // ready && count == 0 splits into two DIFFERENT claims - conflating them
    // would let a budget cutoff or a failed open masquerade as a verified
    // empty folder:
    bool empty = false;   // the ENTIRE listing (catalogue table or directory) was examined and truly has no visible, valid children
    bool row = false;     // these are the row's own tiles, pictures and all: nothing read from the card knows better
    bool onlyFolders = false;  // the whole list is known and holds no game, folders only
    int pictures = 0;   // so many pictures of folders among the children have come; one can come after `ready`, with nothing else changed
    bool unknown = false; // the scan was cut short (open failed, or the bounded work ran out) before that could be proven either way
};

// Cancel any in-flight scan and start a new one for this identity. `path`
// and `catDir` are copied into this module's own storage immediately - the
// caller's buffers are not retained past this call. A call with the SAME
// (device, folderId, generation) as the scan already in flight or already
// finished is a no-op (idempotent against re-announcement every idle tick).
// `catDir` is the same catalogue root the row browser uses
// (NAVCAT_DIR_SD/NAVCAT_DIR_FC); passing null skips the catalogue source and
// goes straight to the fallback.
// `extensionList` and `showDirectories` are the SAME active policy the row
// browser itself is using right now (main.cpp builds a settings-dependent
// extensionList - installed emulators, blocked extensions, console model -
// and threads it through browseForFile()/getDirectoryContents(); an empty
// list is NOT this menu's normal policy, so it is never assumed here). Pass
// the caller's own live list; its entries must stay valid for as long as
// this module might read them (fileBrowse.cpp's own list is built once per
// browse session from static string literals, so this is normally trivial).
// Deliberately does no file I/O of its own - not even opendir() - so it is
// safe to call from a plain selection announcement (every cursor move). The
// first real card access happens on the first tick() after this.
void begin(int device, uint32_t folderId, uint32_t generation, const char *path, const char *catDir,
           bool showHidden, bool showDirectories, const std::vector<std::string_view> &extensionList);
// One bounded step of work - at most one file open, one bounded read/seek,
// or one bounded in-memory scan chunk, matching begin()'s own promise that
// NO card access happens before the first call to this. Returns the sample
// for (device, folderId, generation); a call for any other identity returns
// a ready=false, count=0 sample without touching the live scan (the caller
// is expected to begin() first). Callers should only invoke this from their
// own arbitrated, once-per-main-loop background-service point (the same
// discipline this codebase's own navLogService/ring-read gates use), never
// from inside a selection announcement itself - see
// NavFolderContentsCoordinator, which does exactly this.
const Sample &tick(int device, uint32_t folderId, uint32_t generation);
// Stop the in-flight scan, if any, and release any open file handle.
void cancel();

// The FAT attributes of one entry, as FAT_getAttr() returns them (-1 when the
// lookup fails). A child is a paper only if the row itself would list it -
// navListing.h's rule, the one getDirectoryContents() and the folder tile
// use - and the row hides an entry whose FAT hidden bit is set (a game hidden
// with the menu's Hide) unless hidden files are shown. fileBrowse.cpp hands in
// the row's own reader once at startup. With none set (host tests that do not
// care) only dot-names count as hidden.
using AttributeReader = int (*)(const char *path);
void setAttributeReader(AttributeReader reader);

// The folder's first children in the order its row will show them, folders included: how many (0: it is empty), -1 not yet
// (it may have read a step of the list for it), or -2 when nobody will know. Asked from tick(), for `path`. Without one, or
// when it does not know in time (OrderTicks), the first ones found stand for them, as before.
struct Named { char name[256]; bool isDir; uint32_t size = 0, time = 0; };   // (size and time as the row's list has them; 0: not known)
using OrderReader = int (*)(const char *path, Named *out, int most, bool *onlyFolders);
void setOrderReader(OrderReader reader);
constexpr int OrderTicks = 45;

// What a folder among the children shows, as its own tile will: 1 and it is in `out`, 0 it has none, -1 not yet. Asked from
// tick() once the sample is ready, for one folder after the other; with `read` false only what is known without the card.
using FolderReader = int (*)(const char *path, const Named &which, Child &out, bool read);
void setFolderReader(FolderReader reader);

constexpr int EntriesPerTick = 8;                // bounded per-tick readdir work (fallback candidate search)
constexpr int EntryBudget = 64;                  // bounded total directory entries examined per identity before giving up (fallback)
constexpr uint32_t CatalogueBudgetBytes = 16384; // a child catalogue larger than this is skipped, not partially read
constexpr uint32_t CatReadChunkBytes = 4096;      // bounded per-tick catalogue read
constexpr int MaxExtensions = 64;                // no longer a limit: the caller's whole list is used (views into its storage); kept for existing callers

} // namespace NavFolderContents
