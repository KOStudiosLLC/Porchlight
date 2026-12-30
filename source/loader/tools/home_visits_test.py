"""Run the actual visit writer with bounded fake card IO, then decode its bytes."""
from pathlib import Path
import subprocess
import tempfile
from home_visits import decode

root=Path(__file__).resolve().parents[1]
service=(root/'retail/cardenginei/arm7/source/homeGuestService.c').read_text()
body=service[service.index('static __attribute__((noinline)) bool traceSave'):service.index('/* The DS sound unit remains stopped throughout.')]
prefix=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "home_supervisor.h"
#include "home_settings_service.h"
#include "home_trace.h"
typedef uint32_t u32;
typedef uint8_t u8;
static HgtStore store;
static HgsRecordWork w;
static u32 disk[512][128], report[128], writes, busy, failRead, tornWrite;
#undef HGT_STORE
#undef HGT_REPORT
#define HGT_STORE ((uintptr_t)&store)
#define HGT_REPORT ((uintptr_t)&report)
static int settingsReady(void *c) {(void)c; return !failRead;}
static int homeGuestSaveTimer(void) {return busy;}
static int home_sdmmc_read_record(u32 n,u8 *p) {
    assert(n>=1000 && n<1512);
    if (failRead) return 0;
    memcpy(p,disk[n-1000],512);
    return 1;
}
static int home_sdmmc_write_record(u32 n,const u8 *p) {
    assert(n>=1000 && n<1512);
    memcpy(disk[n-1000],p,512); writes++;
    if (tornWrite) disk[n-1000][9]^=1;
    return 1;
}
'''
main=r'''
int main(void) {
    (void)hgsCommitRecord;
    HsvSettingsMap other={0};
    for (unsigned i=0;i<512;i++) {
        store.map.sectors[i]=1000+i;
        other.sectors[i]=3000+i;
        disk[i][0]=HGT_MAGIC; disk[i][1]=i;
        disk[i][127]=hgtCheck(disk[i]);
    }
    assert(hgtSeparate(&store.map,&other,64));
    other.sectors[448]=store.map.sectors[64];
    assert(!hgtSeparate(&store.map,&other,64));
    assert(!hgtSeparate(&store.map,&other,0));
    store.next=1;
    store.map.magic=HGS_MAP_MAGIC;
    store.map.crc=hgsMapCrc(&store.map);
    for (int begun=0;begun<2;begun++) {
        w.enabled=0; assert(!traceSave(&w,begun) && !writes);
        w.enabled=1; w.uncertain=1; assert(!traceSave(&w,begun) && !writes);
        w.uncertain=0;busy=1; assert(!traceSave(&w,begun) && !writes);
        busy=0;store.map.crc^=1;assert(!traceSave(&w,begun) && !writes);
        store.map.crc^=1;
    }
    for(unsigned i=1;i<=513;i++) {
        report[3]=0x44434241; report[4]=1000+i; assert(traceSave(&w,true));      // visit begun: on the card, the slot is kept
        assert(writes==2*i-1 && store.next==i && disk[(i-1)&511][4]==1000+i);
        report[4]=i; assert(traceSave(&w,false));                                // the visit's final write lands on the same slot
        assert(writes==2*i && store.next==i+1 && disk[(i-1)&511][4]==i);
    }
    assert(fwrite(disk,1,sizeof disk,stdout)==sizeof disk);
    disk[1][123]^=1; assert(!traceSave(&w,true) && writes==1026 && store.next==514);     // a slot that is not whole: begun leaves it to the final write
    assert(!traceSave(&w,false) && writes==1026 && store.next==515);
    tornWrite=1; assert(!traceSave(&w,true) && writes==1027 && store.next==515); tornWrite=0;   // not read back equal: no answer, the recorder goes on
    failRead=1; assert(!traceSave(&w,false) && writes==1027 && !store.next && w.uncertain);
}
'''
with tempfile.TemporaryDirectory() as temp:
    exe=Path(temp)/'visit'
    subprocess.run(['clang','-x','c','-std=c11','-Wall','-Werror','-fsanitize=address,undefined',
                    '-I',root/'retail/common/include','-','-o',exe],input=(prefix+body+main).encode(),check=True)
    data=subprocess.check_output([exe])
    out=decode(data)
    assert not out['invalid_slots'] and not out['missing_sequences']
    assert [x['sequence'] for x in out['visits']]==list(range(2,514))
    assert all(x['session']==x['sequence'] and x['game']=='ABCD' for x in out['visits'])
    damaged=bytearray(data)
    damaged[3*512+123]^=1
    out=decode(damaged)
    assert out['invalid_slots']==[3] and out['missing_sequences']==[[4,4]]
    try: decode(data[:-1])
    except ValueError: pass
    else: raise AssertionError('truncation accepted')
    print('PASS writer, visit begun and its final write in one slot, decoder, wrap, disjoint maps, overlapping maps, disabled writes, busy save, bad CRC, torn record, failed read, truncation')
