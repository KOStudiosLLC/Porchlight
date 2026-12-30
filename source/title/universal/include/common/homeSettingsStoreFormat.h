#ifndef HOME_SETTINGS_STORE_H
#define HOME_SETTINGS_STORE_H
#include <stdint.h>
#define HGS_STORE_FILE "sd:/_nds/TWiLightMenu/gamesettings/home-options.bin"
#define HGS_STORE_SLOTS 256u
#define HGS_STORE_SECTORS (HGS_STORE_SLOTS * 2u)
#define HGS_STORE_BYTES (HGS_STORE_SECTORS * 512u)
#define HGS_MAP_MAGIC 0x31504D48u
#define HGS_CAP_RECORDS 1u
#define HGS_SD_READ 7u
#define HGS_SD_READ_MAX 32u // bounded read-only batch; COMMIT remains one sector
#define HGS_SD_COMMIT 8u
#define HGS_SD_FULL 9u
#define HGS_SD_CONFLICT 10u
#define HGS_SD_UNCERTAIN 11u
#endif
