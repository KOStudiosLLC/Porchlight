/*
 disc.c
 Interface to the low level disc functions. Used by the higher level
 file system code.
 Based on code originally written by MightyMax

 Copyright (c) 2006 Michael "Chishm" Chisholm

 Redistribution and use in source and binary forms, with or without modification,
 are permitted provided that the following conditions are met:

  1. Redistributions of source code must retain the above copyright notice,
     this list of conditions and the following disclaimer.
  2. Redistributions in binary form must reproduce the above copyright notice,
     this list of conditions and the following disclaimer in the documentation and/or
     other materials provided with the distribution.
  3. The name of the author may not be used to endorse or promote products derived
     from this software without specific prior written permission.

 THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR IMPLIED
 WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY
 AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE
 LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE,
 EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

// Modern-toolchain port. Two real changes from the pre-port version of
// this file, both confirmed against actual modern headers/source, not
// guessed:
//
// 1. <nds/arm9/dldi.h> -> <nds/dldi.h>. The struct/function declarations
//    this file needs (DLDI_INTERFACE, dldiFixDriverAddresses) are
//    core-agnostic in modern libnds (confirmed by reading nds/dldi.h -
//    no ARM7/ARM9 gating in it at all) - this ARM7 file including the
//    ARM9-specific header was always slightly odd, and modern libnds no
//    longer even declares these symbols there.
// 2. This file's own hand-rolled dldiFixDriverAddresses() - a field-for-
//    field port of the classic algorithm to fix up a DLDI driver's
//    internal pointers after copying it - is REMOVED, not field-renamed.
//    Modern libnds's own source/common/dldi.c (fetched and read) now
//    ships a real, maintained implementation of exactly this function
//    (same algorithm, same purpose), just with a second explicit
//    dldi_vaddr parameter instead of computing the offset from `io`'s
//    own dldiStart field internally. Using the real library function
//    instead of a hand-rolled copy avoids re-deriving the modern
//    DldiHeader's exact field layout by hand here.
#include <nds/dldi.h>
#include <nds/system.h>

#include <string.h>
#include <malloc.h>
#include <unistd.h>
#include <sys/fcntl.h>

const DLDI_INTERFACE* io_dldi_data = (DLDI_INTERFACE*)0x03038000;
