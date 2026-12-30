#pragma once
#include "navFileOps.h"

namespace NavFileOps {
// No writes in queue(). The caller services ONE start/next only at its quiet
// card-budget point. Keeping this owner pure lets the host test enforce that
// a queued drop and a cancelled lift cannot touch the card.
class Session {
public:
 Session(Io &io, Notes &notes) : io_(io), runner_(io, notes) {}
 bool queue(const Outcome &out) {
  if (busy_ || out.refusal) return false;
  then_ = out.first.empty() ? Plan() : out.plan;
  plan_ = out.first.empty() ? out.plan : out.first.front();
  went_ = Plan();
  moved_ = total_ = 0;
  if (plan_.op == Op::MoveAllOut) {
   Folder folder;
   if (readFolder(io_, plan_.from, folder))
    total_ = folder.lists[0].size() - folder.hasSaves - folder.hasRamdisks + folder.lists[1].size() + folder.lists[2].size();
  }
  result_ = Result();
  busy_ = true;
  started_ = false;
  return true;
 }
 bool busy() const { return busy_; }
 void cancelQueued() { if (!started_) busy_ = false; }
 bool stopped() {   // it cannot go on: true, it is over
  result_ = Result();
  result_.kind = started_ ? Result::Unfinished : Result::Refused;
  result_.refusal = refuse(started_ ? Why::Unfinished : Why::CardError);
  busy_ = false;
  return true;
 }
 const Result &result() const { return result_; }
 const Plan &plan() const { return plan_; }
 // What Outcome::first took away for good on the way, said once; no name: nothing.
 Plan went() { Plan p; std::swap(p, went_); return p; }
 unsigned completed() const { return completed_; }
 unsigned moved() const { return moved_; }
 unsigned total() const { return total_; }
 bool service(bool writeQuiet, const Context &context, void (*committed)(const Plan &) = nullptr) {
  if (!busy_ || !writeQuiet) return false;
  const bool forward = started_ && !runner_.undoing();
  const size_t before = started_ ? runner_.stepIndex() : 0;
  bool more = started_ ? runner_.next() : runner_.start(plan_);
  if (forward && !runner_.undoing() && runner_.stepIndex() > before && before < plan_.steps.size()
      && plan_.steps[before].kind == StepKind::Rename) ++moved_;
  started_ = true;
  if (more) return false;
  result_ = runner_.result();
  if (result_.kind == Result::Done) {
   if (committed) committed(plan_);
   ++completed_;
   if (!then_.steps.empty()) {   // what had to go before is done (Outcome::first)
    went_ = plan_;
    plan_ = then_;
    then_ = Plan();
    started_ = false;
    return false;
   }
   if (plan_.more) {
    const auto next = Planner(io_, context).moveAllOut(plan_.to, plan_.name, plan_.insideOrder);
    if (!next.refusal) {
     plan_ = next.plan;
     started_ = false;
     return false;
    }
    // Leave Continue open: boot either retries card trouble or closes the
    // batch with a truthful Stopped message. No unjournalled cleanup here.
    result_.kind = Result::Unfinished;
    result_.refusal = next.refusal;
   }
  }
  busy_ = false;
  return true;
 }
private:
 Io &io_;
 Runner runner_;
 Plan plan_, then_, went_;
 Result result_;
 bool busy_ = false, started_ = false;
 unsigned completed_ = 0;
 unsigned moved_ = 0, total_ = 0;
};

// Capture ALL completed note applications, including intermediate recovery
// parts, not just Recovery::plan (which can describe the first batch part).
class FollowNotes final : public Notes {
public:
 FollowNotes(Io &io, const NoteFiles &files) : files_(io, files), io_(io), paths_(files) {}
 Err settle() override {
  const Err e=files_.settle();
  return e==Err::Ok?files_.readSettingsFollow(savedSettings):e;
 }
 Err settingsSaved() {
  const Err e=files_.settingsSaved();
  if(e==Err::Ok)savedSettings=IniText();
  return e;
 }
 IniText savedSettings;
 Err twoNames(const std::string &path, uint32_t id) override { return files_.twoNames(path, id); }
 Err apply(const std::vector<Note> &notes) override {
  // A fresh install may not have extras/ yet. Settle every replacement
  // BEFORE allocating a parent, then create only these fixed note folders.
  Err ready = files_.settle();
  if (ready != Err::Ok) return ready;
  ready = files_.deleted(notes);   // needs no room; the folders below may
  if (ready != Err::Ok) return ready;
  for (const auto *path : {&paths_.order, &paths_.library, &paths_.recentlyPlayed, &paths_.timesPlayed}) {
   if (path->empty()) continue;
   ready = ensureFolder(parentOf(*path));
   if (ready != Err::Ok) return ready;
  }
  Err e = files_.apply(notes);
  if(e==Err::Ok)e=files_.readSettingsFollow(savedSettings);
  if (notesSettled(e)) pending.insert(pending.end(), notes.begin(), notes.end());
  return e;
 }
 std::vector<Note> pending;
private:
 Err ensureFolder(const std::string &path) {
  Info info;
  if (!io_.info(path, info)) return Err::Failed;
  if (info.exists) return info.dir ? Err::Ok : Err::Failed;
  if (isRoot(path)) return Err::Missing;
  const Err parent = ensureFolder(parentOf(path));
  return parent == Err::Ok ? io_.makeDir(path) : parent;
 }
 FileNotes files_;
 Io &io_;
 NoteFiles paths_;
};
}
