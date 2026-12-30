#include <nds.h>
#include <stdio.h>
#include <memory>
#include <new>

#include "common/firmFile.h"
#include "common/tonccpy.h"
#include "navInput.h"

extern bool showProgressBar;
extern int progressBarLength;

off_t getFileSize(const char *fileName)
{
	FILE* fp = fopen(fileName, "rb");
	off_t fsize = 0;
	if (fp) {
		fseek(fp, 0, SEEK_END);
		fsize = ftell(fp);			// Get source file's size
		fclose(fp);
	}

	return fsize;
}

// The copy's 32 KiB buffer is on the heap while a copy runs (launch paperwork
// and the GBA Slot-2 loader in main.cpp); it was a static array for the whole
// session (memory round 2). No memory: the copy fails, as for a missing file.
constexpr size_t kCopyBufBytes = 0x8000;

int fcopy(const char *sourcePath, const char *destinationPath)
{
	std::unique_ptr<char[]> copyBuf(new (std::nothrow) char[kCopyBufBytes]);
	if (!copyBuf) return 1;
	// The A-cancel below is commented out, so this function never actually
	// reads the pad in reachable code. Re-add navKeyCatcherResync() right
	// before it if that code is ever re-enabled.
	FILE* sourceFile = fopen(sourcePath, "rb");
	off_t fsize = 0;
	if (sourceFile) {
		fseek(sourceFile, 0, SEEK_END);
		fsize = ftell(sourceFile);			// Get source file's size
		fseek(sourceFile, 0, SEEK_SET);
	} else {
		return 1;
	}

	FILE* destinationFile = fopen(destinationPath, "wb");
	if (!destinationFile) {
		fclose(sourceFile);
		return 1;
	}

	showProgressBar = true;
	progressBarLength = 0;
	off_t offset = 0;
	int numr;
	while (1) {
		/* scanKeys();
		if (keysHeld() & KEY_A) {
			// Cancel copying
			fclose(sourceFile);
			fclose(destinationFile);
			return -1;
			break;
		} */

		// Copy file to destination path
		numr = fread(copyBuf.get(), 1, kCopyBufBytes, sourceFile);
		const bool written = fwrite(copyBuf.get(), 1, numr, destinationFile) == (size_t)numr && !ferror(sourceFile);
		offset += 0x8000;

		if (offset > fsize || !written) {
			fclose(sourceFile);
			firmFile(destinationFile, destinationPath);
			const bool there = !ferror(destinationFile), whole = fclose(destinationFile) == 0 && there && written;
			showProgressBar = false;
			return whole ? 0 : 1;
		}
		progressBarLength = (offset+0x8000)/(fsize/192+1);
	}
}
