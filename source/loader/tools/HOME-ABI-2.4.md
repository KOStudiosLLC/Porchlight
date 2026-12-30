# Home ABI 2.4 dependency checkpoint

Canonical guest headers: `retail/common/include/homeGuestAbi.h` and
`homeGuestInput.h`. The runtime carries byte-identical copies. Loader-internal
types are in `home_supervisor.h` and `home_protection.h`.

## Fixed layout

| Record | Bytes | Fixed fields / address |
| --- | ---: | --- |
| HomeGuestBoot | 928 | exitRecord +880, saveAge +884, prevRefuse +888, gameInfo +892, sdWrite +896, gameMainScreen +900 |
| HomeGuestKeys | 32 | homeKeys +6, powerTaps +12; bit 14 is the three-frame POWER pulse |
| HomeGuestExit | 320 | 0x02400800; launch +60 (256-byte HSW1), FNV-1a check +316 |
| HomeGuestGameInfo | 520 | magic/flags, then two 256-byte NUL-terminated paths |
| HsvInstall | 320 | protectAddress +52, gameInfo +56, homePages +60; replaces reserved[0..2] |
| HsvLinkEnd | 32 | link +0x120, supervisor writer; reserved, not published yet |
| HsvLinkEndAns | 32 | link +0x340, ARM7 writer; reserved |
| Validated Switch copy | 256 | link +0x360; reserved for lane A |
| HsvA7Private | 160 | link +0x140; existing first 128 bytes unchanged; POWER and SD counters appended |
| HsvProtect | 60 + runs | 0x02ABA400; up to 2048 12-byte HsvRun entries |
| Game info | 520 | 0x02AC0440 |
| Menu path | 128 | 0x02AC0660 |
| Builder workspace | 1024 | 0x02AC06E0 |

Existing boot/presenter/fault/mailbox/stack offsets and the 0x200-byte link prefix
remain unchanged. Compile-time assertions enforce the boundaries. The exit slot
is zeroed every session. Guest-provided pointers or boot fields cannot authorize
an exit: validation uses the fixed slot and supervisor-owned context.

## Capabilities at this checkpoint

- `HGA_BOOT_ENDS` is clear. Valid Close/Switch/Poweroff/Reset records resolve to
  Resume with `HGA_XR_UNSUPPORTED`; malformed records and safety failures have
  their corresponding refusal codes. `prevRefuse` reports the last refusal.
- `HGA_SDW_ON` is clear. `HGA_SDW_UNAVAILABLE` is set. WRITE and SYNC return
  `HGA_SD_WRITES_OFF`; SYNC does not claim a card-ready barrier that does not exist.
- A POWER hold is a direct ARM7 service power-off, after the current synchronous
  card call. It wins over a simultaneous tap. A tap is consumed from the chip
  and counted; it cannot later restart the paused game. The service polls PM
  interrupts between card requests with a once-per-frame fallback. The service
  saves PM register 0x12, verifies interrupt mode for Home, and restores the
  original mode before game resume. `HsvA7Private.pmMode` records the original
  low byte, valid bit 8, and verified Home mode bit 9.
- POWER tap and the configured Home chord resume through the existing runtime
  leave path. The opening chord must be fully released before a second chord
  can resume. At exit ARM7 continues publishing keypad samples while the
  supervisor waits for the second chord to release before the game's own
  hotkey gate runs. The counter catches a
  tap even after its three-frame pulse ends.
- Existing B/arbiter behavior is preserved. Its prior lead recommendation is
  not a new owner control selection. No new Home sound or presenter policy.
- Refill is conditional on the resolved Resume action, including refused exits
  and faults. Lane A must dispatch accepted End/Reset before that resume path.

## Next dependent work

Lane B can replace its provisional types with `home_protection.h`, replace the
three HsvInstall reserved slots with the named pointer fields above, and rebase
its loader implementation. The record bytes and arena addresses match its
delivered builder. No write capability follows merely from a valid list.

Lane C owns guard enforcement, synchronous card-ready barrier, write counters,
ce7 FAT-cache invalidation, and guest filesystem flushing/recovery. Keep writes
off until that entire path passes its failure and power-cut controls. Preserve
the service's POWER checks before and after synchronous card operations.

Lane A remains unimplemented: validated END/RESET dispatch, card barrier,
keys-up wait, reboot handoff/consumer, display hold and reset. It must use trusted
copies and complete its acceptance before enabling `HGA_BOOT_ENDS`.

Host command: `python3 tools/home_abi_test.py`. Real helpers, ASan/UBSan, layout,
every exit-record byte corrupted, ages 0..59, no mutex, no clean filesystem,
unsupported capabilities, invalid Switch, POWER priority/counter/wrap, opening
chord tails, and nine compiled negative controls. Emulator and hardware evidence
are recorded separately in the recovery STATUS; this document grants no pass.
