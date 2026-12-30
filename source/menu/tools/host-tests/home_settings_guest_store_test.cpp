#include "common/inifile.h"
#include "common/homeSettingsStore.h"
#include "homeGuestRuntime.h"
#include "home_settings_service.h"
#include <cassert>
#include <cstdio>
#include <cstring>
static HomeGuestBoot boot;
static HsvSettingsMap map;
static HgsRecordWork work;
static unsigned char sectors[512][512];
static unsigned prefix=512, writes, failRead, reads, readyFailure;
static int readRecord(void*,uint32_t lba,uint8_t*out){assert(lba>=1000&&lba<1512);if(++reads==failRead)return 0;memcpy(out,sectors[lba-1000],512);return 1;}
static int writeRecord(void*,uint32_t lba,const uint8_t*in){assert(lba>=1000&&lba<1512);++writes;memcpy(sectors[lba-1000],in,prefix);return prefix==512;}
static int ready(void*){return !readyFailure;}
static HgsRecordIo io={nullptr,readRecord,writeRecord,ready};
extern "C" bool hgSdBusy(){return readyFailure != 0;}
extern "C" const HomeGuestBoot *hgBoot(){return &boot;}
extern "C" uint32_t hgSettingsRecord(unsigned op,unsigned index,void*record){
 if(!boot.settingsRecords)return HGA_SD_WRITES_OFF;
 if(op==HGS_SD_READ){if(index>=512)return HGA_SD_BAD_REQUEST;if(!ready(nullptr))return HGS_SD_UNCERTAIN;return readRecord(nullptr,map.sectors[index],(uint8_t*)record)?HGA_SD_OK:HGA_SD_IO_ERROR;}
 assert(op==HGS_SD_COMMIT);memcpy(work.candidate,record,512);return hgsCommitRecord(&map,index,&work,&io);
}
static const char *path="sd:/_nds/TWiLightMenu/gamesettings/private-missing-title.nds.ini";
int main(){
 boot.settingsRecords=256;work.enabled=1;map.magic=HGS_MAP_MAGIC;for(unsigned i=0;i<512;i++)map.sectors[i]=1000+i;map.crc=hgsMapCrc(&map);
 {CIniFile ini(path);assert(!*homeSettingsError());ini.SetInt("GAMESETTINGS","LANGUAGE",1);assert(homeSettingsSave(ini,path)==1);}
 {CIniFile ini(path);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==1);}
 uint8_t old[512];memcpy(old,sectors[0],512);
 {CIniFile ini(path);ini.SetInt("GAMESETTINGS","LANGUAGE",2);prefix=20;assert(homeSettingsSave(ini,path)==0);assert(*homeSettingsError());assert(!memcmp(old,sectors[0],512));}
 {CIniFile ini(path);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==1);}
 {CIniFile ini(path);ini.SetInt("GAMESETTINGS","LANGUAGE",2);prefix=512;assert(homeSettingsSave(ini,path)==1);}
 {CIniFile ini(path);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==2);}
 readyFailure=1;assert(!homeSettingsCanLeave());{CIniFile ini(path);assert(*homeSettingsError());}readyFailure=0;assert(homeSettingsCanLeave());
 failRead=reads+1;{CIniFile ini(path);assert(*homeSettingsError());}failRead=0;
 boot.settingsRecords=0;{CIniFile ini(path);assert(*homeSettingsError());ini.SetInt("GAMESETTINGS","LANGUAGE",1);unsigned before=writes;assert(homeSettingsSave(ini,path)==0&&writes==before);}boot.settingsRecords=256;
 for(unsigned i=0;i<256;i++){char key[40];snprintf(key,sizeof key,"title-%u.nds",i);int32_t v[29]={0};assert(hgsRecordBuild(sectors[i*2],key,1,1,v));memset(sectors[i*2+1],0,512);}
 {CIniFile ini(path);ini.SetInt("GAMESETTINGS","LANGUAGE",1);unsigned before=writes;assert(homeSettingsSave(ini,path)==0&&writes==before);assert(strstr(homeSettingsError(),"no room"));}
 puts("PASS actual guest CIni + store + ARM7 transaction: fresh/reopen, partial write preserves old, retry saved, read failure/capability off/full store visible, unresolved card blocks leave");
}

extern "C" const uint8_t *hgSettingsRead(unsigned index,unsigned count) {
    static uint8_t batch[HGS_SD_READ_MAX*512];
    if(!count || count>HGS_SD_READ_MAX || index>=HGS_STORE_SECTORS || count>HGS_STORE_SECTORS-index)return nullptr;
    for(unsigned n=0;n<count;++n)if(hgSettingsRecord(HGS_SD_READ,index+n,batch+n*512)!=HGA_SD_OK)return nullptr;
    return batch;
}
