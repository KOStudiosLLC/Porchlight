#pragma once
// THE ORDER THE GAMES STAND IN, chosen on the row (SELECT, "Sort"): its values, which of them a place offers, and their words.
// One setting for every folder (SORT_METHOD, as in Settings). "Custom" alone belongs to a folder, since it is made there with X:
// offered only where there is one, first, and in force until another is chosen there. Then it is put aside, not forgotten.
// Folders and letters never follow it (navListing.h: folders first, by name or as laid by hand). Pure: nav_order_test.py runs it.
#include <cstdint>
#include <initializer_list>

namespace NavOrder {
enum class By : uint8_t { Mine, Name, Recent, Played, Type };
struct Here { bool mine = false, aside = false, types = false; };   // a hand-made order; put aside; other files than games are listed
struct Offer { By by[5]; int n = 0; };

inline Offer offered(const Here &h) {
	Offer o;
	if (h.mine) o.by[o.n++] = By::Mine;
	for (By b : {By::Name, By::Recent, By::Played}) o.by[o.n++] = b;
	if (h.types) o.by[o.n++] = By::Type;
	return o;
}
// sortMethod: TWLSettings' (0 alphabetical, 1 recent, 2 most played, 3 file type, 4 custom: by name, where nothing is laid by hand).
inline By inForce(const Here &h, int sortMethod) {
	if (h.mine && !h.aside) return By::Mine;
	return sortMethod == 1 ? By::Recent : sortMethod == 2 ? By::Played : sortMethod == 3 && h.types ? By::Type : By::Name;
}
inline int method(By b, int now) { return b == By::Mine ? now : b == By::Recent ? 1 : b == By::Played ? 2 : b == By::Type ? 3 : 0; }
inline By step(const Offer &o, By now, int by) {
	int at = 0;
	while (at < o.n && o.by[at] != now) ++at;
	return o.by[(at + by + o.n) % o.n];
}
inline const char *says(By b) {
	return b == By::Mine ? "Custom" : b == By::Recent ? "Recently played" : b == By::Played ? "Most played" : b == By::Type ? "File type" : "Name";
}
}
