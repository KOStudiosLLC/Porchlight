/* Capability publication after capture; malformed maps never advertise IO. */
#include "home_settings_map.h"
#include <assert.h>
#include <stdio.h>
static HsvSettingsMap map;
int main(void) {
    map.magic = HGS_MAP_MAGIC;
    for (unsigned i=0; i<HGS_STORE_SECTORS; ++i) map.sectors[i]=123456u+i;
    map.crc=hgsMapCrc(&map);
    assert(hgsSettingsRecords(1,&map)==HGS_STORE_SLOTS);
    assert(hgsSettingsRecords(0,&map)==0);
    for (unsigned i=0; i<HGS_STORE_SECTORS; ++i) for (unsigned bit=0; bit<32; ++bit) {
        map.sectors[i]^=1u<<bit;
        assert(hgsSettingsRecords(1,&map)==0);
        map.sectors[i]^=1u<<bit;
    }
    for (unsigned bit=0; bit<32; ++bit) {
        map.crc^=1u<<bit; assert(hgsSettingsRecords(1,&map)==0); map.crc^=1u<<bit;
        map.magic^=1u<<bit; assert(hgsSettingsRecords(1,&map)==0); map.magic^=1u<<bit;
    }
    assert(hgsSettingsRecords(1,&map)==HGS_STORE_SLOTS);
    puts("PASS: 16384 sector-bit, 32 CRC-bit, 32 magic-bit and missing-lock negatives; valid capability preserved");
}
