#pragma once
#include "navFileOpsNames.h"
#include "graphics/navSheetLayout.h"
#include <algorithm>
#include <string>
#include <vector>

namespace NavRename {
// The single shipping editor: content-derived choices, then a compact keyboard.
inline std::vector<std::string> suggestions(const std::string &current,
        const std::vector<std::string> &titles, const std::vector<std::string> &extensions,
        const std::string &favourites = "Favorites") {
    std::vector<std::string> result;
    auto add = [&](const std::string &s) {
        if (s.empty() || NavFileOps::sameName(s,current) ||
            NavFileOps::checkNewName(s) != NavFileOps::NameProblem::None) return;
        for (const auto &old : result) if (NavFileOps::sameName(old, s)) return;
        result.push_back(s);
    };
    if (!titles.empty()) {
        std::string common = NavFileOps::sharedTitleWords(titles[0], titles[0]);
        for (size_t i = 1; i < titles.size() && !common.empty(); ++i)
            common = NavFileOps::sharedTitleWords(common, titles[i]);
        add(common);
    }
    if (!extensions.empty()) {
        bool same = true;
        for (const auto &ext : extensions) same &= NavFileOps::sameName(ext, extensions[0]);
        if (same) {
            const auto ext = NavFileOps::foldName(extensions[0]);
            if (ext == ".NDS" || ext == ".DSI") add("Nintendo DS");
            else if (ext == ".GBA") add("Game Boy Advance");
            else if (ext == ".GB" || ext == ".GBC") add("Game Boy");
            else if (ext == ".NES") add("NES");
            else if (ext == ".SFC" || ext == ".SMC") add("Super Nintendo");
        }
    }
    add(favourites);
    if (result.size() > 3) result.resize(3);
    // Keeping the original is a harmless, explicit no-op, including legacy names.
    result.push_back(current);
    return result;
}

struct Field {
    std::string text;
    bool selectedAll = true;
    bool replace(const std::string &s) {
        std::vector<uint32_t> cps;
        if (s.size() > NavFileOps::MaxPathBytes || !NavFileOps::decodeUtf8(s, cps)) return false;
        text = s; selectedAll = false; return true;
    }
    bool insert(const std::string &s) { return replace((selectedAll ? std::string() : text) + s); }
    void erase() {
        if (selectedAll) text.clear();
        else if (!text.empty()) {
            size_t at = text.size() - 1;
            while (at && ((unsigned char)text[at] & 0xc0) == 0x80) --at;
            text.erase(at);
        }
        selectedAll = false;
    }
};
enum Kind { Suggestion, Letter, Shift, Space, Erase, Symbols, Clear, Cancel, Save, MenuOptions };
struct Key { NavSheet::Rect rect; std::string label; Kind kind; int value = 0; };
inline std::vector<Key> keys(bool caps, bool symbols, const std::vector<std::string> &names,
                             const std::string &cancel, const std::string &save) {
    std::vector<Key> out;
    const int n = std::min(4, int(names.size()));
    for (int i = 0; i < n; ++i)
        out.push_back({{20+i*216/n,37,20+(i+1)*216/n-3,57},names[i],Suggestion,i});
    const char *letters[] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
    const char *signs[] = {"1234567890", "-_'()./:?", "+&!*\"<>"};
    for (int row = 0; row < 3; ++row) {
        const std::string line = symbols ? signs[row] : letters[row];
        const int width = 21, left = (256 - int(line.size())*width) / 2;
        for (size_t i = 0; i < line.size(); ++i) {
            char c = line[i]; if (!symbols && caps) c -= 'a' - 'A';
            out.push_back({{left+int(i)*width,83+row*18,left+int(i)*width+19,99+row*18},std::string(1,c),Letter});
        }
    }
    const char *labels[] = {"", "", "", symbols ? "ABC" : "123", ""};
    const Kind kinds[] = {Shift, Space, Erase, Symbols, Clear};
    for (int i = 0; i < 5; ++i)
        out.push_back({{20+i*44,138,62+i*44,154},labels[i],kinds[i]});
    out.push_back({{20,157,125,177},cancel,Cancel});
    out.push_back({{131,157,236,177},save,Save});
    return out;
}
inline int hit(const std::vector<Key> &keys, int x, int y) {
    for (size_t i=0;i<keys.size();++i) if (NavSheet::contains(keys[i].rect,x,y)) return i;
    return -1;
}
inline int move(const std::vector<Key> &keys, int from, int dx, int dy) {
    if (keys.empty()) return -1;
    if (from < 0 || from >= int(keys.size())) return 0;
    auto centre = [](NavSheet::Rect r) { return (r.left+r.right)/2; };
    const auto &r = keys[from].rect;
    int best = from, score = 100000;
    for (size_t i=0;i<keys.size();++i) {
        const auto &b = keys[i].rect;
        const int x = centre(b)-centre(r), y = b.top-r.top;
        if ((dx && (y || x*dx <= 0)) || (dy && y*dy <= 0)) continue;
        const int distance = dx ? std::abs(x) : std::abs(y)*256+std::abs(x);
        if (distance < score) { best=i; score=distance; }
    }
    return best;
}
struct Editor {
    std::vector<std::string> names;
    Field field;
    bool caps=true, symbols=false;
    int selected=0;
    explicit Editor(std::vector<std::string> choices) : names(std::move(choices)) {
        field.text=names.front();
    }
    void select(int i, const std::vector<Key> &k) {
        selected=i;
        if (k[i].kind==Suggestion) {
            field.replace(names[k[i].value]); field.selectedAll=true;
        }
    }
    // Returns Save/Cancel to the caller; every other key edits locally.
    Kind activate(const Key &key) {
        switch(key.kind) {
        case Suggestion: field.replace(names[key.value]); field.selectedAll=true; return Save;
        case Letter: field.insert(key.label); caps=false; break;
        case Shift: caps=!caps; break;
        case Symbols: symbols=!symbols; break;
        case Erase: field.erase(); break;
        case Clear: field.replace(""); break;
        case Space: field.insert(" "); break;
        default: break;
        }
        return key.kind;
    }
};

inline size_t nextScalar(std::u16string_view s,size_t at) {
    return at+((s[at]>=0xd800 && s[at]<=0xdbff && at+1<s.size() &&
                s[at+1]>=0xdc00 && s[at+1]<=0xdfff)?2:1);
}
// Lossless word wrapping; unlike the generic sheet fitter, never ellipsizes
// a refusal. Preserve every scalar, including explicit paragraph breaks.
template<class Measure> inline std::vector<std::u16string> lines(std::u16string_view s,int width,Measure measure) {
    std::vector<std::u16string> out;
    while (!s.empty()) {
        size_t end=0,space=0;
        while(end<s.size() && s[end]!='\n') {
            const size_t next=nextScalar(s,end);
            if(end && measure(s.substr(0,next))>width) break;
            end=next;
            if(s[end-1]==' ') space=end;
        }
        if(end<s.size() && s[end]!='\n' && space) end=space;
        out.emplace_back(s.substr(0,end));
        s.remove_prefix(end);
        if(!s.empty() && s[0]=='\n') s.remove_prefix(1);
    }
    if(out.empty())out.emplace_back();
    return out;
}
// Selected names slowly scroll in the full-width field; while typing show the
// tail and caret immediately. Whole scalars only, without changing the value.
template<class Measure> inline std::u16string window(std::u16string_view s,int width,unsigned age,bool tail,Measure measure) {
    size_t start=0;
    if(tail) {
        while(start<s.size() && measure(s.substr(start))>width)start=nextScalar(s,start);
    } else if(measure(s)>width && age>90) {
        size_t steps=(age-90)/12;
        size_t count=0;for(size_t i=0;i<s.size();i=nextScalar(s,i))++count;
        steps%=count+12;
        while(steps-- && start<s.size())start=nextScalar(s,start);
    }
    size_t end=start;
    while(end<s.size()) {
        const size_t next=nextScalar(s,end);
        if(measure(s.substr(start,next-start))>width)break;
        end=next;
    }
    return std::u16string(s.substr(start,end-start));
}
}
