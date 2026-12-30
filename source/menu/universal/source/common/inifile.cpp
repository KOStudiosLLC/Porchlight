/*
	inifile.cpp
	Copyright (C) 2007 Acekard, www.acekard.com
	Copyright (C) 2007-2009 somebody
	Copyright (C) 2009 yellow wood goblin

	This program is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 3 of the License, or
	(at your option) any later version.

	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

#include "common/inifile.h"
#include "common/stringtool.h"
#include "common/firmFile.h"
#include "common/homeGuestFixed.h"

// The copy beside (keepIniCopy): wherever this program writes, so in a Home that writes to the card as well.
#if !defined(HOME_GUEST) || HOME_WRITES
#define INI_COPY 1
#endif

#include <sys/stat.h>
#include <errno.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <stdint.h>
#include <unistd.h>
#include <algorithm>

// Standalone INI users have no store. Menu links replace these weak defaults
// with the shared options implementation; no undefined weak import is needed.
__attribute__((weak, noinline)) bool homeSettingsOverlay(CIniFile &, const std::string &) { return false; }
__attribute__((weak, noinline)) int homeSettingsSave(CIniFile &, const std::string &) { return -1; }

bool gbar2Fix = false;

// Some other file with the name of an .ini, a film or a list of a million lines, would take all of the memory, and that is the
// end of the program at every start. Our own are not a tenth of this. What is too large counts as one that cannot be read.
static const long iniLargest = 512 * 1024;
static const size_t iniMostLines = 16384;
static const size_t iniMostNames = 1024 * 1024;   // bytes in the index: 5000 games of 200 letters

static void trimString(std::string &str)
{
	size_t first = str.find_first_not_of(" \t"), last;
	if (first == str.npos) {
		str = "";
	} else {
		last = str.find_last_not_of(" \t");
		if (first > 0 || (last + 1) < str.length())
			str = str.substr(first, last - first + 1);
	}
}

#if INI_COPY
enum class IniRecovery { Checked, Waiting, Unknown };
static IniRecovery finishIniCopy(const std::string &path);
#endif

CIniFile::CIniFile()
{
	m_bLastResult = false;
	m_bModified = false;
	m_bReadOnly = false;
}

CIniFile::CIniFile(const std::string &filename)
{
	m_sFileName = filename;
	m_bLastResult = false;
	m_bModified = false;
	m_bReadOnly = false;
	LoadIniFile(m_sFileName);
}

CIniFile::~CIniFile()
{
	if (m_FileContainer.size() > 0) {
		m_FileContainer.clear();
	}
}

void CIniFile::SetString(const std::string &Section, const std::string &Item, const std::string &Value)
{
	if (GetFileString(Section, Item) != Value) {
		SetFileString(Section, Item, Value);
		m_bModified = true;
	}
}

void CIniFile::SetInt(const std::string &Section, const std::string &Item, int Value)
{
	std::string strtemp = formatString("%d", Value);

	if (GetFileString(Section, Item) != strtemp) {
		SetFileString(Section, Item, strtemp);
		m_bModified = true;
	}
}

std::string CIniFile::GetString(const std::string &Section, const std::string &Item)
{
	return GetFileString(Section, Item);
}

std::string CIniFile::GetString(const std::string &Section, const std::string &Item, const std::string &DefaultValue)
{
	std::string temp = GetString(Section, Item);
	if (!m_bLastResult) {
		SetString(Section, Item, DefaultValue);
		temp = DefaultValue;
	}
	return temp;
}

void CIniFile::GetStringVector(const std::string &Section, const std::string &Item, std::vector<std::string> &strings, char delimiter)
{
	const std::string strValue = GetFileString(Section, Item);
	strings.clear();
	for (size_t at = 0; at < strValue.length() && strings.size() < iniMostLines;) {
		const size_t pos = std::min(strValue.find(delimiter, at), strValue.length());
		if (pos > at) {
			strings.push_back(strValue.substr(at, pos - at));
		}
		at = pos + 1;
	}
}

void CIniFile::SetStringVector(const std::string &Section, const std::string &Item, std::vector<std::string> &strings, char delimiter)
{
	std::string strValue;
	for (size_t ii = 0; ii < strings.size(); ++ii) {
		if (ii)
			strValue += delimiter;
		strValue += strings[ii];
	}
	SetString(Section, Item, strValue);
}

int CIniFile::GetInt(const std::string &Section, const std::string &Item)
{
	std::string value = GetFileString(Section, Item);
	if (value.size() > 2 && '0' == value[0] && ('x' == value[1] || 'X' == value[1]))
		return strtol(value.c_str(), NULL, 16);
	else
		return strtol(value.c_str(), NULL, 10);
}

bool CIniFile::HasItem(const std::string &Section, const std::string &Item)
{
	// GetFileString resets m_bLastResult and sets it true only on an exact item
	// match, and it never calls SetInt/SetString - so this probe cannot pollute
	// the container the way the defaulting GetInt does.
	GetFileString(Section, Item);
	return m_bLastResult;
}

int CIniFile::GetInt(const std::string &Section, const std::string &Item, int DefaultValue)
{
	int temp;
	temp = GetInt(Section, Item);
	if (!m_bLastResult) {
		SetInt(Section, Item, DefaultValue);
		temp = DefaultValue;
	}
	return temp;
}

// Only create after the open and a separate lookup both say the name is
// missing. An I/O error on an existing file must not turn into a truncation.
static bool iniMissing(const char *path)
{
	struct stat st;
	return errno == ENOENT && stat(path, &st) != 0 && errno == ENOENT;
}

static bool iniMemory(size_t bytes)
{
	void *volatile p = malloc(bytes);   // volatile: asked for and given back is else left out
	free(p);
	return p != NULL;
}
static bool iniFits(FILE *f)
{
	if (fseek(f, 0, SEEK_END) != 0) return false;
	const long size = ftell(f);
	if (fseek(f, 0, SEEK_SET) != 0 || size < 0 || size > iniLargest) return false;
	return size <= 0x8000 || iniMemory(3 * size + 8192);   // the string grows by doubling
}
static bool iniLinesFit(size_t lines, size_t bytes)
{
	return lines <= iniMostLines && ((lines <= 1000 && bytes <= 0x8000) || iniMemory(lines * 160 + 3 * bytes));   // the lines, and the index over them
}

bool CIniFile::LoadIniFile(const std::string &FileName)
{
	//dbg_printf("load %s\n",FileName.c_str());
	if (FileName != "")
		m_sFileName = FileName;

	// ENOENT, and stat() says so too: there is no such file. Any other answer is asked again, and is never "an empty file".
	m_bUnread = false;
#if INI_COPY
	// If the card could not tell us which file needs repair, the bytes
	// we read now might be stale. A later save must not undo the repair.
	IniRecovery state = IniRecovery::Unknown;
	for (int i = 0; i < 3 && state == IniRecovery::Unknown; ++i)
		state = finishIniCopy(FileName);
	m_bUnread = state != IniRecovery::Checked;
	if (state == IniRecovery::Waiting) {
		return false;
	}
#endif
	FILE *f = NULL;
	for (int i = 0; i < 3 && !f; ++i) {
		errno = 0;
		f = fopen(FileName.c_str(), "rb");
		if (f || FileName.empty() || iniMissing(FileName.c_str())) break;
		if (i == 2) m_bUnread = true;
	}

	if (NULL == f) {
        CIniFile recordOnly;
        const bool overlaid = homeSettingsOverlay(recordOnly, FileName);
        if (overlaid) {
            m_FileContainer.swap(recordOnly.m_FileContainer);
            IndexChanged();
            m_bModified = false;
        }
        return overlaid;
    }

	// The whole file in a few reads, then the lines freadLine() gave one byte
	// at a time: split at '\r' and '\n', a UTF-8 BOM skipped, trimmed, blank
	// lines and ';' '/' '!' comments dropped. (A byte per fread took most of
	// the menu's start-up: the language file alone is tens of thousands of
	// them, each through the C library's stream lock.)
	// Each read goes straight into the string. A 4 KiB buffer on the stack here
	// overflowed the menu's 13.8 KiB main stack when two loads nest (Details >
	// Options: the per-game file, then the settings store's own load), and the
	// overflow landed on the thread tables that sit just below the stack.
	std::string bytes;
	const bool room = iniFits(f);
	if (room) {
		const size_t step = 4096;
		size_t got;
		do {
			const size_t had = bytes.size();
			bytes.resize(had + step);
			got = fread(&bytes[had], 1, step, f);
			bytes.resize(had + got);
		} while (got > 0);
	}
	m_bUnread = m_bUnread || !room || ferror(f) != 0;
	fclose(f);

	size_t at = 0;
	if (bytes.size() >= 3 && (unsigned char)bytes[0] == 0xef && (unsigned char)bytes[1] == 0xbb &&
	    (unsigned char)bytes[2] == 0xbf)
		at = 3;

	std::string strline("");
	m_FileContainer.clear();

	size_t count = 0;
	for (const char c : bytes) count += c == '\n' || c == '\r';
	if (!iniLinesFit(count, bytes.size())) {
		m_bUnread = true;
		bytes.clear();
	}
	const size_t end = bytes.size();
	while (at < end) {
		size_t stop = at;
		while (stop < end && bytes[stop] != '\n' && bytes[stop] != '\r')
			++stop;
		strline.assign(bytes, at, stop - at);
		at = stop < end ? stop + 1 : stop;
		trimString(strline);
		if (strline != "" && ';' != strline[0] && '/' != strline[0] && '!' != strline[0])
			m_FileContainer.push_back(strline);
	}

	m_bLastResult = false;
	m_bModified = false;
	IndexChanged();
    homeSettingsOverlay(*this, FileName);
    m_bModified = false;

	return true;
}

bool CIniFile::SaveIniFileModified(const std::string &FileName)
{
	if (m_bModified == true) {
		return SaveIniFile(FileName);
	}

	return true;
}

// Closes a file a save has written and says whether all of it got out.
// fclose() makes the last write - the buffered tail and, on FAT, the directory
// entry - and a card that refuses it has not been saved to, whatever a read
// through the cache says afterwards. An earlier buffered write that failed is
// not reported again by fclose(), so the stream's error flag is asked first.
static bool closeWritten(FILE *f)
{
	const bool clean = !ferror(f);
	return fclose(f) == 0 && clean;
}

static uint32_t crcAdd(uint32_t crc, const void *data, size_t n)
{
	static const uint32_t quarter[16] = {
		0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
		0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c };
	for (const uint8_t *p = (const uint8_t *)data; n--; ++p) {
		crc = (crc >> 4) ^ quarter[(crc ^ *p) & 15];
		crc = (crc >> 4) ^ quarter[(crc ^ (*p >> 4)) & 15];
	}
	return crc;
}

// How many bytes that is; without a file only counted, and summed into crc or put behind text if asked.
static long writeIniLines(FILE *f, std::vector<std::string> &lines, uint32_t *crc = NULL, std::string *text = NULL)
{
	const long eol = 2 - gbar2Fix;
	const char *const end = gbar2Fix ? "\n" : "\r\n";
	long bytes = 0;
	for (size_t ii = 0; ii < lines.size(); ii++) {
		std::string &strline = lines[ii];
		size_t notSpace = strline.find_first_not_of(' ');
		strline = strline.substr(notSpace);
		if (strline.find('[') == 0 && ii > 0) {
			if (!lines[ii - 1].empty() && lines[ii - 1] != "") {
				if (f) fwrite(end, 1, eol, f);
				if (crc) *crc = crcAdd(*crc, end, eol);
				if (text) text->append(end);
				bytes += eol;
			}
		}
		if (!strline.empty() && strline != "") {
			if (f) {
				fwrite(strline.c_str(), 1, strline.length(), f);
				fwrite(end, 1, eol, f);
			}
			if (crc) *crc = crcAdd(crcAdd(*crc, strline.data(), strline.length()), end, eol);
			if (text) text->append(strline).append(end);
			bytes += strline.length() + eol;
		}
	}
	return bytes;
}

std::string CIniFile::Text()
{
	std::string text;
	writeIniLines(NULL, m_FileContainer, NULL, &text);
	return text;
}

// A file that has to get longer gets longer first, while every line of it still stands: on a card without room the lines at
// its end would be gone otherwise. False: no room, and it is what it was.
static bool makeRoom(FILE *f, const char *path, long need)
{
	if (fseek(f, 0, SEEK_END) != 0) return false;
	const long old = ftell(f);
	if (old < 0) return false;
	for (long n = old; n < need; ++n) fputc('\n', f);
	bool made = true;
	if (need > old) {
		made = fflush(f) == 0 && !ferror(f) && fseek(f, 0, SEEK_END) == 0 && ftell(f) == need;
		if (!made) {
			clearerr(f);
			ftruncate(fileno(f), old);
		} else {
			firmFile(f, path);
		}
	}
	return made && fseek(f, 0, SEEK_SET) == 0;
}

#if INI_COPY
// The power goes in the middle of a save: the whole new text is first written into ONE file beside, the copy, with its
// checksum; then the real file is rewritten where it stands; then the copy is struck out. Before the copy is whole the real
// file is untouched; after that the next program that reads or saves an .ini on this card finishes the save from it.
// Not by renaming: between two renames there is no settings.ini, and the title program takes that for a first start and saves
// the defaults (title main.cpp) - an older one, that knows no second name, is on many cards. So the real file is never away,
// and as the copy keeps its room this works on a full card and looks for no free cluster (SaveIniFile, below).
struct IniCopyHead { char magic[4]; uint32_t pathBytes, textBytes, crc; };
static const char iniCopyMagic[4] = {'I', 'N', 'I', 'C'};
static bool iniCopySeen[2];   // sd, fat: what a cut left there has been looked at since this program started

// 0 sd, 1 fat, -1 neither (a file in the program itself, a computer): saved as ever.
static int iniCard(const std::string &path) { return path.compare(0, 4, "sd:/") == 0 ? 0 : path.compare(0, 5, "fat:/") == 0 ? 1 : -1; }
static const char *iniCopyPath(int card) { return card ? "fat:/_nds/TWiLightMenu/ini-save.jnl" : "sd:/_nds/TWiLightMenu/ini-save.jnl"; }
static const char *iniBadPath(int card) { return card ? "fat:/_nds/TWiLightMenu/ini-save.bad" : "sd:/_nds/TWiLightMenu/ini-save.bad"; }

static bool iniFolder(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}
static bool iniLocked(const char *path, bool open)   // read-only? open: and not any more
{
#ifdef FIRM_FILES
	const int attr = FAT_getAttr(path);
	return attr >= 0 && (attr & 0x11) == 1 && (!open || FAT_setAttr(path, attr & ~1) == 0);
#else
	return false;
#endif
}
// The copy, to write in it. It is ours, so on a card that was copied with everything read-only it is made writable.
static FILE *openIniCopy(int card)
{
	errno = 0;
	FILE *f = fopen(iniCopyPath(card), "r+b");
	if (NULL == f && errno != ENOENT && iniLocked(iniCopyPath(card), true)) f = fopen(iniCopyPath(card), "r+b");
	return f;
}

// True: no copy stands there any more.
static bool strikeIniCopy(int card)
{
	FILE *f = openIniCopy(card);
	if (NULL == f) return iniMissing(iniCopyPath(card)) || iniFolder(iniCopyPath(card));
	if (fgetc(f) == EOF && !ferror(f)) return fclose(f) == 0;   // made on a full card: nothing in it, and no room to write that
	fseek(f, 0, SEEK_SET);
	fwrite("\0\0\0\0", 1, 4, f);
	return closeWritten(f);
}

// Reserve the recovery space before extending or overwriting any part of the
// old file. A full card can still use the space the previous copy kept.
static bool keepIniCopy(int card, const std::string &path, std::vector<std::string> &lines, FILE *target = NULL)
{
	// No room for the copy, or no folder for it (another firmware's card): saved without one, and no older one may stand. Else a
	// full card starts no game any more.
	const auto without = [&] { return strikeIniCopy(card) && (!target || makeRoom(target, path.c_str(), writeIniLines(NULL, lines))); };
	FILE *f = openIniCopy(card);
	if (NULL == f) {
		if (!iniMissing(iniCopyPath(card))) {
			// Somebody's folder has its name and stays: without a copy then, or no setting on this card could ever be saved.
			return iniFolder(iniCopyPath(card)) && (!target || makeRoom(target, path.c_str(), writeIniLines(NULL, lines)));
		}
		f = fopen(iniCopyPath(card), "wb");
	}
	if (NULL == f) return without();
	IniCopyHead head;
	memcpy(head.magic, iniCopyMagic, 4);
	head.pathBytes = path.length();
	head.crc = crcAdd(~0u, path.data(), path.length());
	head.textBytes = writeIniLines(NULL, lines, &head.crc);
	const bool room = makeRoom(f, iniCopyPath(card), sizeof head + head.pathBytes + head.textBytes) &&
	                  (!target || makeRoom(target, path.c_str(), head.textBytes));
	if (room) {
		fwrite(&head, 1, sizeof head, f);
		fwrite(path.data(), 1, path.length(), f);
		writeIniLines(f, lines);
	}
	return (closeWritten(f) && room) || without();
}

static bool iniReads(const char *path)   // to its end, now
{
	char part[256];
	FILE *f = fopen(path, "rb");
	if (NULL == f) return true;   // that is another trouble
	while (fread(part, 1, sizeof part, f) == sizeof part) {}
	const bool read = !ferror(f);
	fclose(f);
	return read;
}

// Bytes on from where both files stand; without a second one only summed.
static bool passIniCopy(FILE *from, FILE *to, uint32_t bytes, uint32_t *crc)
{
	std::string part(512, '\0');
	while (bytes) {
		const size_t n = bytes < part.size() ? bytes : part.size();
		if (fread(&part[0], 1, n, from) != n) return false;
		if (crc) *crc = crcAdd(*crc, part.data(), n);
		if (to && fwrite(part.data(), 1, n, to) != n) return false;
		bytes -= n;
	}
	return true;
}

// A checked copy takes precedence until its own file has been repaired.
// Other files may still be read, but must not reuse the one recovery slot.
// Only a card that gives an error is waited for. What stays as it is (the file is read-only, a folder has its name, the card
// is full) ends the copy: else nothing on this card could be saved again, and that file not even read.
static IniRecovery finishIniCopy(const std::string &path)
{
	HG_UNWRITTEN_RETURN(IniRecovery::Checked);   // Home, and the card is not its own: not looked at either, so that it is finished once it is
	const int card = iniCard(path);
	if (card < 0 || iniCopySeen[card]) return IniRecovery::Checked;
	errno = 0;
	FILE *f = fopen(iniCopyPath(card), "rb");
	if (NULL == f) {
		iniCopySeen[card] = iniMissing(iniCopyPath(card)) || iniFolder(iniCopyPath(card));
		return iniCopySeen[card] ? IniRecovery::Checked : IniRecovery::Unknown;
	}
	IniCopyHead head;
	std::string name;
	uint32_t crc = ~0u;
	bool whole = fread(&head, 1, sizeof head, f) == sizeof head && memcmp(head.magic, iniCopyMagic, 4) == 0 &&
	             head.pathBytes > 0 && head.pathBytes < 1024;
	if (whole) {
		name.resize(head.pathBytes);
		whole = fread(&name[0], 1, head.pathBytes, f) == head.pathBytes;
		crc = crcAdd(crc, name.data(), name.length());
		whole = whole && passIniCopy(f, NULL, head.textBytes, &crc) && crc == head.crc && iniCard(name) == card;
	}
	bool done = false;
	if (whole) {
		errno = 0;
		FILE *to = fopen(name.c_str(), "r+b");
		if (NULL == to) {
			done = iniMissing(name.c_str()) || iniFolder(name.c_str()) || iniLocked(name.c_str(), false);   // taken away since: it stays away
		} else if (!makeRoom(to, name.c_str(), head.textBytes)) {
			done = errno != EIO && errno != ENODEV && errno != EROFS;
			fclose(to);
		} else {
			done = fseek(f, sizeof head + head.pathBytes, SEEK_SET) == 0 &&
			       passIniCopy(f, to, head.textBytes, NULL) && fflush(to) == 0 && ftruncate(fileno(to), head.textBytes) == 0;
			done = closeWritten(to) && done;
		}
	}
	bool read = !ferror(f);
	if (fclose(f)) return IniRecovery::Unknown;
	// The card is there and the copy can never be read: out of the way with it, its bad place stays taken.
	if (!read && !iniReads(iniCopyPath(card)) && !iniReads(iniCopyPath(card))) read = rename(iniCopyPath(card), iniBadPath(card)) == 0;
	if (!read) return IniRecovery::Unknown;
	iniCopySeen[card] = !whole || (done && strikeIniCopy(card));
	if (whole && !done && !strcasecmp(name.c_str(), path.c_str())) return IniRecovery::Waiting;
	return IniRecovery::Checked;
}
#endif

bool CIniFile::SaveIniFile(const std::string &FileName)
{
	if (FileName != "")
		m_sFileName = FileName;
	if (m_bUnread) return false;

#if INI_COPY
    if (homeSettingsSave(*this, m_sFileName) == 0) return false;
	finishIniCopy(m_sFileName);
	const int device = iniCard(m_sFileName);
	if (device >= 0 && !iniCopySeen[device]) return false;
#endif

	// An existing file is rewritten IN PLACE and then cut to length; it is
	// never reopened "wb". The FAT driver this is linked against (devkitPro
	// libdvm over FatFs) frees a truncated file's clusters and REWINDS the
	// volume's next-free-cluster hint to them (ff.c f_open, "Reuse the
	// cluster hole"; confirmed in the linked libfat.a). The next file that
	// needs a new cluster - the menu's append-only preview.log takes one
	// every 32 KB - then scans the FAT from that early cluster across every
	// used one after it. On a full card that froze the menu for up to 1.9 s
	// after a history or settings save (the test DSi, v59e26: each of the three
	// 1.9 s stalls followed one; extensions with no save between took a
	// frame). "r+b" never truncates, so it never rewinds, and creating a new
	// file "wb" frees nothing, so that does not rewind either.
	errno = 0;
	FILE *f = fopen(m_sFileName.c_str(), "r+b");
	const bool inPlace = NULL != f;
	if (!inPlace) {
		if (!iniMissing(m_sFileName.c_str())) return false;
		f = fopen(m_sFileName.c_str(), "wb");
	}
	if (NULL == f) {
		return false;
	}

#if INI_COPY
	const int card = inPlace ? device : -1;
	// Even a failed close may have left a whole copy. Recheck before reusing it.
	if (card >= 0) iniCopySeen[card] = false;
	if (card >= 0 && !keepIniCopy(card, m_sFileName, m_FileContainer, f)) {
		fclose(f);
		return false;
	}
#else
	const int card = -1;
#endif
	if (inPlace && card < 0 && !makeRoom(f, m_sFileName.c_str(), writeIniLines(NULL, m_FileContainer))) {
		fclose(f);
		return false;
	}
	bool written;
	for (int attempt = 0; ; ++attempt) {
		writeIniLines(f, m_FileContainer);
		if (!inPlace) {
			firmFile(f, m_sFileName.c_str());
			written = closeWritten(f);
			break;
		}
		const long end = ftell(f);
		const bool cut = end >= 0 && fflush(f) == 0 && ftruncate(fileno(f), end) == 0;
		written = closeWritten(f);
		if (cut) break;
		// Retry once, still in place. Opening with "wb" would first publish
		// an empty file if the card stopped accepting writes during the retry.
		if (attempt) return false;
		f = fopen(m_sFileName.c_str(), "r+b");
		if (!f) return false;
	}
	// A save that did not get out is reported as failed, and stays modified
	// so SaveIniFileModified() tries it again.
	if (!written) {
		return false;
	}
#if INI_COPY
	if (card >= 0) iniCopySeen[card] = strikeIniCopy(card);
#endif

	m_bModified = false;

	return true;
}

// The index holds exactly what the linear scan below used to find: the first
// "[Section]" header (any line that starts with '[' and has a ']' after it),
// then within its block - up to the next line starting with '[' that has no
// '=' - the first line whose name (the text before '=', trailing blanks cut)
// is Item.
void CIniFile::IndexBuild()
{
	m_Index.clear();
	m_IndexEnds.clear();
	m_IndexOverlap = false;
	SectionCache first;
	const size_t n = m_FileContainer.size();
	for (size_t ii = 0; ii < n; ++ii) {
		const std::string &strline = m_FileContainer[ii];
		size_t rBracketPos = 0;
		if ('[' == strline[0])
			rBracketPos = strline.find(']');
		if (rBracketPos > 0 && rBracketPos != std::string::npos) {
			first.insert(std::make_pair(strline.substr(1, rBracketPos - 1), ii));
			// A header that is also an item line does not end the block above it,
			// so a line below it can be in two sections' blocks.
			if (strline.find('=') != strline.npos)
				m_IndexOverlap = true;
		}
	}
	// A name is kept for every line of its section, and a line can be in many: in a file made of such lines the names would take
	// all of the memory. Then there is none, and the lines are looked through each time.
	size_t bytes = 0;
	for (SectionCache::const_iterator it = first.begin(); it != first.end() && bytes <= iniMostNames; ++it) {
		size_t ii = it->second + 1;
		for (; ii < n; ++ii) {
			const std::string &strline = m_FileContainer[ii];
			size_t equalsignPos = strline.find('=');
			if (equalsignPos != strline.npos) {
				size_t last = equalsignPos ? strline.find_last_not_of(" \t", equalsignPos - 1) : strline.npos;
				std::string key = it->first;
				key += '\n';
				if (last != strline.npos)
					key.append(strline, 0, last + 1);
				if ((bytes += key.size() + 1) > iniMostNames)
					break;
				m_Index.insert(std::make_pair(key, ii));
			} else if ('[' == strline[0]) {
				break;
			}
		}
		m_IndexEnds.insert(std::make_pair(it->first, ii));
	}
	m_IndexNone = bytes > iniMostNames;
	if (m_IndexNone) {
		m_Index.clear();
		m_IndexEnds.clear();
		m_IndexOverlap = true;
	}
	m_IndexValid = true;
	m_IndexLines = n;
}

bool CIniFile::IndexFind(const std::string &Section, const std::string &Item, size_t &line)
{
	if (!m_IndexValid || m_IndexLines != m_FileContainer.size())
		IndexBuild();
	if (m_IndexNone) {
		bool in = false;
		for (size_t ii = 0; ii < m_FileContainer.size(); ++ii) {
			const std::string &strline = m_FileContainer[ii];
			const size_t equalsignPos = strline.find('=');
			if (in && equalsignPos != strline.npos) {
				const size_t last = equalsignPos ? strline.find_last_not_of(" \t", equalsignPos - 1) : strline.npos;
				if (strline.compare(0, last + 1, Item) == 0) {
					line = ii;
					return true;
				}
			} else if (in && '[' == strline[0]) {
				return false;
			} else if (!in && '[' == strline[0]) {
				const size_t rBracketPos = strline.find(']');
				in = rBracketPos != strline.npos && strline.compare(1, rBracketPos - 1, Section) == 0;
			}
		}
		return false;
	}
	std::string key;
	key.reserve(Section.size() + 1 + Item.size());
	key += Section;
	key += '\n';
	key += Item;
	SectionCache::const_iterator it = m_Index.find(key);
	if (it == m_Index.end())
		return false;
	line = it->second;
	return true;
}

std::string CIniFile::GetFileString(const std::string &Section, const std::string &Item)
{
	m_bLastResult = false;
	size_t ii;
	if (!IndexFind(Section, Item, ii))
		return std::string("");
	const std::string &strline = m_FileContainer[ii];
	size_t first = strline.find_first_not_of(" \t", strline.find('=') + 1);
	m_bLastResult = true;
	if (first == strline.npos)
		return std::string("");
	return strline.substr(first);
}

void CIniFile::SetFileString(const std::string &Section, const std::string &Item, const std::string &Value)
{
	std::string strSection;
	std::string strItem;

	if (m_bReadOnly)
		return;

	// The item's line is known: the scan below would find the same one.
	size_t found;
	if (IndexFind(Section, Item, found)) {
		ReplaceLine(found, Item + (gbar2Fix ? "=" : " = ") + Value);
		return;
	}
	// A new item in a section that exists goes at the end of the section's first
	// block, where the scan below would put it: the index knows that line
	// (blocks cannot overlap here, or the scan decides).
	if (!m_IndexOverlap) {
		SectionCache::const_iterator end = m_IndexEnds.find(Section);
		if (end != m_IndexEnds.end()) {
			InsertItemLine(end->second, Item + (gbar2Fix ? "=" : " = ") + Value, Section, Item);
			return;
		}
	}

	size_t ii = 0;
	size_t iFileLines = m_FileContainer.size();

	while (ii < iFileLines) {
		const std::string &strline = m_FileContainer[ii++];

		size_t rBracketPos = 0;
		if ('[' == strline[0])
			rBracketPos = strline.find(']');
		if (rBracketPos > 0 && rBracketPos != std::string::npos) {
			strSection = strline.substr(1, rBracketPos - 1);
			if (strSection == Section) {
				while (ii < iFileLines) {
					const std::string &strline = m_FileContainer[ii++];
					size_t equalsignPos = strline.find('=');
					if (equalsignPos != strline.npos) {
						size_t last = equalsignPos ? strline.find_last_not_of(" \t", equalsignPos - 1) : strline.npos;
						if (last == strline.npos)
							strItem = "";
						else
							strItem = strline.substr(0, last + 1);

						if (Item == strItem) {
							ReplaceLine(ii - 1, Item + (gbar2Fix ? "=" : " = ") + Value);
							return;
						}
					} else if ('[' == strline[0]) {
						InsertItemLine(ii - 1, Item + (gbar2Fix ? "=" : " = ") + Value, Section, Item);
						return;
					}
				}
				InsertItemLine(ii, Item + (gbar2Fix ? "=" : " = ") + Value, Section, Item);
				return;
			}
		}
	}

	InsertLine(ii, "[" + Section + "]");
	InsertLine(ii + 1, Item + (gbar2Fix ? "=" : " = ") + Value);
	return;
}

// The name GetFileString() would read on a line (the text before '=', trailing
// blanks cut); false for a line with no '='.
static bool lineItem(const std::string &strline, std::string &item)
{
	size_t equalsignPos = strline.find('=');
	if (equalsignPos == strline.npos)
		return false;
	size_t last = equalsignPos ? strline.find_last_not_of(" \t", equalsignPos - 1) : strline.npos;
	item = last == strline.npos ? std::string() : strline.substr(0, last + 1);
	return true;
}

// Keep the index exact after a line went in at `line`: the lines after it moved
// down one. A line starting with '[' may start or end a section: the index is
// rebuilt on its next use. An item line is placed when the caller says which
// section's block it went into (SetFileString(), which inserts into the first
// block of that section, where the item was not); from anyone else it is not
// placed here and the index is rebuilt instead.
void CIniFile::IndexInserted(size_t line, const std::string &str, const std::string *Section, const std::string *Item)
{
	if (!m_IndexValid || m_IndexOverlap || m_IndexLines + 1 != m_FileContainer.size()) {
		IndexChanged();
		return;
	}
	for (SectionCache::iterator it = m_Index.begin(); it != m_Index.end(); ++it)
		if (it->second >= line)
			++it->second;
	for (SectionCache::iterator it = m_IndexEnds.begin(); it != m_IndexEnds.end(); ++it)
		if (it->second >= line)
			++it->second;
	m_IndexLines = m_FileContainer.size();
	if ('[' == str[0]) {
		IndexChanged();
		return;
	}
	std::string name;
	if (!lineItem(str, name))
		return;
	if (Section && Item && name == *Item) {
		std::string key = *Section;
		key += '\n';
		key += name;
		m_Index.insert(std::make_pair(key, line));
	} else {
		IndexChanged();
	}
}

bool CIniFile::InsertLine(size_t line, const std::string &str)
{
	m_FileContainer.insert(m_FileContainer.begin() + line, str);
	IndexInserted(line, str, NULL, NULL);
	return true;
}

bool CIniFile::InsertItemLine(size_t line, const std::string &str, const std::string &Section, const std::string &Item)
{
	m_FileContainer.insert(m_FileContainer.begin() + line, str);
	IndexInserted(line, str, &Section, &Item);
	return true;
}

// A line keeps its place; the index stays right when its name does.
bool CIniFile::ReplaceLine(size_t line, const std::string &str)
{
	if (m_IndexValid) {
		std::string before, after;
		const bool had = lineItem(m_FileContainer[line], before);
		const bool has = lineItem(str, after);
		if (had != has || before != after || '[' == str[0] || '[' == m_FileContainer[line][0])
			IndexChanged();
	}
	m_FileContainer[line] = str;
	return true;
}
