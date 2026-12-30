#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include "common/firmFile.h"

off_t getFileSize(const char *fileName)
{
	FILE* fp = fopen(fileName, "rb");
	off_t fsize = 0;
	if (fp) {
		fseek(fp, 0, SEEK_END);
		fsize = ftell(fp);			// Get source file's size
		fseek(fp, 0, SEEK_SET);
	}
	fclose(fp);

	return fsize;
}

// The copy is made beside the file and takes its place only when all of it is on the card: a full card, or a file that can't be
// read to its end, leaves what was there.
int fcopy(const char *sourcePath, const char *destinationPath)
{
	constexpr size_t Piece = 0x40000;
	FILE* sourceFile = fopen(sourcePath, "rb");
	if (!sourceFile) return 1;

	const std::string newPath = std::string(destinationPath) + ".new";
	char* copyBuf = (char*)malloc(Piece);
	FILE* destinationFile = copyBuf ? fopen(newPath.c_str(), "wb") : NULL;
	bool ok = destinationFile != NULL;
	size_t numr;
	while (ok && (numr = fread(copyBuf, 1, Piece, sourceFile)) > 0) {
		ok = fwrite(copyBuf, 1, numr, destinationFile) == numr;
	}
	ok = ok && !ferror(sourceFile);
	fclose(sourceFile);
	free(copyBuf);
	if (!destinationFile) return 1;

	firmFile(destinationFile, newPath.c_str());
	ok = !ferror(destinationFile) && ok;
	ok = fclose(destinationFile) == 0 && ok;
	if (ok) {
		remove(destinationPath);
		ok = rename(newPath.c_str(), destinationPath) == 0;
	} else {
		remove(newPath.c_str());
	}
	return ok ? 0 : 1;
}
