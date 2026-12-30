// Writing a name on the lower screen: a folder's or a game's. Everything but the drawing: which key stands where, how the direction pad and the pen go from key
// to key, capitals, accents, taking back, the words offered, how the name stands in the title box, and what comes out. It never touches the card: whoever
// opened it gets the name and hands it to NavFileOps::Planner::rename(). Host test: tools/host-tests/write_name_test.py. Built in with WIDE_TILES=1.
//
//   twelve columns of 20 dots, so up and down always lead straight
//   Q W E R T Y U I O P [erase]      - the name grows in the title box above; while nothing is written the old one stands there, pale
//   A S D F G H J K L [é] [done]     - [é] shows the next form of the letter just written and turns it into that
//   [⇧] Z X C V B N M [space] [123]  - A writes, B takes back and, with nothing written, leaves; START is done
//   one to four words                - X ⇧, Y é, R space, L 123; the drawing puts those signs on the keys
#pragma once
#include <nds/ndstypes.h>
#include <string>
#include <string_view>
#include <vector>

namespace WriteName {
constexpr int Cols = 12, Rows = 3, WordRow = 3, Words = 4;
constexpr int KeysX = 9, KeyStep = 20, KeysY = 53, RowStep = 25, KeyHigh = 22, WordsY = 131, WordHigh = 24;   // dots on the lower screen; a key is 20 * wide - 2
// Where the rows of keys stand: as above, or closer where a theme keeps its high title box.
struct Place { u8 y = KeysY, step = RowStep, high = KeyHigh, wordsY = WordsY, wordHigh = WordHigh; static Place under(int top, int end); };
constexpr int WordPad = 4;                               // from a word's tile to its letters, on both sides

enum class Kind : u8 { Letter, Erase, Form, Done, Capital, Space, Signs, Word };
struct Key {
	Kind kind; u8 row, col, wide;                        // the first of its columns, and how many
	char16_t letter;                                     // Letter, Form: what it writes now
	u8 top = 0, high = 0;
	int x() const { return KeysX + KeyStep * col; }
	int y() const { return top; }
	int width() const { return KeyStep * wide - 2; }
	int height() const { return high; }
};
enum class Did : u8 { Nothing, Step, Write, Word, Erase, Turn, Bump, Done, Back };    // for the sound, and for whoever waits. Turn: capitals, signs, a letter's form
enum class Why : u8 { None, Taken, Kept, Refused };      // Taken: something here has this name. Kept: the menu or computers keep it for themselves. Refused: the card's planner said no

struct Source {                                          // names, read only while the page is open; they must not move meanwhile
	virtual int inside() { return 0; }                   // the games in the folder being named
	virtual std::string_view insideName(int) { return {}; }
	virtual int beside() { return 0; }                   // everything in the row, the thing being named too
	virtual std::string_view besideName(int) { return {}; }
	virtual bool drawn(char16_t) { return true; }        // the letters in use have this one
	virtual int wide(std::u16string_view) = 0;           // in the letters the words are written in, dots
	virtual ~Source() {}
};
struct Start {
	std::string name;                                    // as it stands on the card, a game's with its ending
	bool game = false;                                   // the ending is not shown and comes back by itself
	bool fresh = false;                                  // a folder just made: Done with nothing written takes the name it has
	std::vector<std::string> whole;                      // whole names worth offering before anything is written, best first (NavRename::suggestions, nameFrom)
	std::string usual;                                   // usual words for a folder in the menu's language, spaces between
	std::string language;                                // "de": its own accents come first
	int room = 255;                                      // bytes the whole name may have, roomFor()
};
int roomFor(const std::string &folder, bool game, int longestInside = 0);     // so that every path stays one the menu can start and save (NavFileOps::MaxPathBytes)
std::string nameFrom(std::string_view title);            // a game's own title as a name the card can take: "Zelda:\nSpirit Tracks\nNintendo" is "Zelda - Spirit Tracks"
char16_t capitalOf(char16_t);

struct Lines { std::u16string line[2]; int count = 0; bool old = false, cut = false; };   // old: pale, nothing is written yet. cut: the beginning is left out, "..." stands for it. The caret stands behind the last one

class Writer {
public:
	Writer(Source &, const Start &);
	void place(const Place &p) { place_ = p; ++change_; }    // before the first key
	// ---- vertical blank: one sample of the pad and the pen a refresh, KEY_ bits; the pen's place with KEY_TOUCH
	void keys(unsigned pad, int penX, int penY);
	// ---- main loop: until it says Nothing, once a refresh. Works through the samples, one deed at a time, and looks for words
	Did pass(int names = 128);

