// Put in front of a source file of the menu (-include): its malloc() is the card test's, which refuses as the console does.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(__APPLE__)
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
long __getline(char **line, size_t *room, FILE *f);   // newlib's: its memory is the console's too
void *cardMalloc(size_t); void *cardCalloc(size_t, size_t); void *cardRealloc(void *, size_t); void cardFree(void *);
#ifdef __cplusplus
}
#endif
#ifdef __cplusplus
namespace std { using ::cardMalloc; using ::cardCalloc; using ::cardRealloc; using ::cardFree; }
#endif
#define malloc(n) cardMalloc(n)
#define calloc(n, e) cardCalloc(n, e)
#define realloc(p, n) cardRealloc(p, n)
#define free(p) cardFree(p)
#define memalign(a, n) cardMalloc(n)
