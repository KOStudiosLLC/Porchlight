// Put in front of a source file of the menu (-include): its malloc() and fopen() are the card test's, which refuse as the console does.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if __has_include(<malloc.h>)
#include <malloc.h>
#endif
#ifdef __cplusplus
#include <cstdlib>
#include <string>
#include <vector>
#include <memory>
#include <map>
#include <algorithm>
extern "C" {
#endif
void *cardMalloc(size_t); void *cardCalloc(size_t, size_t); void *cardRealloc(void *, size_t); void cardFree(void *);
FILE *cardOpen(const char *path, const char *mode);   // a folder is no file, as on the console
#ifdef __cplusplus
}
namespace std { using ::cardOpen; }      // std::fopen
#endif
#define malloc(n) cardMalloc(n)
#define calloc(n, e) cardCalloc(n, e)
#define realloc(p, n) cardRealloc(p, n)
#define free(p) cardFree(p)
#define memalign(a, n) cardMalloc(n)
#ifndef fopen
#define fopen(p, m) cardOpen(p, m)
#endif
