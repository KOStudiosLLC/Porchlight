/*---------------------------------------------------------------------------------

	I2C control for the ARM7

	Copyright (C) 2011
		Dave Murphy (WinterMute)

	This software is provided 'as-is', without any express or implied
	warranty.  In no event will the authors be held liable for any
	damages arising from the use of this software.

	Permission is granted to anyone to use this software for any
	purpose, including commercial applications, and to alter it and
	redistribute it freely, subject to the following restrictions:

	1.	The origin of this software must not be misrepresented; you
		must not claim that you wrote the original software. If you use
		this software in a product, an acknowledgment in the product
		documentation would be appreciated but is not required.
	2.	Altered source versions must be plainly marked as such, and
		must not be misrepresented as being the original software.
	3.	This notice may not be removed or altered from any source
		distribution.

---------------------------------------------------------------------------------*/

// This file used to be an unmodified copy of stock libnds's own classic
// source/arm7/i2c.c (bit-banging REG_I2CDATA/REG_I2CCNT by hand), kept
// locally because this standalone bootloader build predates linking the
// full -lnds7. Modern libnds's own nds/arm7/i2c.h now provides
// i2cWriteRegister()/i2cReadRegister() itself, as static inline wrappers
// over real Calico primitives (i2cLock/i2cUnlock/i2cWriteRegister8/
// i2cReadRegister8, calico/nds/arm7/i2c.h) - so this file's own hand-
// rolled bit-banging became a genuine duplicate-symbol conflict against
// that header, not a real behavioral difference (confirmed by reading
// both implementations: same register protocol, same result).
//
// This project's own local "i2c.h" (included from boot.c and other
// callers in this standalone build) declares i2cWriteRegister()/
// i2cReadRegister() as ordinary external functions, deliberately without
// pulling in libnds's own nds/arm7/i2c.h (to stay self-contained rather
// than dragging in the wider nds.h dependency graph for a small
// bootstub). Those callers still need a real, linkable definition
// somewhere - provided below, calling the same real Calico primitives
// libnds's own inline version uses, included at the calico layer
// (calico/nds/arm7/i2c.h) where the higher-level wrapper name does not
// exist yet to collide with.
//
// Every other helper this file used to carry (i2cDelay/i2cStop/
// i2cGetResult/i2cGetData/i2cSetDelay/i2cSelectDevice/i2cSelectRegister)
// was private plumbing for the old hand-rolled bit-banging and is removed
// along with it - confirmed unused anywhere else in this project.
#include "i2c.h"
#include <calico/nds/arm7/i2c.h>

//---------------------------------------------------------------------------------
u8 i2cWriteRegister(u8 device, u8 reg, u8 data) {
//---------------------------------------------------------------------------------
	i2cLock();
	bool ok = i2cWriteRegister8((I2cDevice)device, reg, data);
	i2cUnlock();
	return ok;
}

//---------------------------------------------------------------------------------
u8 i2cReadRegister(u8 device, u8 reg) {
//---------------------------------------------------------------------------------
	i2cLock();
	u8 value = i2cReadRegister8((I2cDevice)device, reg);
	i2cUnlock();
	return value;
}
