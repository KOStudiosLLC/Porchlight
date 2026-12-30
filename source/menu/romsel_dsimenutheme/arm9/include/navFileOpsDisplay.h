#pragma once
#include "navFileOps.h"
#include "navGameTitle.h"

// UI labels only. Never change the plan's names, steps, identities or notes.
namespace NavFileDisplay {
struct Label { std::string title, detail; };
template<class ReadTitle>
Label game(NavFileOps::Io &io, const NavFileOps::Context &ctx, const std::string &folder,
           const std::string &name, ReadTitle readTitle, const std::string &known = {}) {
 using namespace NavFileOps;
 Label label{known.empty() ? readTitle(join(folder,name)) : known, {}};
 if (label.title.empty()) label.title=NavGameTitle::stem(name);
 std::vector<DirEntry> entries;
 if (io.list(folder,entries)) for (const auto &entry : entries) {
  if (entry.dir || !isGame(ctx,entry.name) || sameName(entry.name,name)) continue;
  auto other=readTitle(join(folder,entry.name));
  if (other.empty()) other=NavGameTitle::stem(entry.name);
  if (foldName(other)==foldName(label.title)) { label.detail=name; break; }
 }
 return label;
}
template<class ReadTitle>
NavFileOps::Refusal refusal(NavFileOps::Io &io, const NavFileOps::Context &ctx,
 NavFileOps::Refusal r, const std::string &source, const std::string &destination,
 ReadTitle readTitle, const std::string &item = {}, const std::string &known = {}) {
 using namespace NavFileOps;
 if (!r) return r;
 auto resolve=[&](std::string &name, bool primary) {
  const std::string raw=primary && !item.empty() && name==known ? item : name;
  if (!isGame(ctx,raw)) return;
  const bool clash=r.why==Why::NameTaken;
  const std::string folders[]={clash ? destination : source, clash ? source : destination};
  for (const auto &folder : folders) {
   if (folder.empty()) continue;
   Info info;
   if (!io.info(join(folder,raw),info) || !info.exists) continue;
   if (info.dir) return; // a folder named e.g. "Games.nds" is NOT a game
   const auto label=game(io,ctx,folder,raw,readTitle,primary && folder==source ? known : std::string());
   name=label.title;
   if (!label.detail.empty()) { if (!r.detail.empty()) r.detail+='\n'; r.detail+=label.detail; }
   return;
  }
  // A gone/deleted game has no readable banner; a journalled display title is
  // still valid. Otherwise the specified filename-stem fallback is truthful.
  name=primary && !known.empty() ? known : NavGameTitle::stem(raw);
 };
 switch (r.why) {
 case Why::NameTaken: case Why::SharedSave: case Why::SharedName:
 case Why::TooDeep: case Why::Gone: case Why::Busy:
  resolve(r.name,true);
  if (r.why==Why::SharedSave || r.why==Why::SharedName) resolve(r.other,false);
  break;
 default: break; // saves, folders and card errors retain their own names
 }
 return r;
}
}
