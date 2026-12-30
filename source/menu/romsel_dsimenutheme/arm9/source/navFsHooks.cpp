// Every call through which the menu can change what a folder listing says,
// wrapped at link time (-Wl,--wrap=... in arm9/Makefile), so the RAM listings
// (navListingCache.h) and the catalogue's per-folder memo (navCatalogue.cpp)
// hear about each one, whoever makes it.
//
// Why here and not at the call sites: a list of call sites is only as good as
// the last person who added a write and remembered it. These are the newlib
// entry points every fopen/open/remove/rename/mkdir/rmdir in the program goes
// through (libc's fopen and open call _open_r, remove calls _unlink_r or
// _rmdir_r, rename calls _rename_r), plus libfat's FAT_setAttr, which is how
// hide and unhide flip the hidden bit. A wrapper that lost its --wrap flag is
// a link error, not a silent miss, because it names __real_<symbol>.
// tools/host-tests/nav_listing_cache_test.py checks the linked map for the
// path-based mutators this does NOT wrap (chmod, truncate, utime, link,
// symlink): none is linked today, and one appearing fails that test.
//
// Each wrapper runs the real call first and then reports the path, whatever the
// result: a failed write that is reported costs one extra scan, a successful
// one that is not would be a stale listing. errno is preserved across the
// report. Main thread only, like every other file access in this menu.
#include <errno.h>
#include <fcntl.h>
#include <reent.h>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "common/homeGuestFixed.h"
#include "navCatalogue.h"
#include "navListingCache.h"
#include "navGames.h"
#include "fileBrowse.h"
#include "navGameKey.h"
#include "navPageAhead.h"
#include "navKeptNames.h"
#include "graphics/themePackIo.h"
#include "navFreeMark.h"
void gamePreviewNoteChange(const char *path);   // gamePreview.h

extern "C" {
int __real__open_r(struct _reent *r, const char *path, int flags, int mode);
int __real__stat_r(struct _reent *r, const char *path, struct stat *st);
int __wrap__stat_r(struct _reent *r, const char *path, struct stat *st);
int __real__unlink_r(struct _reent *r, const char *path);
int __real__rename_r(struct _reent *r, const char *from, const char *to);
int __real__rmdir_r(struct _reent *r, const char *path);
int __real_rmdir(const char *path);
int __real_mkdir(const char *path, mode_t mode);
int __real_FAT_setAttr(const char *path, unsigned attr);

int __wrap__open_r(struct _reent *r, const char *path, int flags, int mode);
int __wrap__unlink_r(struct _reent *r, const char *path);
int __wrap__rename_r(struct _reent *r, const char *from, const char *to);
int __wrap__rmdir_r(struct _reent *r, const char *path);
int __wrap_rmdir(const char *path);
int __wrap_mkdir(const char *path, mode_t mode);
int __wrap_FAT_setAttr(const char *path, unsigned attr);
}

namespace {

void changed(const char *path, NavListingCache::Change kind) {
	const int savedErrno = errno;
	std::string p;
	// Nearly every write in this menu names its file absolutely ("sd:/..."), which
	// needs no working directory. Only a relative one pays for getcwd().
	const bool ok = NavListingCache::resolveForHook(
	    path, [](char *buf, size_t size) { return getcwd(buf, size) != nullptr; }, p);
	NavListingCache::noteChangeNormalised(ok ? p.c_str() : nullptr, kind);
	NavGames::heard(!ok ? nullptr : strchr(path, ':') ? path : p.c_str());   // spelled as it is on the card: a game goes into its letter by that name
	if (!ok || strstr(p.c_str(), "/extras/")) navPlayedForget();   // recentlyplayed.ini, timesplayed.ini
	navCatalogueNoteChange(ok ? p.c_str() : nullptr);
	NavPageAhead::noteChange(ok ? p.c_str() : nullptr);
	NavKeptNames::noteChange(ok ? p.c_str() : nullptr);
	navGameNoteChange(ok ? p.c_str() : nullptr);
	gamePreviewNoteChange(ok ? p.c_str() : nullptr);
	themePackNoteChange(ok ? p.c_str() : nullptr);   // a theme's or a colour table's file (or unknown): the prepared theme goes
	errno = savedErrno;
}

#ifdef HOME_GUEST
// Home (the guest build) writes nothing: the card belongs to the paused game's
// session and the SD service reads only (hgSd.c). Every write the menu can make
// comes through these wrappers, so each is refused here, before the file system
// sees it - a write refused only at the sector (my_sd.c) would leave the file
// system's cached sectors and directory changed for the rest of the session.
// The answer is a read-only card's (EROFS); no listing hears of a change, since
// none happened. Every caller already takes a failed open, remove, rename,
// mkdir or attribute change as a failed save.
int refused(struct _reent *r) {
	if (r) r->_errno = EROFS;
	else errno = EROFS;
	return -1;
}
#endif

} // namespace

