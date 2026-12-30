#pragma once
// navLiftHint.h - "X Move" in the title box's small line, on a tile that has rested, until X has lifted once.
//
// X lifts and no sign says so: the bar has no room for it (lanes/NUI-J/CROSSED.md). So the small line of a tile the hand rests
// on says it, in place of the maker's name. When it may be said is asked of the registry by the caller (iconTitle.cpp): only
// where X lifts. Plain C++, no libnds: tools/host-tests/lift_hint_test.py runs this file.
#include <string>
#include <string_view>

class NavLiftHint {
public:
    static constexpr unsigned Rest = 120;   // refreshes: two seconds
    // The title of the row's chosen entry is being written: does its small line say it? A title written anew for the entry
    // that says it already (a sheet has closed, the row came back) says it at once; another entry's has to rest first.
    // `free`: the small line has nothing of its own to say that matters more, for as long as this title stands.
    bool title(std::string_view entry, unsigned now, bool free, bool lifts) {
        shown = free ? entry : std::string_view(); at = now;
        if (!free || !lifts) return false;
        if (said != entry) said.clear();
        return !said.empty();
    }
    // The loop at rest, with that title on screen: true once, when its line has to be written with the hint.
    bool due(unsigned now, bool lifts) {
        if (!lifts || shown.empty() || said == shown || now - at < Rest) return false;
        said = shown;
        return true;
    }
private:
    std::string shown, said;
    unsigned at = 0;
};