	enum State : u8 { Open, Finished, Left };
	State state() const { return state_; }               // Finished: name() is new. Left: nothing has changed
	std::string name() const;                            // for the card, with a game's ending
	void refused() { state_ = Open; why_ = Why::Refused; ++change_; }   // the planner could not; the page goes on with what was written
	Why why() const { return why_; }

	// ---- for the drawing
	Key at(int row, int col) const;                      // the key that covers this place
	Key next(const Key &) const;                         // all of them: from at(0, 0) on, until wide is 0
	bool usable(const Key &) const;                      // else pale
	int row() const { return row_; }                     // where the frame stands
	int col() const { return col_; }
	bool penOn(const Key &) const;                       // pressed by the pen just now
	bool capital() const { return byItself(text_) != flip_; }   // the letters on the keys
	bool signs() const { return signs_; }
	int  words() const { return shown_; }
	const std::u16string &word(int i) const { return offers_[i].text; }
	const std::u16string &text() const { return text_; }
	bool backLeaves() const { return text_.empty(); }    // what B does, for the bar
	bool full() const { return !fits(text_ + u'a'); }
	u32 change() const { return change_; }               // counts up when anything above is different
	template<class Wide> Lines lines(int width, int most, Wide wide) const {   // the name in the title box, `most` lines of `width` dots; wide(string) in the letters of the box
		return layLines(text_.empty() ? old_ : text_, text_.empty(), width, most, [](void *w, std::u16string_view s) { return (*static_cast<Wide *>(w))(s); }, &wide);
	}

private:
	struct Offer { std::u16string text; bool whole = false; };
	struct Found { u32 hash; const char *at; u16 len; s16 score; };
	static constexpr int Most = 96, Samples = 16, Seen = 12;    // words weighed at a time; refreshes; a word has to stand so long before A counts on it
	Source *source_; Place place_;
	std::u16string old_, text_, before_;                 // what stands on the card; what is written; what it was before a word came
	std::string ending_, usual_, language_, own_;
	std::vector<std::string> whole_;
	bool game_, fresh_, undo_ = false, spaced_ = false, flip_ = false, signs_ = false;
	int room_;
	State state_ = Open; Why why_ = Why::None;
	int row_ = 1, col_ = 5;
	u32 change_ = 1;
	struct Sample { u16 pad; u8 x, y; } samples_[Samples];
	volatile u8 in_ = 0, out_ = 0;
	unsigned was_ = 0xFFFF, dir_ = 0; int held_ = -1, next_ = 0, backHeld_ = -1, backNext_ = 0;
	bool penDown_ = false, penBegan_ = false, penHot_ = false; int penRow_ = 0, penCol_ = 0, penBack_ = -1;
	Offer offers_[Words]; int shown_ = 0, stood_ = 0; bool standing_ = false;
	Found found_[Most]; int foundCount_ = 0, scan_ = -1; std::u16string part_; std::vector<u32> had_; u32 last_ = 0;

	static bool byItself(const std::u16string &);        // the next letter is a capital without being asked
	static Lines layLines(const std::u16string &, bool, int, int, int (*)(void *, std::u16string_view), void *);
	bool fits(const std::u16string &) const;
	bool can(const std::u16string &) const;
	std::u16string done(const std::u16string &) const;   // as it will stand on the card: no spaces at the end, for a folder no dots either
	std::string whole(const std::u16string &) const;
	Why judge(const std::u16string &) const;
	char16_t form() const;
	Did sample(const Sample &);
	Did move(int dx, int dy, bool fresh);
	Did press(const Key &);
	Did write(char16_t), space(), erase(bool byB), turnForm(), finish(), take(int);
	void changed(bool words = true);
	bool penAt(int x, int y, int &row, int &col) const;
	void look();                                         // begins to look for words anew
	void weigh(std::string_view name, int weight, bool file);
	void put(u32 hash, const char *at, int len, int score);
	void offer();
	Did tell(Did d) { ++change_; return d; }
};
}