int __wrap__open_r(struct _reent *r, const char *path, int flags, int mode) {
#ifdef HOME_GUEST
	if (NavListingCache::openChangesListing(flags) && HG_WRITE_VALUE(false, true)) return refused(r);
#endif
	if (!NavListingCache::openChangesListing(flags) && NavKeptNames::absent(path)) { if (r) r->_errno = ENOENT; return -1; }
	int fd;
	{ const NavFreeMark kept(path, flags); fd = __real__open_r(r, path, flags, mode); }
	if (NavListingCache::openChangesListing(flags)) {
		const int savedErrno = r ? r->_errno : 0;
		changed(path, NavListingCache::Change::Write);
		if (r) r->_errno = savedErrno;
	}
	return fd;
}

// "Is it there", and how large (access, stat): changes nothing, but one that is certainly not there need not be looked for.
int __wrap__stat_r(struct _reent *r, const char *path, struct stat *st) {
	if (NavKeptNames::absent(path)) { if (r) r->_errno = ENOENT; return -1; }
	return __real__stat_r(r, path, st);
}

int __wrap__unlink_r(struct _reent *r, const char *path) {
#ifdef HOME_GUEST
	if (HG_WRITE_VALUE(false, true)) return refused(r);
#endif
	const int result = __real__unlink_r(r, path);
	const int savedErrno = r ? r->_errno : 0;
	changed(path, NavListingCache::Change::Remove);
	if (r) r->_errno = savedErrno;
	return result;
}

int __wrap__rename_r(struct _reent *r, const char *from, const char *to) {
#ifdef HOME_GUEST
	if (HG_WRITE_VALUE(false, true)) return refused(r);
#endif
	const int result = __real__rename_r(r, from, to);
	const int savedErrno = r ? r->_errno : 0;
	changed(from, NavListingCache::Change::Rename);
	changed(to, NavListingCache::Change::Rename);
	if (r) r->_errno = savedErrno;
	return result;
}

int __wrap__rmdir_r(struct _reent *r, const char *path) {
#ifdef HOME_GUEST
	if (HG_WRITE_VALUE(false, true)) return refused(r);
#endif
	const int result = __real__rmdir_r(r, path);
	const int savedErrno = r ? r->_errno : 0;
	changed(path, NavListingCache::Change::RemoveDir);
	if (r) r->_errno = savedErrno;
	return result;
}

int __wrap_rmdir(const char *path) {
#ifdef HOME_GUEST
	if (HG_WRITE_VALUE(false, true)) return refused(nullptr);
#endif
	const int result = __real_rmdir(path);
	changed(path, NavListingCache::Change::RemoveDir);
	return result;
}

int __wrap_mkdir(const char *path, mode_t mode) {
#ifdef HOME_GUEST
	if (HG_WRITE_VALUE(false, true)) return refused(nullptr);
#endif
	const int result = __real_mkdir(path, mode);
	changed(path, NavListingCache::Change::MakeDir);
	return result;
}

int __wrap_FAT_setAttr(const char *path, unsigned attr) {
#ifdef HOME_GUEST
	if (HG_WRITE_VALUE(false, true)) return refused(nullptr);
#endif
	const int result = __real_FAT_setAttr(path, attr);
	changed(path, NavListingCache::Change::Attr);
	return result;
}
