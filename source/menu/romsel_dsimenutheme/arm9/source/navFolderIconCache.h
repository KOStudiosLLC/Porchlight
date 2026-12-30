#pragma once
#include <cstdint>
#include <cstring>
#include <string>

// One page of converted static folder icons: about 23KB, never full banners
// or ROM metadata. Animated banner files keep their original loader.
class NavFolderIconCache {
    struct Entry { std::string key; int kind=0; uint8_t icon[512]; uint16_t palette[16]; };
    Entry entries[40]; unsigned next=0;
public:
    bool load(const char *key, int &kind, void *icon, void *palette) const {
        for(const auto &e:entries)if(e.key==key) {
            kind=e.kind;std::memcpy(icon,e.icon,512);std::memcpy(palette,e.palette,32);return true;
        }
        return false;
    }
    // Would load() answer for this key? Nothing is copied.
    bool has(const char *key) const {
        for(const auto &e:entries)if(e.key==key)return true;
        return false;
    }
    void save(const char *key,int kind,const void *icon,const void *palette) {
        if(kind==2)return;
        auto &e=entries[next++%40];e.key=key;e.kind=kind;
        std::memcpy(e.icon,icon,512);std::memcpy(e.palette,palette,32);
    }
    // icons/ changed under us: every verdict goes.
    void forget() { for(auto &e:entries){e.key.clear();e.kind=0;} next=0; }
};
