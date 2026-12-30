#pragma once
#include "navRenameModel.h"
namespace NavRename {
constexpr int LinesPerPage=3;
struct Run { NavSheet::Rect bounds; int x,y; std::u16string text; bool compact; };
// Exact production text placement, also rendered with the real NFTRs on host.
// Only dynamic suggestion previews shorten; the selected name has a viewport.
// Fixed controls stay whole. Refusal copy wraps across as many pages as needed.
template<class Small,class Compact,class Utf> inline std::vector<Run> layout(
        const std::string &title,const Field &field,const std::vector<Key> &keys,
        const std::vector<std::u16string> &reason,int page,unsigned age,bool menu,
        int smallHeight,int compactHeight,Small small,Compact compact,Utf utf) {
    std::vector<Run> runs;
    auto add=[&](NavSheet::Rect r,std::u16string s,bool tiny=false,bool centre=true) {
        const int w=tiny?compact(s):small(s),h=tiny?compactHeight:smallHeight;
        runs.push_back({r,centre?(r.left+r.right-w)/2:r.left,(r.top+r.bottom-h)/2,std::move(s),tiny});
    };
    add({20,17,236,35},utf(title));
    const NavSheet::Rect fr{26,menu?43:60,230,menu?63:80};
    auto draft=window(utf(field.text),198,age,!field.selectedAll && age<90,small);
    if(draft.empty() && field.text.empty())draft=u"_";
    add(fr,draft,false,false);
    for(const auto &key:keys) {
        if(key.label.empty())continue;
        auto s=utf(key.label);
        const bool tiny=key.kind==Letter || key.kind==Symbols;
        NavSheet::Rect r{key.rect.left+3,key.rect.top+1,key.rect.right-3,key.rect.bottom-1};
        if(key.kind==Suggestion) s=NavSheet::fit(s,r.right-r.left,1,small);
        add(r,s,tiny);
    }
    const int perPage=LinesPerPage;
    for(int i=0;i<perPage && page*perPage+i<int(reason.size());++i)
        add({26,84+i*smallHeight,230,84+(i+1)*smallHeight},reason[page*perPage+i],false,false);
    if(reason.size()>perPage)
        add({26,140,230,155},utf("<  "+std::to_string(page+1)+" / "+std::to_string((reason.size()+perPage-1)/perPage)+"  >"),true);
    return runs;
}
}
