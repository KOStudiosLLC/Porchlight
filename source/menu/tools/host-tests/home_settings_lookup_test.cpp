// Focused lookup optimization: execute the real guest store and unchanged
// ARM7 commit codec. The anonymous lookup hint is visible here for corruption
// controls; production exports no cache API.
#include "common/inifile.h"
#include "homeGuestRuntime.h"
#include "home_settings_service.h"
#include "../../universal/source/common/homeSettingsStore.cpp"
#include <cassert>
static HomeGuestBoot fixtureBoot;
static HsvSettingsMap fixtureMap;
static HgsRecordWork fixtureWork;
static uint8_t disk[512][512];
static unsigned reads, writes, requests, failRead, prefix=512;
static bool readyFailure;
static int rd(void*,uint32_t lba,uint8_t *out) {
    assert(lba>=1000 && lba<1512);
    if (++reads==failRead) return 0;
    memcpy(out,disk[lba-1000],512); return 1;
}
static int wr(void*,uint32_t lba,const uint8_t *in) {
    assert(lba>=1000 && lba<1512); ++writes;
    memcpy(disk[lba-1000],in,prefix); return prefix==512;
}
static int ready(void*) { return !readyFailure; }
static HgsRecordIo io={nullptr,rd,wr,ready};
extern "C" const HomeGuestBoot *hgBoot() { return &fixtureBoot; }
extern "C" bool hgSdBusy() { return readyFailure; }
extern "C" uint32_t hgSettingsRecord(unsigned op,unsigned index,void *record) {
    ++requests;
    if (!fixtureBoot.settingsRecords || fixtureMap.magic!=HGS_MAP_MAGIC || fixtureMap.crc!=hgsMapCrc(&fixtureMap)) return HGA_SD_WRITES_OFF;
    if (op==HGS_SD_READ) {
        assert(index<512);
        if (!ready(nullptr)) return HGS_SD_UNCERTAIN;
        return rd(nullptr,fixtureMap.sectors[index],static_cast<uint8_t*>(record))?HGA_SD_OK:HGA_SD_IO_ERROR;
    }
    assert(op==HGS_SD_COMMIT);
    memcpy(fixtureWork.candidate,record,512);
    return hgsCommitRecord(&fixtureMap,index,&fixtureWork,&io);
}
// Transport is separately checked against the actual hgSd/service routines.
extern "C" const uint8_t *hgSettingsRead(unsigned index,unsigned count) {
    static uint8_t batch[HGS_SD_READ_MAX*512];
    ++requests;
    if (!fixtureBoot.settingsRecords || !count || count>HGS_SD_READ_MAX || index>=512 || count>512-index ||
        fixtureMap.magic!=HGS_MAP_MAGIC || fixtureMap.crc!=hgsMapCrc(&fixtureMap) || !ready(nullptr)) return nullptr;
    for(unsigned n=0;n<count;++n) if(!rd(nullptr,fixtureMap.sectors[index+n],batch+n*512))return nullptr;
    return batch;
}
static const char *p="sd:/_nds/TWiLightMenu/gamesettings/missing.nds.ini";
static void reset() {
    fixtureBoot={}; fixtureBoot.session=1;fixtureBoot.settingsRecords=256;
    fixtureMap={};fixtureMap.magic=HGS_MAP_MAGIC;
    for(unsigned i=0;i<512;i++) fixtureMap.sectors[i]=1000+i;
    fixtureMap.crc=hgsMapCrc(&fixtureMap);fixtureWork={};fixtureWork.enabled=1;
    memset(disk,0,sizeof disk);forgetLookup();reads=writes=requests=failRead=0;prefix=512;readyFailure=false;
}
static void make(unsigned sector,const char *key,unsigned generation,int language) {
    int32_t values[29]={};values[3]=language;
    assert(hgsRecordBuild(disk[sector],key,generation,8,values));
}
static void lookup() { CIniFile ini(p);assert(!*homeSettingsError()); }
static int save(int language) { CIniFile ini(p);ini.SetInt("GAMESETTINGS","LANGUAGE",language);return homeSettingsSave(ini,p); }
int main() {
    // Nothing was ever written behind a whole batch that is empty: the search ends there.
    reset(); lookup(); assert(reads==32 && requests==1 && writes==0);
    unsigned start=requests; assert(save(-1)==1); assert(requests-start==5 && writes==1);
    assert(hgsRecordValid(disk[0]) && hgsRecordGeneration(disk[0])==1);
    puts("PASS absent title: initial lookup32 sectors/1 request; actual CIni construction + save5 guest requests (4 reads + commit), commit retains2 bank reads +1 write +1 readback");
    start=requests; {CIniFile ini(p);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",99)==-1);} assert(requests-start==2);
    start=requests;assert(save(0)==1);assert(requests-start==5 && hgsRecordGeneration(disk[1])==2);
    puts("PASS existing/reopen: fresh pair reread and next generation,5 save requests");
    // Hint cannot hide a newer on-device generation.
    make(0,"missing.nds",3,1);{CIniFile ini(p);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",99)==1);}assert(save(2)==1);assert(hgsRecordGeneration(disk[1])==4);
    // Invalid CRC, slot bounds, identity and session all force a full lookup.
    reset();lookup();lookupHint.crc^=1;start=reads;lookup();assert(reads-start==32);
    lookupHint.slot=256;lookupHint.crc=hgsCrc32(reinterpret_cast<uint8_t*>(&lookupHint),offsetof(LookupHint,crc));start=reads;lookup();assert(reads-start==32);
    strcpy(lookupHint.key,"other.nds");lookupHint.crc=hgsCrc32(reinterpret_cast<uint8_t*>(&lookupHint),offsetof(LookupHint,crc));start=reads;lookup();assert(reads-start==32);
    ++fixtureBoot.session;start=reads;lookup();assert(reads-start==32);
    puts("PASS corrupted metadata, out-of-range slot, wrong title and new session cannot reuse hint");
    // Stale free slot and stale positive hint are reread, then searched: the pair, its batch, and the empty one behind.
    make(0,"other.nds",1,0);start=reads;lookup();assert(reads-start==2+64 && lookupHint.slot==1);assert(save(1)==1);assert(hgsRecordKeyEq(disk[2],"missing.nds"));
    memset(disk[2],0,1024);make(10,"missing.nds",2,3);{CIniFile ini(p);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",99)==3);}assert(lookupHint.slot==5);
    puts("PASS occupied former free pair and moved former match cannot redirect writes");
    // A corrupt newest bank selects the intact older copy; ambiguous valid
    // peers and read failures fail closed exactly as in a full lookup.
    make(11,"missing.nds",3,4);disk[11][300]^=1;{CIniFile ini(p);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",99)==3);}
    make(11,"missing.nds",2,4);{CIniFile ini(p);assert(*homeSettingsError());}assert(!lookupHint.session);
    memset(disk[11],0,512);lookup();failRead=reads+1;{CIniFile ini(p);assert(*homeSettingsError());}assert(!lookupHint.session);failRead=0;
    puts("PASS CRC fallback, ambiguous pair and failed direct read preserve errors/invalidate hint");
    reset();lookup();assert(save(1)==1);uint8_t old[512];memcpy(old,disk[0],512);
    prefix=20;assert(save(2)==0 && *homeSettingsError());assert(!memcmp(old,disk[0],512));
    prefix=512;assert(save(2)==1);assert(hgsRecordGeneration(disk[1])==2);
    // The readback can fail after a complete write. It remains uncertain;
    // Retry reads the actual new generation rather than reusing stale values.
    CIniFile ini(p);ini.SetInt("GAMESETTINGS","LANGUAGE",3);failRead=reads+5;
    assert(homeSettingsSave(ini,p)==0 && strstr(homeSettingsError(),"may not be saved"));failRead=0;
    assert(save(3)==1);assert(hgsRecordGeneration(disk[1])==4);
    readyFailure=true;assert(!homeSettingsCanLeave());{CIniFile bad(p);assert(*homeSettingsError());}readyFailure=false;assert(homeSettingsCanLeave());
    unsigned before=writes;fixtureMap.crc^=1;assert(save(4)==0 && writes==before);fixtureMap.crc^=1;
    fixtureBoot.settingsRecords=0;assert(save(4)==0 && writes==before);
    puts("PASS torn write, readback uncertainty, Retry, readiness/capability/protected-map refusal; old copy retained");
    // Cold present key in the final pair of a full store: every batch boundary, all banks.
    reset();for(unsigned i=0;i<255;i++){char other[24];snprintf(other,sizeof other,"other-%u.nds",i);make(i*2,other,1,0);}
    make(511,"missing.nds",1,4);{CIniFile ini(p);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",99)==4);}
    assert(reads==512 && requests==16 && lookupHint.slot==255);
    // The search ends at the first batch that was never written: a game without options of its own costs one request, not sixteen.
    reset();{CIniFile ini(p);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",99)==99);}
    assert(reads==32 && requests==1 && lookupHint.missing==1 && lookupHint.slot==0 && !*homeSettingsError());
    // No record from a partially filled batch is observable, even a valid
    // early record followed by a failed later sector in the same batch.
    for(unsigned failure=1;failure<=32;++failure){
        reset();make(0,"missing.nds",1,3);failRead=failure;
        CIniFile ini(p);assert(*homeSettingsError() && !lookupHint.session);
        assert(ini.GetInt("GAMESETTINGS","LANGUAGE",99)==99 && writes==0);
    }
    puts("PASS last-slot present lookup16 requests; all32 partial-batch failures expose no settings");
    static_assert(sizeof(LookupHint)==272,"bounded metadata only; no duplicate record store");
    puts("PASS lookup hint 272 bytes; Home and the menu share it");
}
