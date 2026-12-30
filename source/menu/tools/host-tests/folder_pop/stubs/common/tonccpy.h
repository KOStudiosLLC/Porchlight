#pragma once
#include <cstring>
inline void tonccpy(void *to, const void *from, unsigned n) { memcpy(to, from, n); }
template <class T> inline void tonccpy(volatile T *to, const void *from, unsigned n) { memcpy(const_cast<T *>(to), from, n); }
