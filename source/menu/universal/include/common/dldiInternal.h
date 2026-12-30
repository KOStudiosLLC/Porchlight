#pragma once
// Modern-toolchain port: io_dldi_data / dldiGetInternal() are gone from
// modern libnds's own public nds/arm9/dldi.h (confirmed absent, and
// confirmed absent from the compiled libnds9.a itself via nm - not just
// undeclared). This project's own real, verbatim port of libnds 1.8.3's
// implementation lives in dldi_internal.c/dldi_stub.s (ARM9 only, same
// directory) - this header only restores the declarations every ARM9
// call site in this project already expects, the same role the old
// system header used to serve.
#ifdef ARM9
#include <nds/dldi.h>

#ifdef __cplusplus
extern "C" {
#endif

extern const DLDI_INTERFACE* io_dldi_data;
extern const DISC_INTERFACE* dldiGetInternal(void);

#ifdef __cplusplus
}
#endif
#endif // ARM9
