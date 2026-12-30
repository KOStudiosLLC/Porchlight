#pragma once
// porchRadio.h - the one place that turns the radio on and off, and the one rule that no program is started beside a radio that is not off.
// On a real console a program started while the wireless manager was still coming up (or going down) froze: the next program finds an ARM7 whose
// wireless hardware is in the middle of something. The manager itself takes no order in that state. So a start is not something that is done after
// "turn it off": it is something that is ALLOWED, by release(), and only when the manager itself has said Stopped after the radio was locked.
//
//   Off      -> on() -> Coming -> Up -> off() -> Going -> Off
//   lock()   from any of them: from now on on() does nothing, and the way goes to Off by itself. There is no unlock: the program that follows, or the
//            menu that starts again, begins anew.
// release() is Go only with: locked, the manager says Stopped, after it was seen to take the last order to come on (an
// order that was given just before the lock may still be on its way), and it said so in two pictures in a row. After kPatience it says Never: then nothing may be started from here, only the menu itself again.
#include <cstdint>

namespace PorchUpdate {
enum class Manager : uint8_t { Stopped, Between, Started };     // what the ARM7's side says: nothing on; coming or going; on, whatever it does
struct RadioHands {                                             // the console's calls, or the desk's
	Manager (*says)(void *);
	bool (*start)(void *);                                  // manager on, then connect as the console's own settings say. False: it took no such order
	void (*stop)(void *);                                   // takes effect only while Started
	bool (*connected)(void *);                              // an address is there
	bool (*hopeless)(void *);                               // it gave up by itself
	void *ctx;
};
class Radio {
public:
	enum State : uint8_t { Off, Coming, Up, Going };
	enum Start : uint8_t { Wait, Go, Never };
	static constexpr uint32_t kPatience = 3000, kJoin = 30000;
	explicit Radio(const RadioHands &h) : hand(h) {}
	bool on(uint32_t ms) {                                  // false: not now
		if (locked || state != Off || hand.says(hand.ctx) != Manager::Stopped) return false;
		if (!hand.start(hand.ctx)) return false;                // nothing came on: nothing is owed, and it still counts as off
		used = owed = true; state = Coming; since = ms; return true;
	}
	void off(uint32_t ms) { if (state == Coming || state == Up) { state = Going; since = ms; } }
	void lock(uint32_t ms) { if (!locked) { locked = true; lockedAt = ms; calm = 0; off(ms); } }
	// Once a picture.
	void step(uint32_t ms) {
		const Manager m = hand.says(hand.ctx);
		if (m != Manager::Stopped) owed = false;
		if (state == Coming) {
			if (hand.connected(hand.ctx) && m == Manager::Started) state = Up;
			else if (hand.hopeless(hand.ctx) || ms - since > kJoin) off(ms);
		} else if (state == Up && !hand.connected(hand.ctx)) off(ms);
		if (state == Going) {
			if (m == Manager::Started) { hand.stop(hand.ctx); }                     // said again as long as it is on: an order in between is lost
			else if (m == Manager::Stopped && !owed) state = Off;
		}
		calm = locked && state == Off && m == Manager::Stopped ? (uint8_t)(calm < 2 ? calm + 1 : 2) : 0;
	}
	Start release(uint32_t ms) const {
		if (!locked) return Wait;
		if (!used && hand.says(hand.ctx) == Manager::Stopped) return Go;                // never on since the menu began: nothing to wait for
		if (calm >= 2 && hand.says(hand.ctx) == Manager::Stopped) return Go;
		return ms - lockedAt > kPatience ? Never : Wait;
	}
	State now(void) const { return state; }
	bool isLocked(void) const { return locked; }
private:
	RadioHands hand; State state = Off; bool locked = false, used = false, owed = false;   /* owed: it was told to come on and has not been seen to do so: "stopped" says nothing yet */ uint8_t calm = 0; uint32_t since = 0, lockedAt = 0;
};
} // namespace PorchUpdate
