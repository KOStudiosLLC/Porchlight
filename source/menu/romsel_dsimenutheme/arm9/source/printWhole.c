// The menu prints no number with a decimal point, and never did. newlib's printf family brings the printing of those along all the same: 28 KB in
// the menu and in Home. Its integer-only twins (siprintf and the like) do everything else in the same way, so the usual names lead there.
// %f, %e, %g and %a must not be used: tools/host-tests/print_whole_test.py looks for them.
#include <stdarg.h>
#include <stdio.h>
#include <wctype.h>

#define THROUGH(call) va_list v; va_start(v, format); const int n = call; va_end(v); return n

int vprintf(const char *format, va_list v) { return viprintf(format, v); }
int vfprintf(FILE *f, const char *format, va_list v) { return vfiprintf(f, format, v); }
int vsprintf(char *to, const char *format, va_list v) { return vsiprintf(to, format, v); }
int vsnprintf(char *to, size_t most, const char *format, va_list v) { return vsniprintf(to, most, format, v); }
int vasprintf(char **to, const char *format, va_list v) { return vasiprintf(to, format, v); }
int printf(const char *format, ...) { THROUGH(viprintf(format, v)); }
int fprintf(FILE *f, const char *format, ...) { THROUGH(vfiprintf(f, format, v)); }
int sprintf(char *to, const char *format, ...) { THROUGH(vsiprintf(to, format, v)); }
int snprintf(char *to, size_t most, const char *format, ...) { THROUGH(vsniprintf(to, most, format, v)); }
int asprintf(char **to, const char *format, ...) { THROUGH(vasiprintf(to, format, v)); }

// Only sscanf asks this, about the spaces in its pattern. newlib answers it from a table of the kinds of all the world's letters, 14 KB in the menu
// and in Home, in which these 24 are spaces.
int iswspace(wint_t c) {
	return (c >= 0x09 && c <= 0x0D) || c == 0x20 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}
