// The order file's save must not bring back the 1.9 s freeze - measured on the
// real FatFs (R0.14b, the base of devkitPro's libfat; tools/host-tests/
// fatfs-r0.14b) over a RAM card laid out like a full one.
//
// The freeze (v59e26, commit 852e595a9): opening an existing file "wb" makes
// FatFs free its clusters and REWIND the volume's next-free-cluster hint to
// them (ff.c f_open, "Reuse the cluster hole"). The next time the menu's log
// needs a new cluster and the one after its end is taken, FatFs looks for a
// free one starting at that hint - so it reads the FAT from the start of the
// card across every used cluster: on the test DSi's card, 1.9 s with the menu frozen.
//
// The card here: 32 GiB, FAT32, 32 KiB clusters (1,048,576 of them, a 4 MiB
// FAT); the order file near the start, 28 GiB of games after it, then the log,
// then a small file right after the log's end (so the log's next cluster is
// taken and FatFs must use its hint - without that the log grows in place and
// no save could show anything). Then, five times: an order save, and the log
// grows by one cluster - counting the FAT sectors that one log write reads.
//
// Three ways to save:
//   wb       the save before 852e595a9: the file reopened "wb" (the control:
//            it must show the scan, or this harness could not see the freeze)
//   in place today's CIniFile save: "r+b", written, flushed, cut to length
//   replace  this change: the REAL order store (navFolderOrderStore.h) over
//            FatFs - NavFileOps::replaceFile(): a new .tmp, two renames, the
//            old file removed
// The replace's card calls are also traced one by one: the hint must never
// move back towards the start of the card during any of them.
//
// Driven by nav_order_save_stall_test.py. Exits 1 when a check fails.

#include "navFolderOrderStore.h"

extern "C" {
#include "ff.h"
#include "diskio.h"
}

#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

// ------------------------------------------------------------ the card ------
namespace {

constexpr LBA_t CardSectors = (LBA_t)(32ull * 1024 * 1024 * 1024 / 512);
constexpr UINT ClusterBytes = 32768;

std::unordered_map<LBA_t, std::array<BYTE, 512>> sectors;   // never-written sectors read as zeros
FATFS fs;

struct Count {
	unsigned long fatReads = 0, reads = 0, writes = 0, syncs = 0;
};
Count count;

bool inFat(LBA_t lba) { return fs.fs_type != 0 && lba >= fs.fatbase && lba < fs.fatbase + (LBA_t)fs.fsize * fs.n_fats; }

} // namespace

extern "C" {
DSTATUS disk_status(BYTE) { return 0; }
DSTATUS disk_initialize(BYTE) { return 0; }
DRESULT disk_read(BYTE, BYTE *buff, LBA_t sector, UINT n) {
	for (UINT i = 0; i < n; ++i, buff += 512) {
		++count.reads;
		if (inFat(sector + i)) ++count.fatReads;
		const auto it = sectors.find(sector + i);
		if (it == sectors.end()) std::memset(buff, 0, 512);
		else std::memcpy(buff, it->second.data(), 512);
	}
	return RES_OK;
}
DRESULT disk_write(BYTE, const BYTE *buff, LBA_t sector, UINT n) {
	for (UINT i = 0; i < n; ++i, buff += 512) {
		++count.writes;
		bool zero = true;
		for (int k = 0; k < 512 && zero; ++k) zero = buff[k] == 0;
		if (zero) sectors.erase(sector + i);
		else std::memcpy(sectors[sector + i].data(), buff, 512);
	}
	return RES_OK;
}
DRESULT disk_ioctl(BYTE, BYTE cmd, void *buff) {
	switch (cmd) {
	case CTRL_SYNC: ++count.syncs; return RES_OK;
	case GET_SECTOR_COUNT: *(LBA_t *)buff = CardSectors; return RES_OK;
	case GET_SECTOR_SIZE: *(WORD *)buff = 512; return RES_OK;
	case GET_BLOCK_SIZE: *(DWORD *)buff = 1; return RES_OK;
	}
	return RES_PARERR;
}
// FF_USE_LFN needs these three (ffunicode.c); the card's names are ASCII.
WCHAR ff_oem2uni(WCHAR oem, WORD) { return oem < 0x80 ? oem : 0; }
WCHAR ff_uni2oem(DWORD uni, WORD) { return uni < 0x80 ? (WCHAR)uni : 0; }
DWORD ff_wtoupper(DWORD uni) { return (uni >= 'a' && uni <= 'z') ? uni - 0x20 : uni; }
}

