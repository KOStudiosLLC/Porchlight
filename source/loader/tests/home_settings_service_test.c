#include "home_settings_service.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char disk[600][512], original[512];
static HsvSettingsMap map;
static HgsRecordWork work;
static unsigned writes, last, prefix = 512, reads, failRead, readyCalls, failReady;
static int ack = 1;
static int rd(void *c, uint32_t s, uint8_t *p) { (void)c; ++reads; if (reads == failRead) return 0; assert(s >= 40 && s < 552); memcpy(p,disk[s],512); return 1; }
static int wr(void *c, uint32_t s, const uint8_t *p) { (void)c; ++writes; last=s; assert(s >= 40 && s < 552); memcpy(disk[s],p,prefix); return ack; }
static int ready(void *c) { (void)c; return ++readyCalls != failReady; }
static HgsRecordIo io = {0,rd,wr,ready};
static void reset(void) { memset(disk,0,sizeof disk); memset(&work,0,sizeof work); work.enabled=1; writes=reads=readyCalls=failRead=failReady=0; prefix=512; ack=1; for(unsigned i=0;i<512;i++)map.sectors[i]=40+i;map.magic=HGS_MAP_MAGIC;map.crc=hgsMapCrc(&map); }
static void build(unsigned gen, int value) { int32_t v[29]={0};v[3]=value;assert(hgsRecordBuild(work.candidate,"Mario Kart DS.nds",gen,1u<<3,v)); }
int main(void) {
 reset();build(1,1);assert(hgsCommitRecord(&map,0,&work,&io)==HGA_SD_OK);assert(writes==1&&last==40);memcpy(original,disk[40],512);
 build(2,2);assert(hgsCommitRecord(&map,0,&work,&io)==HGA_SD_OK);assert(last==41&&!memcmp(original,disk[40],512));assert(hgsRecordChoose(disk[40],disk[41])==1);
 for(unsigned n=0;n<512;n++){reset();memcpy(disk[40],original,512);build(2,2);prefix=n;ack=0;unsigned status=hgsCommitRecord(&map,0,&work,&io);assert(!memcmp(original,disk[40],512));int chosen=hgsRecordChoose(disk[40],disk[41]);if(status==HGA_SD_OK){assert(chosen==1&&!memcmp(work.candidate,disk[41],512));}else {assert(status==HGA_SD_IO_ERROR&&chosen==0);} }
 reset();memcpy(disk[40],original,512);build(2,2);ack=0;assert(hgsCommitRecord(&map,0,&work,&io)==HGA_SD_OK);assert(hgsRecordChoose(disk[40],disk[41])==1);
 reset();memcpy(disk[40],original,512);build(2,2);failReady=2;assert(hgsCommitRecord(&map,0,&work,&io)==HGS_SD_UNCERTAIN);assert(!memcmp(original,disk[40],512));
 reset();build(1,1);failRead=3;assert(hgsCommitRecord(&map,0,&work,&io)==HGS_SD_UNCERTAIN);
 reset();build(1,1);failReady=1;assert(hgsCommitRecord(&map,0,&work,&io)==HGS_SD_UNCERTAIN&&writes==0);
 reset();build(1,1);map.sectors[0]=0;assert(hgsCommitRecord(&map,0,&work,&io)==HGA_SD_WRITES_OFF&&writes==0);
 reset();build(1,1);work.enabled=0;assert(hgsCommitRecord(&map,0,&work,&io)==HGA_SD_WRITES_OFF&&writes==0);
 reset();build(1,1);assert(hgsCommitRecord(&map,256,&work,&io)==HGA_SD_BAD_REQUEST&&writes==0);
 reset();build(1,1);work.candidate[500]=1;assert(hgsCommitRecord(&map,0,&work,&io)==HGA_SD_BAD_REQUEST&&writes==0);
 reset();memcpy(disk[40],original,512);build(3,2);assert(hgsCommitRecord(&map,0,&work,&io)==HGS_SD_CONFLICT&&writes==0);
 puts("PASS actual record service: fresh, reopen, all 512 torn prefixes, lost ack, readiness/readback failures, inactive-bank preservation and admission negatives");
}
