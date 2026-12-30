#include "cardio.h"
#include <cstdarg>
#include <dirent.h>
#include <fcntl.h>
#include <sys/statvfs.h>

extern "C" void __closeAll();
namespace CardIo {
bool on; long readsGood = -1, readsBad = -1, writesGood = -1; long long room = -1; unsigned long reads, writes; long long passed;
std::vector<std::string> gone; std::string unread, unwritten, said;
void start() { __closeAll(); on = true; readsGood = readsBad = writesGood = -1; room = -1; reads = writes = 0; passed = 0; gone.clear(); said.clear(); unread.clear(); unwritten.clear(); }
}
using namespace CardIo;

// The console's memory lies at fixed places here too (whole.cpp). The system's own read() says only "bad address" for a place that
// is not there; on the console the bytes go somewhere.
bool __attribute__((weak)) placeIsGood(const void *, size_t) { return true; }

// The program's own files (nitro:/...) are not the stranger's: whole.cpp makes a small one of each that is asked for.
void __attribute__((weak)) ownFileThere(const char *) {}

extern "C" {
FILE *__real_fopen(const char *, const char *); int __real_fclose(FILE *); size_t __real_fread(void *, size_t, size_t, FILE *);
size_t __real_fwrite(const void *, size_t, size_t, FILE *); int __real_fputc(int, FILE *); int __real_ftruncate(int, off_t);
int __real_remove(const char *); int __real_unlink(const char *); int __real_rename(const char *, const char *); int __real_mkdir(const char *, mode_t);
int __real_stat(const char *, struct stat *); long __real_ftell(FILE *);

static bool nameGood(const char *p) {
	const char *colon = strchr(p, ':');
	for (p = colon ? colon + 1 : p; *p; ++p) if ((unsigned char)*p < 32 || strchr("<>:\"\\|?*", *p)) return false;
	return true;
}
static FILE *g_open[64]; static std::string g_name[64];
static bool isFile(FILE *f, const std::string &name) {
	if (!name.empty()) for (int i = 0; i < 64; ++i) if (g_open[i] == f && g_name[i] == name) return true;
	return false;
}
static bool readFails(FILE *f) {
	if (isFile(f, unread)) { ++reads; return true; }
	const unsigned long n = reads++;
	return readsGood >= 0 && n >= (unsigned long)readsGood && (readsBad < 0 || n < (unsigned long)(readsGood + readsBad));
}
static bool writeFails(FILE *f) { if (isFile(f, unwritten)) { ++writes; return true; } const unsigned long n = writes++; return writesGood >= 0 && n >= (unsigned long)writesGood; }
static size_t takeRoom(FILE *f, size_t bytes) {   // how many of them still go in
	if (room < 0) return bytes;
	struct stat st; fflush(f);
	const long long at = ftell(f), size = fstat(fileno(f), &st) == 0 ? st.st_size : 0;
	const long long more = at + (long long)bytes - size;
	if (more <= 0) return bytes;
	if (more <= room) { room -= more; return bytes; }
	if (at > size) return 0;                       // the hole in front does not go in
	const size_t some = size - at + room; room = 0;
	return some;
}

static FILE *noted(FILE *f, const char *path) {
	if (f) for (int i = 0; i < 64; ++i) if (!g_open[i]) { g_open[i] = f; g_name[i] = path; return f; }
	if (f) Card::fault("64 files open");
	return f;
}
void __closeAll() { for (FILE *&o : g_open) if (o) { __real_fclose(o); o = nullptr; } }   // a start that ended in the middle
FILE *__wrap_fopen(const char *path, const char *mode) {
	if (!on) return __real_fopen(path, mode);
	if (!path) Card::fault("fopen without a name");
	if (!strncmp(path, "nitro:/", 7)) { ownFileThere(path); return noted(__real_fopen(path, mode), path); }
	struct stat st;
	const bool there = __real_stat(path, &st) == 0, writes = strpbrk(mode, "wa+") != nullptr;
	if (there && S_ISDIR(st.st_mode)) { errno = EISDIR; return nullptr; }
	if (!nameGood(path)) { errno = EINVAL; return nullptr; }
	if (there && writes && !(st.st_mode & 0200)) { errno = EROFS; return nullptr; }
	if (!there && writes && room == 0) { errno = ENOSPC; return nullptr; }
	return noted(__real_fopen(path, mode), path);
}
// newlib knows a file that is closed already, and does nothing
int __wrap_fclose(FILE *f) {
	if (!on) return __real_fclose(f);
	for (FILE *&o : g_open) if (o == f && f) { o = nullptr; return __real_fclose(f); }
	return 0;
}
size_t __wrap_fread(void *to, size_t each, size_t n, FILE *f) {
	if (!on) return __real_fread(to, each, n, f);
	if (!f) Card::fault("fread from no file");
	if (n && each > SIZE_MAX / n) Card::fault("fread of more than there is");
	if (!placeIsGood(to, each * n)) Card::fault("fread to a place that is not for it");
	if (readFails(f)) { errno = EIO; return 0; }
	const size_t got = __real_fread(to, each, n, f);
	passed += got * each;
	return got;
}
char *__wrap_fgets(char *to, int n, FILE *f) {
	extern char *__real_fgets(char *, int, FILE *);
	if (!on) return __real_fgets(to, n, f);
	if (!f) Card::fault("fgets from no file");
	const long at = __real_ftell(f);
	char *const got = readFails(f) ? nullptr : __real_fgets(to, n, f);
	if (got) { passed += __real_ftell(f) - at; if (at / 512 == __real_ftell(f) / 512) --reads; }   // (the library fetches 512 at once)
	return got;
}
int __wrap_fgetc(FILE *f) { extern int __real_fgetc(FILE *); if (on && !f) Card::fault("fgetc from no file"); if (on) ++passed; return __real_fgetc(f); }
size_t __wrap_fwrite(const void *from, size_t each, size_t n, FILE *f) {
	if (!on) return __real_fwrite(from, each, n, f);
	if (!f) Card::fault("fwrite to no file");
	if (writeFails(f)) { errno = EIO; return 0; }
	const size_t bytes = takeRoom(f, each * n);
	const size_t done = __real_fwrite(from, 1, bytes, f);
	return each ? done / each : 0;
}
int __wrap_fputc(int c, FILE *f) {
	if (!on) return __real_fputc(c, f);
	if (!f) Card::fault("fputc to no file");
	if (writeFails(f) || takeRoom(f, 1) != 1) { errno = ENOSPC; return EOF; }
	return __real_fputc(c, f);
}
int __wrap_fseek(FILE *f, long at, int from) { extern int __real_fseek(FILE *, long, int); if (on && !f) Card::fault("fseek in no file"); return __real_fseek(f, at, from); }
long __wrap_ftell(FILE *f) { if (on && !f) Card::fault("ftell of no file"); return __real_ftell(f); }
int __wrap_fileno(FILE *f) { extern int __real_fileno(FILE *); if (on && !f) Card::fault("fileno of no file"); return __real_fileno(f); }
int __wrap_ftruncate(int file, off_t size) {
	struct stat st;
	if (on && room >= 0 && fstat(file, &st) == 0 && size > st.st_size) {
		if (size - st.st_size > room) { errno = ENOSPC; return -1; }
		room -= size - st.st_size;
	}
	return __real_ftruncate(file, size);
}
int __wrap_stat(const char *path, struct stat *st) {
	if (on && !path) Card::fault("stat without a name");
	const int r = __real_stat(path, st);
	if (on && r == 0 && S_ISREG(st->st_mode) && st->st_size == 0) st->st_ino = 0;
	return r;
}
int __wrap_statvfs(const char *path, struct statvfs *st) {
	extern int __real_statvfs(const char *, struct statvfs *);
	const int r = __real_statvfs(path, st);
	if (on && r == 0) { st->f_bsize = st->f_frsize = 0x8000; st->f_bfree = st->f_bavail = room < 0 ? 0x10000 : room / 0x8000; }   // (enough: 2 GB)
	return r;
}
int __wrap_remove(const char *path) { if (on) gone.push_back(path); return __real_remove(path); }
int __wrap_unlink(const char *path) { if (on) gone.push_back(path); return __real_unlink(path); }
int __wrap_rename(const char *from, const char *to) {
	struct stat st;
	if (on && __real_stat(to, &st) == 0) { errno = EEXIST; return -1; }   // the card library never puts one over another
	if (on) gone.push_back(from);
	return __real_rename(from, to);
}
int __wrap_mkdir(const char *path, mode_t mode) {
	if (on && room == 0) { errno = ENOSPC; return -1; }
	return __real_mkdir(path, mode);
}
long __getline(char **line, size_t *size, FILE *f) {
	if (!f) Card::fault("getline from no file");
	if (!*line || *size < 4) { char *p = (char *)Card::again(*line, 128); if (!p) return -1; *line = p; *size = 128; }
	size_t n = 0;
	if (readFails(f)) return -1;
	for (int c; (c = getc(f)) != EOF;) {
		if (n + 2 > *size) { char *p = (char *)Card::again(*line, *size * 2); if (!p) return -1; *line = p; *size *= 2; }
		(*line)[n++] = c;
		if (c == '\n') break;
	}
	(*line)[n] = 0;
	return n ? (long)n : -1;
}
// The console's text screen: not here. The kit's own words come while it is off.
int __wrap_printf(const char *how, ...) {
	va_list a; va_start(a, how);
	char text[1024]; const int n = on ? vsnprintf(text, sizeof text, how, a) : vfprintf(stdout, how, a);
	va_end(a);
	if (on) said += text;
	return n;
}
int __wrap_puts(const char *text) { if (on) { said += text; said += '\n'; return 0; } return fprintf(stdout, "%s\n", text); }
int __wrap_putchar(int c) { if (on) { said += char(c); return c; } return __real_fputc(c, stdout); }
}
