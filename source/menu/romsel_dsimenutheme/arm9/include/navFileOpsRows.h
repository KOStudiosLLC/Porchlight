#pragma once
#include "navFileOps.h"
#include "navFolderOrder.h"

// A transaction's view, not another filesystem cache. Only rows already known
// to Browse are kept. A completed journal part changes them; an undone part
// never does. The ordinary filesystem hooks still invalidate the real cache.
// Publish these rows AFTER the last part and owner reload, under fresh cache
// signatures. No readdir, global sort, loading screen or speculative mutation.
namespace NavFileOps {
template<class Entry> class Rows {
public:
 struct Row { std::string folder; std::vector<Entry> entries; };
 std::vector<Row> rows;
 std::vector<std::string> was;   // the way back of a change: the row of plan.to as it stood before it, by name
 void clear() { rows.clear(); was.clear(); }
 Row *find(const std::string &folder) {
  for (auto &row : rows) if (samePath(row.folder, folder)) return &row;
  return nullptr;
 }
 void keep(const std::string &folder, const std::vector<Entry> &entries) {
  if (auto *row = find(folder)) row->entries = entries;
  else rows.push_back({folderForm(folder), entries});
 }
 // read(path, entry, visible) reads just one changed name, never its siblings.
 template<class Read> bool changed(const std::string &path, Read read) {
  auto *row = find(parentOf(path));
  if (!row) return true;
  Entry entry;
  bool visible = false;
  if (!read(path, entry, visible)) return false;
  auto &entries = row->entries;
  auto it = std::find_if(entries.begin(), entries.end(), [&](const Entry &e) { return sameName(e.name, nameOf(path)); });
  if (!visible) { if (it != entries.end()) entries.erase(it); }
  else if (it != entries.end()) *it = entry;
  else entries.push_back(entry);
  return true;
 }
 template<class Read> bool committed(const Plan &plan, Read read) {
  // Apply the core's SAME order edits to a temporary order for the live rows,
  // even if they had no hand-made order on disk. This preserves every untouched
  // neighbour and puts a replacement exactly where its old folder/game stood.
  IniText order;
  for (const auto &row : rows)
   order.set(Edit::OrderSection, row.folder, joinNames(NavFolderOrder::namesOf(row.entries,
    [](const Entry &e) -> const std::string & { return e.name; })));
  for (const auto &note : plan.notes) Edit::order(order, note);
  for (const auto &step : plan.steps) {
   if (step.kind == StepKind::MakeDir && !find(step.a)) {
    Entry back; back.name = ".."; back.isDirectory = true;
    keep(step.a, {back});
   }
   if (step.kind == StepKind::Rename) {
    for (auto &row : rows) {
     std::string to;
     if (rekeyed(row.folder, step.a, step.b, true, to)) row.folder = to;
    }
   } else if (step.kind == StepKind::RemoveDir) {
    rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const Row &row) { return within(row.folder, step.a); }), rows.end());
   }
   if (!changed(step.a, read)) return false;
   if (step.kind == StepKind::Rename && !changed(step.b, read)) return false;
  }
  for (auto &row : rows) {
   std::string names;
   order.get(Edit::OrderSection, row.folder, names);
   auto saved = splitNames(names);
   saved.insert(saved.begin(), "..");
   NavFolderOrder::applySaved(row.entries, saved, [](const Entry &e) -> const std::string & { return e.name; });
  }
  if (!was.empty() && was.front() != "..") was.insert(was.begin(), "..");   // the way up stays first, where wayUp() finds it
  if (Row *row = was.empty() ? nullptr : find(plan.to)) NavFolderOrder::applySaved(row->entries, was, [](const Entry &e) -> const std::string & { return e.name; });
  return true;
 }
};
}
