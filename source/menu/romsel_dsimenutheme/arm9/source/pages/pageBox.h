#pragma once
// The game's box, behind the line "Box" of its page (pageGame.h). The box itself stands on the upper screen; here are the two things that lie in it, and what A and B
// do with them at this moment: shut (A opens it), open (A takes out what is chosen, B shuts it), in the hand (A plays or reads, B puts it back).
#ifdef WIDE_TILES
#include "tilePages.h"
namespace BoxPage {
enum View : u8 { Shut, Open, Hand };
struct Is {                           // the box as it stands now
	u8 view = Shut;
	s8 chosen = -1;                   // 0 the manual, 1 the game card, -1 neither can be
	bool stands = false;              // it is there: the lid can open
	bool busy = false;                // the lid is still moving, or the box comes round first
	bool loading = true;              // what is in it is still being read
	bool manual = false;              // there is one in it
	u8 taken = 0;                     // what can be taken out: 1 the manual, 2 the card
	bool reads = false;               // the manual has pages
	bool resume = false, cover = false;      // the game waits; the large cover can be looked at
	bool operator==(const Is &o) const { return view == o.view && chosen == o.chosen && stands == o.stands && busy == o.busy && loading == o.loading && manual == o.manual && taken == o.taken && reads == o.reads && resume == o.resume && cover == o.cover; }
};
enum Strip : u8 { None, Hands, HandsCover };      // the keys for the box, named on the upper screen: turn, zoom, spin, and the large cover
// ---- from the program
Is   is();
bool take();                          // A. true: the manual lies in the hand, to be read
void back();                          // B
void choose(int thing);
void hands();                         // the keys and the pen that are held turn it and bring it closer; once a refresh
void spin();                          // it turns by itself again
void strip(Strip);
std::unique_ptr<TileSheet> cover();   // the large cover's page
enum Out { Read = 20, Start };        // TilePages::out(): what the player wants now
// ---- opens: the lid opens as soon as the box stands. manual: there is one, for as long as nobody has looked into the box
std::unique_ptr<TileSheet> page(std::u16string title, std::u16string maker, bool manual, bool opens);
}
#endif
