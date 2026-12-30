#!/usr/bin/env python3
"""Build two processes, one limited to the existing guest service, one the normal menu.
The fixture is a directory named sd: inside a fresh temporary directory."""
import desk_gate
from pathlib import Path
import tempfile, subprocess, os, zlib

menu=Path(__file__).resolve().parents[2]
lib=menu/'universal/source/common'
source=r'''
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include "common/inifile.h"
#include "common/homePageSettings.h"
#include "common/homePageChanges.h"
#include "common/bootstrappaths.h"
#ifdef HOME_GUEST
#include "homeGuestRuntime.h"
static bool refusal, badRead, uncertain, unsafe, loseVerification;
static unsigned requests;
static uint8_t pairs[HGS_STORE_SECTORS*512];
static HomeGuestBoot boot;
extern "C" const HomeGuestBoot *hgBoot() {return &boot;}
extern "C" bool hgSdBusy() {return unsafe;}
extern "C" const uint8_t *hgSettingsRead(unsigned sector, unsigned count) {
    assert(count<=HGS_SD_READ_MAX && sector+count<=HGS_STORE_SECTORS);
    if (badRead) return nullptr;
    unsafe=false;
    return pairs+sector*512;
}
extern "C" uint32_t hgSettingsRecord(unsigned op, unsigned slot, void *in) {
    using namespace HomePageStore;
    assert(slot>=First && slot<End && op==HGS_SD_COMMIT && hgsRecordValid((uint8_t*)in));
    ++requests;
    if (refusal) return HGA_SD_IO_ERROR;
    auto pair=pairs+slot*1024;
    assert(hgsRecordChoose(pair,pair+512)==-1);
    memcpy(pair,in,512);
    if (loseVerification) badRead=true;
    if (uncertain) { unsafe=true; return HGS_SD_UNCERTAIN; }
    return HGA_SD_OK;
}
#endif
int main(int argc,char**argv) {
    using namespace HomePageStore;
    assert(argc==2);
    std::string mode=argv[1];
#ifdef HOME_GUEST
    FILE *file=fopen(HGS_STORE_FILE,"rb"); assert(file);
    assert(fread(pairs,1,sizeof pairs,file)==sizeof pairs); fclose(file);
#endif
    if (mode=="import-refused") { assert(!HomePageSettings::begin()); return 0; }
    assert(HomePageSettings::begin());
    CIniFile menu(DSIMENUPP_INI), loader(BOOTSTRAP_INI), gba("sd:" GBARUNNER2_INI);
    assert(menu.GetString("SRLOADER","ROM_PATH","")=="sd:/test.nds");
    assert(menu.GetInt("SRLOADER","UNRELATED",0)==711);
#ifdef HOME_GUEST
    std::string colour; bool hiya;
    HomePageSettings::extras(colour,hiya);
    if (mode.rfind("retry-",0)==0) {
        Values a{},b{};
        a[24]="1"; b[24]="3";
        loseVerification=true; uncertain=mode!="retry-after-ok";
        assert(!HomePageSettings::save(a.data(),b.data()));
        assert(HomePageSettings::unconfirmed() && requests==1);
        assert(!HomePageSettings::save(a.data(),b.data()) && requests==1);
        badRead=loseVerification=uncertain=false;
        if (mode=="retry-foreign") {
            Changes other;
            other.chosen[24]="7";
            Journal j; j.free.push_back(First);
            assert(j.append(other.encode(),[](unsigned slot,uint8_t *p){
                memcpy(pairs+slot*1024,p,512); return true;
            }));
            assert(!HomePageSettings::save(a.data(),b.data()) && requests==1);
            return 0;
        }
        if (mode=="retry-undo") {
            b=a;
            refusal=true;
            assert(!HomePageSettings::save(a.data(),b.data()) && requests==2);
            refusal=false;
        }
        assert(HomePageSettings::save(a.data(),b.data()));
        assert(!HomePageSettings::unconfirmed());
        assert(requests==(mode=="retry-undo"?3u:1u));
        assert(HomePageSettings::begin());
        CIniFile resumed(DSIMENUPP_INI);
        assert(resumed.GetInt("SRLOADER","LANGUAGE",0)==(mode=="retry-undo"?1:3));
        return 0;
    }
    if (mode=="edit" || mode=="refused" || mode=="read-failure" || mode=="uncertain" ||
        mode=="unread-first" || mode=="changed-under-page" || mode=="unread-extra") {
        if (mode=="changed-under-page") {
            FILE *m=fopen(DSIMENUPP_INI,"ab");assert(m); fputs("EXTERNAL = 19\r\n",m); assert(!fclose(m));
        }
        Values a{},b{};
        a[24]="1"; b[24]="3";
        b[68]="Amber"; b[72]="Sans"; b[90]="602"; b[86]="true"; b[95]="Red"; b[96]="1";
        refusal=mode=="refused"; badRead=mode=="read-failure";
        assert(HomePageSettings::save(a.data(),a.data()));
        uncertain=mode=="uncertain";
        assert(HomePageSettings::save(a.data(),b.data(),mode=="unread-first" ? 1u<<Settings : 0) ==
            (mode=="edit" || mode=="uncertain"));
        assert(!unsafe);
        file=fopen(HGS_STORE_FILE,"r+b"); assert(file);
        assert(fwrite(pairs,1,sizeof pairs,file)==sizeof pairs); assert(fclose(file)==0);
        return 0;
    }
    assert(!strcmp(HomePageSettings::filter(),"Red")); assert(HomePageSettings::autoboot(false));
#endif
    const bool newer=mode=="newer";
    assert(menu.GetInt("SRLOADER","LANGUAGE",0)==(newer?7:3));
    assert(menu.GetString("SRLOADER","DSI_THEME","")==(newer?"External":"Amber"));
    assert(loader.GetString("NDS-BOOTSTRAP","HOTKEY","")=="602");
    assert(gba.GetString("emulation","gbaColors","")=="true");
}
'''
with tempfile.TemporaryDirectory() as t:
    d=Path(t)
    (d/'test.cpp').write_text(source)
    (d/'malloc.h').write_text('#include <stdlib.h>\n')
    (d/'nds').mkdir(); (d/'nds/system.h').write_text('')      # homeGuestFixed.h asks for it; nothing of it is used here
    for mode in ['guest','full']:
        cmd=[os.environ.get('CXX','clang++'),'-std=c++17','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all',
             '-Dvasiprintf=vasprintf','-I'+str(menu/'universal/include'),'-I'+str(d)]
        if mode=='guest':cmd+=['-DHOME_GUEST','-I'+str(menu/'universal/home_guest/include')]
        cmd+=[str(lib/(f+'.cpp')) for f in ['inifile','stringtool','homeSettingsStore','homePageSettings']]
        subprocess.run(cmd+[str(d/'test.cpp'),'-o',str(d/mode)],check=True)
    def run(app,action):
        subprocess.run([str(d/app),action],cwd=d,check=True,timeout=15)
    sd=d/'sd:'
    base=sd/'_nds/TWiLightMenu'
    store=base/'gamesettings/home-options.bin'
    store.parent.mkdir(parents=True)
    (sd/'_gba').mkdir()
    (sd/'hiya').mkdir()
    (sd/'_nds/colorLut').mkdir()
    (sd/'_nds/colorLut/Red.lut').write_bytes(bytes(65536))
    file=base/'settings.ini'
    original=b'[SRLOADER]\r\nROM_PATH = sd:/test.nds\r\nLANGUAGE = 1\r\nDSI_THEME = Original\r\nUNRELATED = 711\r\n'
    empty=bytes(256*1024)
    for mode in ['reopen','newer']:
        store.write_bytes(empty)
        file.write_bytes(original)
        (sd/'_nds/nds-bootstrap.ini').write_bytes(b'[NDS-BOOTSTRAP]\nHOTKEY = 601\n')
        (sd/'_gba/gbarunner2.ini').write_bytes(b'[emulation]\ngbaColors = false\n')
        for q in [sd/'_nds/colorLut/currentSetting.txt',sd/'hiya/autoboot.bin']:
            if q.exists(): q.unlink()
        for problem in ['refused','read-failure','unread-first','unread-extra','changed-under-page',
                        'retry-foreign','retry-undo','retry-after-ok','retry-after-uncertain']:
            leading=sd/'_nds/colorLut/currentSetting.txt'
            if problem=='unread-extra':leading.write_bytes(b'X'*256)
            run('guest',problem)
            expected=original+(b'EXTERNAL = 19\r\n' if problem=='changed-under-page' else b'')
            assert store.read_bytes()==empty and file.read_bytes()==expected
            if problem=='unread-extra':
                assert leading.read_bytes()==b'X'*256
                leading.unlink()
            if problem=='changed-under-page':file.write_bytes(original)
        run('guest','uncertain' if mode=='newer' else 'edit')
        assert store.read_bytes()!=empty and file.read_bytes()==original
        if mode=='newer': file.write_bytes(original.replace(b'Original',b'External').replace(b'LANGUAGE = 1',b'LANGUAGE = 7'))
        run('guest',mode)
        run('full',mode)
        assert store.read_bytes()==empty
        assert (sd/'_nds/colorLut/currentSetting.txt').read_bytes()==b'Red'
        assert (sd/'hiya/autoboot.bin').stat().st_size==32
        run('full',mode)
        print(mode+' passed across a guest power cut, full-menu merge and a second cold read')

    print("lost readback after OK and uncertain, later refusal, undo, and foreign commit checks passed")
    # Cut the power before or after either rename of an existing filter.
    # A newer menu or hiya configuration must not be replaced on restart.
    marker=sd/'_nds/colorLut/currentSetting.txt'
    launcher=sd/'hiya/autoboot.bin'
    config=sd/'hiya/settings.ini'
    before=b'Old filter'
    target=b'Red'
    prefix='currentSetting.txt.page-%08x-%08x.'%(zlib.crc32(before),zlib.crc32(target))
    copy=marker.with_name(prefix+'0')
    backup=marker.with_name(prefix+'old')
    for state in ('staged','partial','moved','installed','newer-filter','newer-hiya','foreign','refused'):
        for q in (copy,backup,launcher):
            if q.exists(): q.unlink()
        store.write_bytes(empty)
        file.write_bytes(original)
        marker.write_bytes(before)
        config.write_bytes(b'[HIYA-CFW]\nTITLE_AUTOBOOT = 0\n')
        run('guest','edit')
        if state in ('staged','moved','partial'): copy.write_bytes(target if state!='partial' else b'R')
        if state in ('moved','installed'): marker.rename(backup)
        if state=='installed': marker.write_bytes(target)
        if state=='newer-filter': marker.write_bytes(b'External')
        if state=='newer-hiya': config.write_bytes(b'[HIYA-CFW]\nTITLE_AUTOBOOT = 0\nOTHER = 15\n')
        if state=='foreign':
            backup.write_bytes(b'Unrelated')
            run('full','import-refused')
            assert marker.read_bytes()==before and backup.read_bytes()==b'Unrelated' and store.read_bytes()!=empty
            backup.unlink()
        if state=='refused':
            for i in range(8): marker.with_name(prefix+str(i)).write_bytes(b'Unrelated')
            run('full','import-refused')
            assert marker.read_bytes()==before and store.read_bytes()!=empty
            for i in range(8):
                path=marker.with_name(prefix+str(i))
                assert path.read_bytes()==b'Unrelated'
                path.unlink()
        run('full','reopen')
        assert store.read_bytes()==empty and not backup.exists()
        if state=='partial': assert copy.read_bytes()==b'R'
        else: assert not copy.exists()
        assert marker.read_bytes()==(b'External' if state=='newer-filter' else target)
        if state=='newer-hiya':
            assert not launcher.exists() and config.read_bytes()==b'[HIYA-CFW]\nTITLE_AUTOBOOT = 0\nOTHER = 15\n'
        else: assert launcher.stat().st_size==32 and b'TITLE_AUTOBOOT = 1' in config.read_bytes()
        run('full','reopen')
    print('8 interrupted, refused or superseded filter and launcher imports passed')