// --------------------------------------------------- the store's Io, FatFs --
namespace {

using NavFileOps::Err;

std::string fatPath(const std::string &p) { return p.compare(0, 3, "sd:") == 0 ? p.substr(3) : p; }
Err errOf(FRESULT r) {
	switch (r) {
	case FR_OK: return Err::Ok;
	case FR_EXIST: return Err::Exists;
	case FR_NO_FILE: case FR_NO_PATH: return Err::Missing;
	case FR_WRITE_PROTECTED: case FR_DENIED: return Err::Locked;
	default: return Err::Failed;
	}
}

// The hint after every card call of the replace.
struct Step {
	std::string call;
	DWORD hint;
};
std::vector<Step> trace;
void traced(const std::string &call) { trace.push_back({call, fs.last_clst}); }

class FatFsIo : public NavFileOps::Io {
public:
	bool info(const std::string &path, NavFileOps::Info &out) override {
		out = NavFileOps::Info();
		FF_FILINFO fno;
		const FRESULT r = f_stat(fatPath(path).c_str(), &fno);
		if (r == FR_NO_FILE || r == FR_NO_PATH) return true;
		if (r != FR_OK) return false;
		out.exists = true;
		out.dir = (fno.fattrib & AM_DIR) != 0;
		out.size = out.dir ? 0 : fno.fsize;
		if (!out.dir) {   // stat()'s st_ino on the DSi: the first cluster
			FF_FIL f;
			if (f_open(&f, fatPath(path).c_str(), FA_READ) == FR_OK) {
				out.id = f.obj.sclust;
				f_close(&f);
			}
		}
		return true;
	}
	bool read(const std::string &path, std::string &bytes) override {
		bytes.clear();
		FF_FIL f;
		if (f_open(&f, fatPath(path).c_str(), FA_READ) != FR_OK) return false;
		char buf[512];
		UINT n = 0;
		FRESULT r;
		while ((r = f_read(&f, buf, sizeof buf, &n)) == FR_OK && n > 0) bytes.append(buf, n);
		return f_close(&f) == FR_OK && r == FR_OK;
	}
	// libdvm's open(O_WRONLY | O_CREAT | O_EXCL): FA_WRITE | FA_OPEN_ALWAYS | FA_CREATE_NEW.
	Err create(const std::string &path, const std::string &bytes) override {
		FF_FIL f;
		FRESULT r = f_open(&f, fatPath(path).c_str(), FA_WRITE | FA_OPEN_ALWAYS | FA_CREATE_NEW);
		if (r == FR_OK) {
			UINT bw = 0;
			r = f_write(&f, bytes.data(), (UINT)bytes.size(), &bw);
			if (r == FR_OK && bw != bytes.size()) r = FR_DENIED;
			const FRESULT s = f_sync(&f), c = f_close(&f);
			if (r == FR_OK) r = s != FR_OK ? s : c;
		}
		traced("create " + NavFileOps::nameOf(path));
		return errOf(r);
	}
	Err rename(const std::string &from, const std::string &to) override {
		const FRESULT r = f_rename(fatPath(from).c_str(), fatPath(to).c_str());
		traced("rename " + NavFileOps::nameOf(from) + " -> " + NavFileOps::nameOf(to));
		return errOf(r);
	}
	Err remove(const std::string &path) override {
		const FRESULT r = f_unlink(fatPath(path).c_str());
		traced("remove " + NavFileOps::nameOf(path));
		return errOf(r);
	}
	Err makeDir(const std::string &path) override {
		const FRESULT r = f_mkdir(fatPath(path).c_str());
		traced("make folder " + NavFileOps::nameOf(path));
		return errOf(r);
	}
	bool list(const std::string &, std::vector<NavFileOps::DirEntry> &) override { return false; }
	bool freeBytes(uint64_t &) override { return false; }
	Err removeDir(const std::string &) override { return Err::Failed; }
	Err setHidden(const std::string &, bool) override { return Err::Failed; }
	Err overwrite(const std::string &, uint32_t, const std::string &) override { return Err::Failed; }
};

// ------------------------------------------------------------ the saves -----
enum class How { Wb, InPlace, Replace };
const char *howName(How h) { return h == How::Wb ? "wb" : h == How::InPlace ? "in place" : "replace"; }

const char *const OrderFat = "/_nds/TWiLightMenu/extras/gameorder.ini";
const std::string OrderCard = std::string("sd:") + OrderFat;

std::string orderText(int round) {
	NavFolderOrder::OrderIni ini;
	std::vector<std::string> nds = {"b.nds", "a.nds", "c.nds"}, gba = {"z.gba", "y.gba"}, snes = {"m.sfc", "k.sfc"};
	for (int i = 0; i < round; ++i) nds.push_back("n" + std::to_string(i) + ".nds");
	ini.SetStringVector("ORDER", "sd:/roms/nds", nds, ':');
	ini.SetStringVector("ORDER", "sd:/roms/gba", gba, ':');
	ini.SetStringVector("ORDER", "sd:/roms/snes", snes, ':');
	return ini.text();
}

bool writeWhole(const char *path, BYTE mode, const std::string &text, bool cut) {
	FF_FIL f;
	if (f_open(&f, path, mode) != FR_OK) return false;
	UINT bw = 0;
	bool ok = f_write(&f, text.data(), (UINT)text.size(), &bw) == FR_OK && bw == text.size() && f_sync(&f) == FR_OK;
	if (cut) ok = ok && f_truncate(&f) == FR_OK;   // ftruncate(fileno(f), ftell(f))
	return f_close(&f) == FR_OK && ok;
}

NavFolderOrder::Store store;
FatFsIo fatIo;

bool save(How how, int round) {
	switch (how) {
	case How::Wb: return writeWhole(OrderFat, FA_WRITE | FA_CREATE_ALWAYS, orderText(round), false);          // fopen "wb"
	case How::InPlace: return writeWhole(OrderFat, FA_READ | FA_WRITE | FA_OPEN_EXISTING, orderText(round), true);   // fopen "r+b"
	case How::Replace: {
		std::vector<std::string> nds = {"b.nds", "a.nds", "c.nds"};
		for (int i = 0; i < round; ++i) nds.push_back("n" + std::to_string(i) + ".nds");
		return store.save("sd:/roms/nds", nds);
	}
	}
	return false;
}

bool fileOfClusters(const char *path, int clusters) {
	const std::string data((size_t)clusters * ClusterBytes, 'x');
	return writeWhole(path, FA_WRITE | FA_CREATE_NEW, data, false);
}

struct Result {
	std::vector<unsigned long> scans;   // FAT sectors read by each log extension
	unsigned long saveWrites = 0, saveSyncs = 0, saveCalls = 0;
	bool hintNeverBack = true;
	std::string hintNote;
	bool ok = true;
};

int failures = 0;
void check(bool ok, const std::string &what) {
	std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what.c_str());
	if (!ok) ++failures;
}

