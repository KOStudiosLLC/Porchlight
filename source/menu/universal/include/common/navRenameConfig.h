#pragma once
// FEATURE: NAV_RENAME_OPTIONS. Single suggestions-first keyboard.
// 0 = absent, 1 = enabled. Retain the existing build switch for rollback.
#ifndef NAV_RENAME_PROTOTYPE
#define NAV_RENAME_PROTOTYPE 1
#endif
#if NAV_RENAME_PROTOTYPE < 0 || NAV_RENAME_PROTOTYPE > 1
#error NAV_RENAME_PROTOTYPE must be 0 or 1
#endif
