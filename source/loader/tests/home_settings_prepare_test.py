#!/usr/bin/env python3
"""Execute the real pre-launch store preparation with injected IO failures."""
import pathlib,subprocess,sys
root=pathlib.Path(__file__).resolve().parents[1];out=pathlib.Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
s=(root/'retail/arm9/source/homeGuestLocate.cpp').read_text();s=s[s.index('static u32 settingsStorePrepare'):];s=s[:s.index('\n}\n')+3]
code=r'''
#include <cstdio>
#include <cerrno>
#include <cassert>
#include <cstring>
#include <cstdint>
#include <unistd.h>
#include <sys/stat.h>
#include <filesystem>
#include "home_settings_store.h"
typedef uint32_t u32;
#include "firm.h"      // the loader's own, on a stand-in for the card's library (fat.h below)
FirmPart *_FAT_partition_getPartitionFromPath(const char*){return nullptr;}
void _FAT_cache_invalidate(FirmCache*){}
static bool denyStat,denyRename;static unsigned failWrite,writes;
static int probe(const char*p,struct stat*st){if(denyStat){errno=EACCES;return -1;}return stat(p,st);}
static size_t writePart(const void*p,size_t a,size_t b,FILE*f){if(++writes==failWrite){errno=EIO;return 0;}return fwrite(p,a,b,f);}
static int moveFile(const char*a,const char*b){if(denyRename){errno=EIO;return -1;}return rename(a,b);}
#define stat(p,s) probe(p,s)
#define fwrite writePart
#define rename moveFile
'''+s+r'''
#undef stat
#undef fwrite
#undef rename
int main(){
 char tmp[]="/tmp/home-settings-prepare-XXXXXX";assert(mkdtemp(tmp));assert(!chdir(tmp));std::filesystem::create_directories("sd:/_nds/TWiLightMenu");
 denyStat=true;assert(!settingsStorePrepare());assert(access(HGS_STORE_FILE,F_OK));denyStat=false;
 failWrite=17;assert(!settingsStorePrepare());assert(access(HGS_STORE_FILE,F_OK));failWrite=0;
 denyRename=true;assert(!settingsStorePrepare());assert(access(HGS_STORE_FILE,F_OK));denyRename=false;
 assert(settingsStorePrepare());struct stat st;assert(!stat(HGS_STORE_FILE,&st)&&st.st_size==262144);FILE*f=fopen(HGS_STORE_FILE,"rb");assert(f);for(int i=0;i<262144;i++)assert(fgetc(f)==0);assert(!fclose(f));
 writes=0;assert(settingsStorePrepare()&&writes==0);assert(!truncate(HGS_STORE_FILE,17));assert(!settingsStorePrepare());assert(!stat(HGS_STORE_FILE,&st)&&st.st_size==17&&writes==0);
 std::filesystem::current_path("/");std::filesystem::remove_all(tmp);puts("PASS actual pre-launch preparation: fresh zero store, failed writes/rename/stat do not publish, existing valid reuse and malformed-file preservation");
}
'''
(out/'fat.h').write_text('static inline int FAT_getAttr(const char*){return -1;}\nstatic inline int FAT_setAttr(const char*,int){return -1;}\n')
p=out/'prepare-test.cpp';p.write_text(code);subprocess.run(['clang++','-std=c++17','-fsanitize=address,undefined','-I',str(root/'retail/common/include'),'-I',str(root/'retail/arm9/include'),'-I',str(out),str(p),'-o',str(out/'prepare-test')],check=True);subprocess.run([str(out/'prepare-test')],check=True)