Result measure(How how, bool verbose) {
	Result res;
	sectors.clear();
	std::memset(&fs, 0, sizeof fs);
	static BYTE work[FF_MAX_SS * 64];
	const FF_MKFS_PARM opt = {FM_FAT32, 2, 0, 0, ClusterBytes};   // as SD Formatter makes them: two FATs
	if (f_mkfs("", &opt, work, sizeof work) != FR_OK || f_mount(&fs, "", 1) != FR_OK) {
		res.ok = false;
		return res;
	}
	bool ok = f_mkdir("/_nds") == FR_OK && f_mkdir("/_nds/TWiLightMenu") == FR_OK && f_mkdir("/_nds/TWiLightMenu/extras") == FR_OK &&
	          f_mkdir("/roms") == FR_OK;
	// The order file near the start of the card, as on a card set up long ago.
	ok = ok && writeWhole(OrderFat, FA_WRITE | FA_CREATE_NEW, orderText(0), false);
	// 28 GiB of games after it (FatFs allocates them; their bytes are never written).
	for (int i = 0; i < 8 && ok; ++i) {
		FF_FIL f;
		const std::string name = "/roms/game" + std::to_string(i) + ".nds";
		ok = f_open(&f, name.c_str(), FA_WRITE | FA_CREATE_NEW) == FR_OK && f_expand(&f, (FSIZE_t)3584 * 1024 * 1024, 1) == FR_OK &&
		     f_close(&f) == FR_OK;
	}
	// The log, one cluster so far, kept open as the menu keeps it.
	static FF_FIL log;
	const std::string chunk(ClusterBytes, 'L');
	UINT bw = 0;
	ok = ok && f_open(&log, "/_nds/TWiLightMenu/preview.log", FA_WRITE | FA_CREATE_NEW) == FR_OK &&
	     f_write(&log, chunk.data(), (UINT)chunk.size(), &bw) == FR_OK && f_sync(&log) == FR_OK;
	store = NavFolderOrder::Store();
	store.setIo(&fatIo);
	store.setPath(OrderCard);
	std::vector<std::string> shown;
	store.get("sd:/roms/nds", shown);
	for (int round = 1; round <= 5 && ok; ++round) {
		// Something right after the log's end, so its next cluster is taken.
		ok = fileOfClusters(("/_nds/TWiLightMenu/extras/after" + std::to_string(round) + ".bin").c_str(), 1);
		const DWORD hintBefore = fs.last_clst;
		trace.clear();
		const Count c0 = count;
		ok = ok && save(how, round);
		res.saveWrites += count.writes - c0.writes;
		res.saveSyncs += count.syncs - c0.syncs;
		res.saveCalls += trace.size();
		DWORD prev = hintBefore;
		for (const Step &s : trace) {
			if (s.hint < prev) {
				res.hintNeverBack = false;
				if (res.hintNote.empty())
					res.hintNote = "round " + std::to_string(round) + ", " + s.call + ": hint " + std::to_string(prev) + " -> " + std::to_string(s.hint);
			}
			prev = s.hint;
		}
		if (verbose) {
			std::printf("  round %d, %s save: hint %lu", round, howName(how), (unsigned long)hintBefore);
			for (const Step &s : trace) std::printf(" | %s: %lu", s.call.c_str(), (unsigned long)s.hint);
			std::printf(" | after: %lu\n", (unsigned long)fs.last_clst);
		}
		// The log grows by one cluster: the write that froze the menu.
		const Count c1 = count;
		ok = ok && f_write(&log, chunk.data(), (UINT)chunk.size(), &bw) == FR_OK && bw == chunk.size() && f_sync(&log) == FR_OK;
		res.scans.push_back(count.fatReads - c1.fatReads);
	}
	// The card reads back as saved, whole.
	if (ok && how == How::Replace) {
		NavFolderOrder::Store restart;
		restart.setIo(&fatIo);
		restart.setPath(OrderCard);
		std::vector<std::string> got;
		restart.get("sd:/roms/nds", got);
		NavFileOps::Info t, b;
		fatIo.info(NavFileOps::tmpOf(OrderCard), t);
		fatIo.info(NavFileOps::bakOf(OrderCard), b);
		ok = got.size() == 8 && got[7] == "n4.nds" && !t.exists && !b.exists;
	}
	f_close(&log);
	f_unmount("");
	res.ok = ok;
	return res;
}

