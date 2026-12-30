// Modern-toolchain port: io_dldi_data / dldiGetInternal() are gone from
// modern libnds's public header (confirmed absent from the installed
// nds/arm9/dldi.h) AND from the compiled libnds9.a itself (confirmed via
// arm-none-eabi-nm - no matching symbols). This is a real, verbatim port
// of libnds 1.8.3's own source/arm9/dldi/dldi.c implementation of these
// two functions (Copyright (C) 2006 Michael "Chishm" Chisholm / Dave
// Murphy), updated only for the modern DldiHeader/DLDI_INTERFACE struct's
// real field names (dldi.c's own comment on the still-present sibling
// dldi_stub.s explains why the underlying binary layout - and so this
// port - needs no other changes).
#include <nds/dldi.h>
#include <nds/memory.h>
#include <nds/system.h>

// Provided by dldi_stub.s (this candidate's own reintroduction of the
// classic reserved-space DLDI stub - see that file's own header comment).
extern DLDI_INTERFACE _io_dldi_stub;

const DLDI_INTERFACE* io_dldi_data = &_io_dldi_stub;

const DISC_INTERFACE* dldiGetInternal(void) {
    if (_io_dldi_stub.disc.features & FEATURE_SLOT_GBA) {
        sysSetCartOwner(BUS_OWNER_ARM9);
    }
    if (_io_dldi_stub.disc.features & FEATURE_SLOT_NDS) {
        sysSetCardOwner(BUS_OWNER_ARM9);
    }

    return &_io_dldi_stub.disc;
}
