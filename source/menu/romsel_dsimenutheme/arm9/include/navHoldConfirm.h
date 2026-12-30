#pragma once
// A confirmation that takes a held button: for the one thing in the menu that
// cannot be undone (removing a game file). No hardware in here, so the host
// test drives this very code (tools/host-tests/nav_hold_confirm_test.py).
//
// The rules, each one a way a person could otherwise delete by accident:
//  - the press must be fresh: the button has to be seen up once after the
//    screen has settled, so the press that opened the screen cannot run on;
//  - letting go puts the count back to zero: taps never add up;
//  - the button with any other key down does not count, and a newly pressed
//    other key leaves (a key already down when the screen opened is ignored
//    until it is let go);
//  - a pass that took long counts as two frames at most, so a stall cannot
//    hold the button for you; a pass that took very long (the lid was shut,
//    the menu slept) leaves.
namespace NavHoldConfirm {

constexpr int HoldFrames = 60;   // about a second
constexpr int ArmFrames = 12;    // the screen is up this long before a press can begin
constexpr int MaxStep = 2;       // frames one pass may add
constexpr int AwayFrames = 20;   // a pass this long means the menu was away
constexpr int Drain = 12;        // the bar empties this fast once the button is let go

enum class Result { Waiting, Confirmed, Left };

struct State {
	bool armed = false;
	int held = 0;             // frames the button has been down in one go
	int bar = 0;              // what the bar shows, 0..HoldFrames
	int age = 0;              // frames since the screen opened
	unsigned otherWas = ~0u;  // other keys down at the last pass

	// One pass. button: the confirming button is down on the console's own
	// pad. other: the other keys down (any non-zero bit). frames: display
	// frames since the last pass. settled: the screen has finished appearing.
	Result step(bool button, unsigned other, int frames, bool settled) {
		const bool freshOther = (other & ~otherWas) != 0;
		otherWas = other;
		if (frames > AwayFrames) return Result::Left;
		if (freshOther) return Result::Left;
		const int add = frames < 1 ? 1 : frames > MaxStep ? MaxStep : frames;
		age += add;
		if (!armed) {
			if (!button && settled && age >= ArmFrames) armed = true;
		} else if (button && !other) {
			held += add;
			if (held >= HoldFrames) { bar = HoldFrames; return Result::Confirmed; }
		} else {
			held = 0;
		}
		bar = held ? held : (bar > Drain ? bar - Drain : 0);
		return Result::Waiting;
	}
};

}   // namespace NavHoldConfirm