std::string list(const std::vector<unsigned long> &v) {
	std::string s;
	for (unsigned long x : v) s += (s.empty() ? "" : ", ") + std::to_string(x);
	return s;
}
unsigned long most(const std::vector<unsigned long> &v) {
	unsigned long m = 0;
	for (unsigned long x : v) m = x > m ? x : m;
	return m;
}

} // namespace

int main(int argc, char **argv) {
	setvbuf(stdout, nullptr, _IOLBF, 0);
	const bool verbose = argc > 1 && std::string(argv[1]) == "-v";
	// A log write that reads more FAT sectors than this has scanned the FAT.
	// Growing a file in place, or after a hint that points just behind it,
	// reads one or two (the FAT sector holding the log's end, and the next).
	constexpr unsigned long ScanLimit = 4;
	std::printf("card: 32 GiB FAT32, 32 KiB clusters; the order file at the start, 28 GiB of games, then the log\n");
	const Result wb = measure(How::Wb, verbose);
	const Result inPlace = measure(How::InPlace, verbose);
	const Result replace = measure(How::Replace, verbose);
	check(wb.ok && inPlace.ok && replace.ok, "the three card sessions ran through (the replace's file read back whole, nothing left beside it)");
	std::printf("FAT sectors read by the log's next cluster after each of 5 saves:\n");
	std::printf("  wb (before 852e595a9):  %s\n", list(wb.scans).c_str());
	std::printf("  in place (today):       %s\n", list(inPlace.scans).c_str());
	std::printf("  replace (this change):  %s\n", list(replace.scans).c_str());
	std::printf("card writes per save (sectors / flushes / card calls), average of 5:\n");
	std::printf("  in place (today):       %lu / %lu\n", inPlace.saveWrites / 5, inPlace.saveSyncs / 5);
	std::printf("  replace (this change):  %lu / %lu / %lu\n", replace.saveWrites / 5, replace.saveSyncs / 5, replace.saveCalls / 5);
	check(wb.scans.size() == 5 && most(wb.scans) >= 1000 && wb.scans.front() >= 1000,
	      "control: after a \"wb\" save the log's next cluster scans the FAT (" + std::to_string(most(wb.scans)) +
	          " sectors) - the harness sees the freeze");
	check(inPlace.scans.size() == 5 && most(inPlace.scans) <= ScanLimit, "today's in-place save: no FAT scan (" + list(inPlace.scans) + ")");
	check(replace.scans.size() == 5 && most(replace.scans) <= ScanLimit,
	      "the replace: after every save the log's next cluster reads at most " + std::to_string(ScanLimit) + " FAT sectors (" + list(replace.scans) +
	          ") - no scan");
	check(replace.hintNeverBack,
	      "the replace: FatFs's free-cluster hint never moves back during any of its card calls (new file, renames, removing the old file)" +
	          (replace.hintNote.empty() ? "" : " - " + replace.hintNote));
	if (failures) {
		std::printf("FAIL: %d check(s)\n", failures);
		return 1;
	}
	std::printf("PASS: the order file's replace brings back no FAT scan\n");
	return 0;
}
