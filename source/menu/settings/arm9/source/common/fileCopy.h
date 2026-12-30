#ifndef FILE_COPY
#define FILE_COPY

#include <sys/types.h> // off_t; <nds.h> no longer brings it in

off_t getFileSize(const char *fileName);
int fcopy(const char *sourcePath, const char *destinationPath);

#endif // FILE_COPY