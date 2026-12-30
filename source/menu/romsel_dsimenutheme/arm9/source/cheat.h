
#ifndef CHEAT_H
#define CHEAT_H

#include <string>
#include <vector>
#include <nds.h>

// Modern-toolchain note: the bare `uint` typedef (distinct from u32/
// uint32_t) is gone from modern libnds's ndstypes.h - confirmed by
// grepping the installed header. This file (and cheat.cpp) are the only
// place in the project that still use it, so it is restored narrowly
// here rather than touching every call site, with the exact same
// underlying type old libnds's own ndstypes.h gave it.
#ifndef _TWL_CHEAT_UINT_COMPAT
#define _TWL_CHEAT_UINT_COMPAT
typedef unsigned int uint;
#endif

class cCheatDatItem {
  public:
	std::string _title;
	std::string _comment;
	std::vector<u32> _cheat;
	u32 _flags;
	u32 _offset;
	u32 _words;   // how long its code is
	cCheatDatItem(const std::string& title, const std::string& comment, u32 flags, u32 offset = 0, u32 words = 0)
		: _title(title), _comment(comment), _flags(flags), _offset(offset), _words(words) {};
	enum { EFolder = 1, EInFolder = 2, EOne = 4, ESelected = 8, EOpen = 16 };
};

class CheatCodelist
{
public:
  CheatCodelist (void)
  {
  }

  ~CheatCodelist ();

  bool parse(const std::string& aFileName, bool selectedOnly = false);

  bool parseFound(FILE* aDat,long dataPos,size_t dataSize,bool selectedOnly);   // the record that searchCheatData found
  bool searchCheatData(FILE* aDat,u32 gamecode,u32 crc32,long& aPos,size_t& aSize);
  // The same in pieces: a big file's list is hundreds of sectors long, and Home looks through it under a picture that moves.
  class Search
  {
    long _fileSize=0,_pos=0; size_t _size=0; bool _begun=false;
    u32 _game=0,_crc=0; u64 _offset=0;   // the entry read last, not looked at yet
    bool next(FILE* aDat);
  public:
    bool more(FILE* aDat,u32 gamecode,u32 crc32);   // true: there is more to look through
    bool found(long& aPos,size_t& aSize) const;
  };

  bool parseInternal(FILE* aDat,u32 gamecode,u32 crc32, bool selectedOnly = false);

  void deselectFolder(size_t anIndex);

  bool romData(const std::string& aFileName,u32& aGameCode,u32& aCrc32);

  void selectCheats(std::string filename);

  void writeList();

  void onGenerate(void);

  private:
	struct sDatIndex
	{
	  u32 _gameCode;
	  u32 _crc32;
	  u64 _offset;
	};
  private:
	std::vector<cCheatDatItem> _data;
	bool _noRoom=false;   // the list was not read for want of memory
  public:
	std::vector<u32> getCheats();
	std::vector<cCheatDatItem> getCheatsAlt();
	unsigned writeCheatsToFile(const char *path);   // -> how many of the chosen had no room

private:
  enum TOKEN_TYPE {TOKEN_DATA, TOKEN_TAG_START, TOKEN_TAG_END, TOKEN_TAG_SINGLE};

  std::string nextToken (FILE* fp, TOKEN_TYPE& tokenType);

  int _visibleRows = 8;
  int _before = -1;   // what deselectFolder found chosen
  const std::string *_footNote = nullptr;   // said in place of the keys until the next one is pressed
  void drawCheatList(std::vector<cCheatDatItem *>& list, uint curPos, uint screenPos, uint scrollPos);
};

// The loader's room for the codes of the game the menu stands on (cheatsThatFit.h)
u32 cheatRoomHere();

#endif // CHEAT_H

