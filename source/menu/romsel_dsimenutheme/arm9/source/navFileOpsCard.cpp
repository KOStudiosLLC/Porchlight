#include "navFileOpsCard.h"
#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <fcntl.h>
#include <limits>
#include <sys/stat.h>
#include <unistd.h>
#include "common/firmFile.h"
#include "common/homeGuestFixed.h"
#ifdef ARM9
#include <fat.h>
#include "common/systemdetails.h"
#include "navDirWalk.h"
#include "navTestFault.h"
#endif

namespace NavFileOps {
namespace {
// Home writes once its game is closed (HOME_WRITES, hgSdMayWrite()); info, list and read are always there.
#define cardWritesAllowed HG_WRITE_VALUE(true, false)
Err error(int e) {
 switch (e) {
 case EEXIST: return Err::Exists;
 case ENOENT: return Err::Missing;
 case ENOTEMPTY: return Err::NotEmpty;
 case ENOSPC: return Err::Full;
 case EACCES: case EPERM: case EROFS: return Err::Locked;
 default: return Err::Failed;
 }
}
Err result(int rc) { return rc == 0 ? Err::Ok : error(errno); }
// A new name in a folder. FatFs answers FR_DENIED, which its table makes EACCES, when no cluster is left for it: nothing
// else is denied to a name that is not there yet (a card that may not be written to is EROFS). A folder or file marked
// read-only is never called a full card all the same.
Err named(int rc, const std::string &name, const std::string &from = {}) {
 const int e = errno;
 if (rc == 0 || e != EACCES) return rc == 0 ? Err::Ok : error(e);
#ifdef ARM9
 if (FAT_getAttr(name.c_str()) >= 0) return Err::Locked;   // it is there after all, and read-only (f_open)
 for (const std::string &p : {parentOf(name), from}) {
  const int attr = p.empty() || isRoot(p) ? 0 : FAT_getAttr(p.c_str());
  if (attr < 0 || (attr & ATTR_READONLY)) return Err::Locked;
 }
 return Err::Full;
#else
 (void)name; (void)from;
 return error(e);
#endif
}
}
bool CardIo::info(const std::string &p, Info &out) {
 out = Info();
 struct stat st;
 if (stat(p.c_str(), &st) != 0) return errno == ENOENT;
 out.exists = true;
 out.dir = S_ISDIR(st.st_mode);
 out.size = st.st_size;
 out.id = static_cast<uint32_t>(st.st_ino);
#ifdef ARM9
 const int attr = FAT_getAttr(p.c_str());
 if (attr < 0) return false;
 out.hidden = (attr & ATTR_HIDDEN) != 0;
#endif
 return true;
}
bool CardIo::list(const std::string &p, std::vector<DirEntry> &out) {
 out.clear();
 DIR *dir = opendir(p.c_str());
 if (!dir) return false;
 bool ok = true;
#ifdef ARM9
 // The hidden bit comes with the name where the row's own reading has shown it can be
 // trusted (navDirWalk.h); asked for by name, each entry walks the folder from its start.
 NavDirWalk walk(dir, false);
#endif
 for (;;) {
  errno = 0;
#ifdef ARM9
  NavDirWalk::Extra said;
  dirent *entry = walk.next(said);
#else
  dirent *entry = readdir(dir);
#endif
  if (!entry) { ok = errno == 0; break; }
  const std::string name = entry->d_name;
  if (name == "." || name == "..") continue;
#ifdef ARM9
  if (said.known) { out.push_back({name, entry->d_type == DT_DIR, (said.attrs & ATTR_HIDDEN) != 0}); continue; }
#endif
  Info st;
  if (!info(join(p, name), st) || !st.exists) { ok = false; break; }
  out.push_back({name, st.dir, st.hidden});
 }
 if (closedir(dir) != 0) ok = false;
 return ok;
}
bool CardIo::read(const std::string &p, std::string &bytes) { return readWhole(p.c_str(), bytes); }
bool CardIo::freeBytes(uint64_t &out) {
 // Not asked: the number the card keeps can be wrong, and the true one is a walk through the whole FAT while the player
 // waits. A change that finds no room is undone, or done without its notes (navFileOps.h, notesSettled).
 out = std::numeric_limits<uint64_t>::max();
 return true;
}
Err CardIo::makeDir(const std::string &p) {
 if (!cardWritesAllowed) return Err::Locked;
 return named(mkdir(p.c_str(), 0777), p);
}
Err CardIo::removeDir(const std::string &p) {
 if (!cardWritesAllowed) return Err::Locked;
 return result(rmdir(p.c_str()));
}
Err CardIo::remove(const std::string &p) {
 if (!cardWritesAllowed) return Err::Locked;
 return result(unlink(p.c_str()));
}
Err CardIo::rename(const std::string &a, const std::string &b) {
 if (!cardWritesAllowed) return Err::Locked;
 // FatFs also enforces no replacement inside f_rename. The check makes the
 // single-writer host probe obey that contract too (not a POSIX race promise).
 Info target;
 if (!info(b, target)) return error(errno);
 if (target.exists) return Err::Exists;
#if defined(ARM9) && NAV_TEST_FAULT == 3
 if (a.find("/_nds/") == std::string::npos) return Err::Failed;
#endif
 return named(::rename(a.c_str(), b.c_str()), b, a);
}
Err CardIo::setHidden(const std::string &p, bool hidden) {
 if (!cardWritesAllowed) return Err::Locked;
#ifdef ARM9
 const int attr = FAT_getAttr(p.c_str());
 if (attr < 0) return error(errno);
 return result(sys().onTheCardToo(p.c_str(), FAT_setAttr(p.c_str(), hidden ? attr | ATTR_HIDDEN : attr & ~ATTR_HIDDEN)));
#else
 (void)p; (void)hidden;
 return Err::Failed; // A host filesystem cannot prove FAT attribute behaviour.
#endif
}
Err CardIo::create(const std::string &p, const std::string &bytes) {
 if (!cardWritesAllowed) return Err::Locked;
 const int fd = open(p.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
 if (fd < 0) return named(-1, p);
 Err e = Err::Ok;
 size_t pos = 0;
 while (pos < bytes.size()) {
  const ssize_t n = write(fd, bytes.data() + pos, bytes.size() - pos);
  if (n < 0 && errno == EINTR) continue;
  if (n <= 0) { e = n < 0 ? error(errno) : Err::Full; break; }   // FatFs on a full card: no error, nothing written
  pos += static_cast<size_t>(n);
 }
 firmPath(p.c_str());
 if (fsync(fd) != 0 && e == Err::Ok) e = error(errno);
 if (close(fd) != 0 && e == Err::Ok) e = error(errno);
 return e;
}
Err CardIo::overwrite(const std::string &p, uint32_t offset, const std::string &bytes) {
 if (!cardWritesAllowed) return Err::Locked;
 FILE *f = fopen(p.c_str(), "r+b");
 if (!f) return error(errno);
 Err e = Err::Ok;
 if (fseek(f, offset, SEEK_SET) != 0) e = error(errno);
 errno = 0;   // a full card writes nothing and names no error (as in create above)
 if (e == Err::Ok && fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) e = errno ? error(errno) : Err::Full;
 if (fflush(f) != 0 && e == Err::Ok) e = errno ? error(errno) : Err::Full;
 if (fsync(fileno(f)) != 0 && e == Err::Ok) e = error(errno);
 if (fclose(f) != 0 && e == Err::Ok) e = error(errno);
 return e;
}
}
