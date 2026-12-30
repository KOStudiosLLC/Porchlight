// Home has the folder of the top screen twice. While a game is held: the small form (navFolderPop.cpp, NAV_FOLDER_SMALL), as before.
// Once a Close has left Home that game's memory: the menu's own, whole (navFolderPopWhole.cpp). It costs the image nothing: it is a
// page (coldPages.h) that runs in that memory, and it takes over as soon as it is read and no folder is on the stage.
// This file is NavFolderPop for everybody else. Built with -mlong-calls: the page lies 8 MB below the image.
#include "navFolderPop.h"
#if NAV_FOLDER_POP && NAV_FOLDER_SMALL && defined(HOME_GUEST_HW)
#include "coldPages.h"
#include "homeGuest/homeClosed.h"
#include "navTrace.h"
#include <new>
void navLogNote(const char *text);
#define FOLDER_CALLS(X) \
	X(void, select, (uint32_t id, const NavObject::Source &src, bool within, int sheets, int system), (id, src, within, sheets, system)) \
	X(void, unwant, (), ()) \
	X(void, release, (), ()) \
	X(void, vanish, (bool cleared), (cleared)) \
	X(bool, lineOpens, (const uint16_t *first, const uint16_t *second), (first, second)) \
	X(void, lineCloses, (uint16_t *first, uint16_t *second), (first, second)) \
	X(void, lineSent, (), ()) \
	X(void, lineDrawn, (), ()) \
	X(void, themeCame, (), ()) \
	X(bool, dressed, (), ()) \
	X(void, renamed, (uint32_t from, uint32_t to), (from, to)) \
	X(bool, shape, (TopBoxShape &s), (s)) \
	X(bool, comesBack, (), ()) \
	X(bool, holds, (), ()) \
	X(bool, brings, (), ()) \
	X(void, repaint, (), ()) \
	X(void, enter, (uint32_t id), (id)) \
	X(void, begins, (), ()) \
	X(bool, byItself, (), ()) \
	X(void, bring, (uint32_t folder, const NavFolderContents::Sample &row), (folder, row)) \
	X(void, back, (uint32_t folder), (folder)) \
	X(void, receive, (const NavFolderContents::Sample &what), (what)) \
	X(uint32_t, generation, (uint32_t id), (id)) \
	X(bool, children, (uint32_t id, uint32_t generation, const NavFolderContents::Sample &sample), (id, generation, sample)) \
	X(bool, updateIcon, (uint32_t id, const uint8_t *bytes, const uint16_t *palette, bool flipX, bool flipY), (id, bytes, palette, flipX, flipY)) \
	X(bool, onStage, (), ()) \
	X(bool, stands, (), ()) \
	X(bool, awaited, (uint32_t id), (id)) \
	X(bool, wanted, (), ()) \
	X(bool, givesWay, (), ()) \
	X(bool, opens, (), ()) \
	X(bool, still, (), ()) \
	X(bool, look, (bool drawn, int holdTicks), (drawn, holdTicks)) \
	X(bool, looking, (), ()) \
	X(void, lookRelease, (), ()) \
	X(bool, carry, (NavObject::CarryEvent e, int arg), (e, arg)) \
	X(bool, carried, (), ()) \
	X(void, rowComes, (int slot), (slot)) \
	X(void, gamesVBlank, (), ()) \
	X(void, awaits, (int elapsed), (elapsed)) \
	X(void, prepare, (), ()) \
	X(bool, tick, (int elapsed, uint16_t *frame, uint8_t *alpha, bool bare), (elapsed, frame, alpha, bare))
#define DECLARED(R, name, params, args) R name params;
#define FOLDER_OF(N) namespace N { struct Paper; enum class Line : uint8_t; bool here(); Line under(uint16_t *screen, const uint16_t *line, int rows); \
	bool paper(const NavObject::Source &src, uint32_t id, Paper &to); FOLDER_CALLS(DECLARED) }
FOLDER_OF(NavFolderPopSmall)
FOLDER_OF(NavFolderPopWhole)
namespace NavFolderPopSmall { void *lend(size_t bytes); void giveBack(); }
extern "C" { typedef void Begins(); extern Begins *const __folderpage_init_start[], *const __folderpage_init_end[]; }

namespace NavFolderPop {
namespace {
bool whole = false, lent = false;
// No pointer into the small one's pictures is left: it gives its room away only when it has nothing on the stage and nothing to come.
void changes() {
	if (whole || lent || !HomeClosed::active() || !coldPageReady(ColdPageWhole)) return;
	void *const room = NavFolderPopSmall::lend(0);
	if (!room && NavFolderPopSmall::here()) return;
	::operator delete(room);
	for (Begins *const *b = __folderpage_init_start; b != __folderpage_init_end; ++b) (*b)();
	whole = true; if (navTrace()) navLogNote("folder: the menu's own");
}
}
bool here() { changes(); return whole ? NavFolderPopWhole::here() : NavFolderPopSmall::here(); }
void *lend(size_t bytes) { if (whole) return nullptr; void *const room = NavFolderPopSmall::lend(bytes); lent |= room != nullptr; return room; }
void giveBack() { if (whole) return; NavFolderPopSmall::giveBack(); lent = false; }
Line under(uint16_t *screen, const uint16_t *line, int rows) { return whole ? Line(NavFolderPopWhole::under(screen, line, rows)) : Line(NavFolderPopSmall::under(screen, line, rows)); }
bool paper(const NavObject::Source &src, uint32_t id, Paper &to) {
	return whole ? NavFolderPopWhole::paper(src, id, reinterpret_cast<NavFolderPopWhole::Paper &>(to)) : NavFolderPopSmall::paper(src, id, reinterpret_cast<NavFolderPopSmall::Paper &>(to));
}
#define GOES_ON(R, name, params, args) R name params { return whole ? NavFolderPopWhole::name args : NavFolderPopSmall::name args; }
FOLDER_CALLS(GOES_ON)
}
#endif
