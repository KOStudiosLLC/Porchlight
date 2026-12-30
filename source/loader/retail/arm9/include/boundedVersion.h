#ifndef BOUNDED_VERSION_H
#define BOUNDED_VERSION_H
#include <stddef.h>

/* Copy the build version string into a fixed-size field without ever writing
 * past the field.
 *
 * Both call sites used to copy sizeof(VER_NUMBER) bytes, which counts the NUL,
 * into 20-byte fields. In the loader header the field is followed, after two
 * bytes of alignment padding, by homePackCluster, and nds_loader_arm9.c sets
 * that cluster before copying the version. A version string of 22 characters
 * or more therefore zeroed the cluster's low byte, and the bootloader read the
 * Home pack from the wrong cluster: 1268 became 1024, 202334 became 202240. In
 * the in-game menu text the same copy overran into the next string.
 *
 * A string that fits is copied exactly as before, NUL included, so the bytes
 * are unchanged for every version that was already short enough. A string
 * that does not fit is truncated and NUL-terminated inside the field, because
 * the bootloader prints the field as a C string. */
static inline void copyBoundedVersion(unsigned char *dst, size_t dstSize,
                                      const char *src, size_t srcSize) {
    if (dstSize == 0) return;
    const size_t n = srcSize <= dstSize ? srcSize : dstSize - 1;
    for (size_t i = 0; i < n; ++i) dst[i] = (unsigned char)src[i];
    if (srcSize > dstSize) dst[dstSize - 1] = '\0';
}

#endif
