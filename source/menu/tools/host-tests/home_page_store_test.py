#!/usr/bin/env python3
"""Interrupt every part of a paused Settings edit, and reopen from card bytes alone."""
import desk_gate
import os
import subprocess
import tempfile
from pathlib import Path

root=Path(__file__).resolve().parents[2]
real=os.environ.get('HOME_PAGE_LOADER')
flags=['-I'+str(root/'universal/include')]
if real:
    loader=Path(real)/'retail/common/include'
    assert (loader/'homeSettingsRecord.h').read_bytes()==(root/'universal/include/common/homeSettingsRecord.h').read_bytes()
    flags += ['-I'+str(loader),'-DPAGE_REAL_LOADER']
test=r'''
#include <cassert>
#include <cstdio>
#include <cstring>
#include "common/homePageChanges.h"
#ifdef PAGE_REAL_LOADER
#include "home_settings_service.h"
#endif
using namespace HomePageStore;
using Pair = std::array<uint8_t,1024>;
struct Card {
    std::array<Pair, Slots> pairs{};
    unsigned writes = 0, stop = Slots, torn = 0;
    bool refuse = false;
    Journal scan() const {
        Journal log;
        for (unsigned i = 0; i < Slots; ++i) assert(log.see(First+i,pairs[i].data()));
        assert(log.finish());
        return log;
    }
    uint8_t *sector(unsigned n) {
        assert(n >= First*2 && n < End*2);
        return pairs[n/2-First].data()+512*(n%2);
    }
    bool commit(unsigned slot,uint8_t *in) {
        assert(hgsRecordValid(in));
#ifdef PAGE_REAL_LOADER
        HsvSettingsMap map{};
        map.magic=HGS_MAP_MAGIC;
        for (unsigned i=0; i<HGS_STORE_SECTORS; ++i) map.sectors[i]=i;
        map.crc=hgsMapCrc(&map);
        HgsRecordWork work{}; work.enabled=1;
        memcpy(work.candidate,in,512);
        HgsRecordIo io={this,
            [](void *ctx, uint32_t n, uint8_t *data) {
                memcpy(data,static_cast<Card*>(ctx)->sector(n),512); return 1;
            },
            [](void *ctx, uint32_t n, const uint8_t *data) {
                auto &c=*static_cast<Card*>(ctx);
                if (c.writes++==c.stop || c.refuse) { memcpy(c.sector(n),data,c.torn); return 0; }
                memcpy(c.sector(n),data,512); return 1;
            }, [](void *) {return 1;}
        };
        return hgsCommitRecord(&map,slot,&work,&io)==HGA_SD_OK;
#else
        assert(hgsRecordChoose(sector(slot*2),sector(slot*2+1))==-1);
        if (writes++==stop || refuse) {
            memcpy(sector(slot*2),in,torn);
            return !memcmp(sector(slot*2),in,512);
        }
        memcpy(sector(slot*2),in,512);
        return true;
#endif
    }
    bool save(const Bytes &b) { return scan().append(b,[this](unsigned s,uint8_t *p){return commit(s,p);}); }
};
int main() {
    Card original;
    // A game's record in the middle of the range and a damaged pair are unavailable.
    int32_t zero[HGS_NUM_VALUES]={};
    assert(hgsRecordBuild(original.pairs[2].data(),"A game.nds",1,1,zero));
    original.pairs[4][818]=173;
    Values before{}, after{};
    before[24]="-1"; after[24]="3"; after[68]="The first theme";
    Changes first;
    first.origin[Settings]=sum(std::string("menu file one"));
    first.origin[Bootstrap]=sum(std::string("bootstrap file"));
    assert(first.update(before,after));
    auto old=first.encode(); assert(!old.empty() && old.size() < Part);
    assert(original.save(old)); assert(original.scan().current==old);
    // A page record with a non-empty partner cannot be reclaimed.
    for (bool otherValid : {false,true}) {
        Card bad=original;
        auto *other=bad.pairs[0].data()+512;
        if (otherValid) assert(hgsRecordBuild(other,"Another game.nds",1,1,zero));
        else other[362]=3;
        Journal check;
        assert(!check.see(First,bad.pairs[0].data()));
        assert(check.free.empty() && check.pieces.empty());
    }
    auto next=first;
    next.chosen[68]=std::string(255,'A'); next.chosen[72]=std::string(255,'f');
    next.chosen[90]="282"; next.chosen[86]="true";
    Bytes data=next.encode();
    unsigned parts=(data.size()+Part-1)/Part;
    assert(parts>=4);
    for (unsigned i=0;i<parts;++i) for (unsigned tear : {0u,4u,17u,52u,96u,151u,240u,512u}) {
        Card card=original;
        card.stop=i+card.writes; card.torn=tear;
        bool ok=card.save(data);
        auto fresh=card.scan();
        assert(fresh.current==(ok ? data : old));
        assert(card.pairs[2]==original.pairs[2] && card.pairs[4]==original.pairs[4]);
        assert(card.save(data));
        fresh=card.scan(); assert(fresh.current==data);
    }
    Card blocked=original; blocked.refuse=true;
    assert(!blocked.save(data) && blocked.pairs==original.pairs);
    for (auto &pair:blocked.pairs) if (pair[0]==0) pair[510]=1;
    unsigned asked=blocked.writes;
    assert(!blocked.save(data) && blocked.writes==asked);
    assert(!blocked.save(Bytes(Limit+1,'x')) && blocked.writes==asked);
    Card repeat=original;
    for (int i=0;i<10;++i) {
        first.chosen[24]=std::to_string(i);
        assert(repeat.save(first.encode()));
        assert(repeat.scan().current==first.encode());
    }
    Changes loaded;
    assert(loaded.decode(data));
    assert(loaded.accepts(Settings,sum(std::string("menu file one"))));
    loaded.against(Settings,sum(std::string("newer menu file")));
    assert(!loaded.has(Settings) && loaded.has(Bootstrap));
    assert(loaded.accepts(Bootstrap,sum(std::string("bootstrap file"))));
    assert(loaded.chosen[90]=="282" && loaded.chosen[68].empty());
    for (auto &f:fields) {
        Changes all;
        all.chosen[f.id]=f.group==Gba?"true":"1";
        Changes reread;
        assert(reread.decode(all.encode()) && reread.chosen==all.chosen);
    }
    for (auto bad : {"..","x/y","x:y","line\nnext","c\\d"}) {
        Changes c; c.chosen[68]=bad; assert(c.encode().empty());
    }
    for (size_t n=1;n<data.size();++n) {
        Bytes b=data; b.resize(n);
        Changes trial;
        if (trial.decode(b)) assert(trial.encode()==b);
    }
    printf("%u interrupted writes, 10 successive edits, full and refused store, game pair untouched, newer file wins, %u field IDs\n",
           parts*8,unsigned(Count));
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)
    (path/'test.cpp').write_text(test)
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-O1','-Wall','-Wextra','-Werror',
                    '-fsanitize=address,undefined','-fno-sanitize-recover=all',*flags,str(path/'test.cpp'),'-o',str(path/'test')],check=True)
    subprocess.run([str(path/'test')],check=True,timeout=60)
    if real: print("Used the loader's real hgsCommitRecord and record codec")
