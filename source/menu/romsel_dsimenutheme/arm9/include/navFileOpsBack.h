#pragma once
// The way back of a move and of a folder made of two games (navUndo.cpp): planned from the card like any other change, and then only this.
#include "navFileOps.h"

namespace NavFileOps {
struct RowBefore {
	std::vector<std::string> laid;   // the order somebody had laid by hand in the folder the change was made in; empty: nobody had
	bool toHadNone = false;          // the move wrote an order for the folder it went to, which had none
};

// Asked before a change, of the orders as they are then.
template<class Orders> bool givesFirstOrder(const Plan &plan, Orders &orders) {
	return plan.op == Op::Move && std::any_of(plan.notes.begin(), plan.notes.end(), [&](const Note &n) { return n.kind == NoteKind::OrderSet && samePath(n.a, plan.to); }) && !orders.has(plan.to);
}

// `back` as planned for `done`, `name` the tile that goes back to its place. Only the files that went come back: a save that lay there before (a deleted game's
// of the same name) stays, and so does a picture that the folder's new name had before. And only the one tile is laid, not the whole order: one that lies aside stays aside, and a long one does not fill the journal.
// Not inline: the menu's 13.8 KB stack is deepest in the planning, and this runs after it.
__attribute__((noinline)) inline void onlyWhatWent(Plan &back, const Plan &done, const std::string &name, const RowBefore &before) {
	const auto at = std::find(before.laid.begin(), before.laid.end(), name);
	const int pos = at == before.laid.end() ? -1 : int(at - before.laid.begin());
	const NoteKind kind = pos < 0 ? NoteKind::OrderRemove : NoteKind::OrderInsert;
	if (done.op == Op::Move || done.op == Op::Rename) {
		auto &steps = back.steps;
		steps.erase(std::remove_if(steps.begin(), steps.end(), [&](const Step &s) {
			return s.kind == StepKind::Rename && std::none_of(done.steps.begin(), done.steps.end(), [&](const Step &d) { return d.kind == StepKind::Rename && samePath(d.b, s.a); });
		}), steps.end());
		if (done.op == Op::Rename) return;
		for (Note &n : back.notes)
			if (n.kind == NoteKind::OrderInsert) { n.kind = kind; n.pos = pos; }
		if (!before.toHadNone) return;
		back.notes.emplace_back();
		back.notes.back().kind = NoteKind::OrderSet;   // with an empty list: it has none again
		back.notes.back().a = done.to;
	} else if (!before.laid.empty() && !back.more) {   // (in parts: it stands beside the other one)
		back.notes.emplace_back();
		Note &n = back.notes.back();
		n.kind = kind; n.a = done.from; n.b = name; n.pos = pos;
	}
}
}
