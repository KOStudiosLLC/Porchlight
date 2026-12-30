#pragma once
// POSIX does not model the driver's sector cache. Exercise its callers only.
static int FAT_getAttr(const char *) { return -1; }
static int FAT_setAttr(const char *, unsigned) { return -1; }
