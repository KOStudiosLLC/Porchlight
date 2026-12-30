#pragma once
// What the headers of libnds ask of newlib, for this machine's own C library.
#ifdef __cplusplus
#define _BEGIN_STD_C extern "C" {
#define _END_STD_C }
#else
#define _BEGIN_STD_C
#define _END_STD_C
#endif
#define _EXFUN(name, proto) name proto
#define _PTR void *
#define _DEFUN(name, args, proto) name(proto)
#define _AND ,
