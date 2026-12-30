// Modern-toolchain note: io_dldi_data/dldiGetInternal() declarations
// (dldiInternal.h) - see that header's own comment.
#include "common/dldiInternal.h"
/*
    cheat.cpp
    Portions copyright (C) 2008 Normmatt, www.normmatt.com, Smiths (www.emuholic.com)
    Portions copyright (C) 2008 bliss (bliss@hanirc.org)
    Copyright (C) 2009 yellow wood goblin

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

#include <nds/arm9/dldi.h>
#include "cheat.h"
#include "cheatsThatFit.h"
#include "common/twlmenusettings.h"
#include "common/bootstrapsettings.h"
#include "common/systemdetails.h"
#include "common/stringtool.h"
#include "sound.h"
#include <algorithm>

#include "ndsheaderbanner.h"
#include "iconTitle.h"
#include "graphics/fontHandler.h"
#include "graphics/graphics.h"
#include "graphics/navFooter.h"
#include "graphics/ThemeTextures.h"
#include "perGameSettings.h"
#include "errorScreen.h"
#include "language.h"
#include "common/tonccpy.h"
#include "common/cheatRecord.h"
#include "fileBrowse.h"
#include "myDSiMode.h"
#include "navInput.h"
#include "navDialogInput.h"
#include "coldPages.h"
#include "cheatListRoom.h"
#include "common/firmFile.h"
#include "pages/pageCheats.h"

#define CHEATS_NO_MEMORY_TEXT "There isn't enough memory for\nthis game's cheat list."

extern bool dbox_showIcon;

extern void updateBoxArt(void);
extern void bgOperations(bool waitFrame);

u32 cheatRoomHere() { return cheatRoom(isDSiWare[CURPOS], !dsiFeatures() || (ms().secondaryDevice && bs().b4dsMode)); }

CheatCodelist::~CheatCodelist(void) {}

inline u32 gamecode(const char *aGameCode)
{
  u32 gameCode;
  tonccpy(&gameCode, aGameCode, sizeof(gameCode));
  return gameCode;
}

#define CRCPOLY 0xedb88320
static u32 crc32(const u8* p,size_t len)
{
  u32 crc=-1;
  while (len--)
  {
    crc^=*p++;
    for (int ii=0;ii<8;++ii) crc=(crc>>1)^((crc&1)?CRCPOLY:0);
  }
  return crc;
}

bool CheatCodelist::parse(const std::string& aFileName, bool selectedOnly)
{
  bool res=false;
  u32 romcrc32,gamecode;
  if (romData(aFileName,gamecode,romcrc32))
  {
    const char* usrcheatPath = sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/extras/usrcheat.dat" : "fat:/_nds/TWiLightMenu/extras/usrcheat.dat";
	/* if (ms().secondaryDevice && !(perGameSettings_fcGameLoaderCheat == -1 ? (ms().fcGameLoader == TWLSettings::ENdsBootstrap) : (perGameSettings_fcGameLoaderCheat == TWLSettings::ENdsBootstrap)) && ms().kernelUseable && unitCode[CURPOS] < 3) {
		if ((memcmp(io_dldi_data->iface_name, "R4iDSN", 6) == 0)
	   || (memcmp(io_dldi_data->iface_name, "R4iTT", 5) == 0)
     || (memcmp(io_dldi_data->iface_name, "Acekard AK2", 0xB) == 0)
     || (memcmp(io_dldi_data->iface_name, "Ace3DS+", 7) == 0)) {
			usrcheatPath = "fat:/_wfwd/cheats/usrcheat.dat";
		}
	} */
    FILE* dat=fopen(usrcheatPath,"rb");
    if (dat)
    {
      res=parseInternal(dat,gamecode,romcrc32,selectedOnly);
      fclose(dat);
    }
  }
  return res;
}

bool CheatCodelist::Search::next(FILE* aDat)
{
  sDatIndex idx;
  if (fread(&idx,sizeof(idx),1,aDat)!=1) return false;
  _game=idx._gameCode; _crc=idx._crc32; _offset=idx._offset;
  return true;
}

bool CheatCodelist::Search::more(FILE* aDat,u32 gamecode,u32 crc32)
{
  if (!_begun)
  {
    _begun=true;
    const char* KHeader="R4 CheatCode";
    char header[12];
    if (fread(header,12,1,aDat)!=1||strncmp(KHeader,header,12)) return false;

    fseek(aDat,0,SEEK_END);
    _fileSize=ftell(aDat);

    fseek(aDat,0x100,SEEK_SET);
    // A file cut short while it was copied ends before its list does: no cheats then, never a wait for the end of the list.
    return next(aDat);
  }
  for (int i=0;i<256;++i)
  {
    const u32 game=_game,crc=_crc; const u64 offset=_offset;
    if (!next(aDat)) return false;
    if (gamecode==game&&crc32==crc)
    {
      _size=(_offset?_offset:_fileSize)-offset;
      _pos=offset;
      return false;
    }
    if (!_offset) return false;
  }
  return true;
}

bool CheatCodelist::Search::found(long& aPos,size_t& aSize) const
{
  aPos=_pos;
  aSize=_size;
  return (aPos>0&&aSize&&aPos<_fileSize&&aSize<=(size_t)(_fileSize-aPos));   // all of it is there
}

bool CheatCodelist::searchCheatData(FILE* aDat,u32 gamecode,u32 crc32,long& aPos,size_t& aSize)
{
  Search search;
  while (search.more(aDat,gamecode,crc32)) { }
  return search.found(aPos,aSize);
}

bool CheatCodelist::parseInternal(FILE* aDat,u32 gamecode,u32 crc32, bool selectedOnly)
{
  // dbg_printf("%x, %x\n",gamecode,crc32);

  _data.clear();
  _noRoom=false;

  long dataPos; size_t dataSize;
  if (!searchCheatData(aDat,gamecode,crc32,dataPos,dataSize)) return false;
  return parseFound(aDat,dataPos,dataSize,selectedOnly);
}

bool CheatCodelist::parseFound(FILE* aDat,long dataPos,size_t dataSize,bool selectedOnly)
{
  _data.clear();
  fseek(aDat,dataPos,SEEK_SET);

  // dbg_printf("record found: %d\n",dataSize);

  char* buffer=(char*)malloc(dataSize);
  if (!buffer) { _noRoom=true; return false; }
  if (fread(buffer,1,dataSize,aDat)!=dataSize || !cheatRecordWhole(buffer,dataSize))   // cut short: no cheats, as for every other game in such a file
  {
    free(buffer);
    return false;
  }
  char* gameTitle=buffer;

  u32* ccode=(u32*)(((u32)gameTitle+strlen(gameTitle)+4)&~3);
  u32 cheatCount=*ccode;
  cheatCount&=0x0fffffff;
  ccode+=9;

#if !defined(HOME_GUEST) || HOME_WRITES   // without writing the guest only ever reads the chosen codes (selectedOnly); its bytes stay as they were
  // The editor's list is asked for in one piece first, everything the loop below takes and a little more, and not begun when
  // that is refused: its own requests end the menu. An entry takes at least 8 bytes of the record; a count beyond that is
  // not believed. The codes themselves stay on the card: the editor shows and marks them only.
  if (!selectedOnly)
  {
    const size_t entries=std::min<size_t>(cheatCount,dataSize/8);
    void *volatile room=malloc(cheatListRoom(buffer,entries,sizeof(cCheatDatItem)));   // volatile: or it is optimised away
    _noRoom=!room;
    free(room);
    if (_noRoom) { free(buffer); return false; }
    _data.reserve(entries);
  }
#endif

  u32 cc=0;
  while (cc<cheatCount)
  {
    u32 folderCount=1;
    char* folderName=NULL;
    char* folderNote=NULL;
    u32 flagItem=0;
    if ((*ccode>>28)&1)
    {
      flagItem|=cCheatDatItem::EInFolder;
      if ((*ccode>>24)==0x11) flagItem|=cCheatDatItem::EOne;
      folderCount=*ccode&0x00ffffff;
      folderName=(char*)((u32)ccode+4);
      folderNote=(char*)((u32)folderName+strlen(folderName)+1);
      // The launcher needs only enabled codes. Building the entire editor list
      // here can exhaust the heap while the cover and database are still live.
      if (!selectedOnly) _data.push_back(cCheatDatItem(folderName,folderNote,cCheatDatItem::EFolder));
      cc++;
      ccode=(u32*)(((u32)folderName+strlen(folderName)+1+strlen(folderNote)+1+3)&~3);
    }

    u32 selectValue=cCheatDatItem::ESelected;
    for (size_t ii=0;ii<folderCount;++ii)
    {
      char* cheatName=(char*)((u32)ccode+4);
      char* cheatNote=(char*)((u32)cheatName+strlen(cheatName)+1);
      u32* cheatData=(u32*)(((u32)cheatNote+strlen(cheatNote)+1+3)&~3);
      u32 cheatDataLen=*cheatData++;

      if (cheatDataLen && (!selectedOnly || ((*ccode & 0xff000000) && selectValue)))
      {
        _data.push_back(cCheatDatItem(cheatName,cheatNote,flagItem|((*ccode&0xff000000)?selectValue:0),dataPos+(((char*)ccode+3)-buffer),cheatDataLen));
        if ((*ccode&0xff000000)&&(flagItem&cCheatDatItem::EOne)) selectValue=0;
        if (selectedOnly)
        {
          _data.back()._cheat.resize(cheatDataLen);
          tonccpy(_data.back()._cheat.data(),cheatData,cheatDataLen*4);
        }
      }
      cc++;
      ccode=(u32*)((u32)ccode+(((*ccode&0x00ffffff)+1)*4));
    }
  }
  free(buffer);
  return true;
}

// The cheat list is opened only from per-game settings, itself a cold page
// (pgs), so the list's own code rides in that page (memory round 2):
// selectCheats and what only it calls - drawCheatList, deselectFolder,
// onGenerate, updateDB. The launch path's parse, search and write stay resident.
COLD_PAGE_CODE(pgs) void CheatCodelist::deselectFolder(size_t anIndex)
{
  _before=-1;
  std::vector<cCheatDatItem>::iterator itr=_data.begin()+anIndex;
  while (--itr>=_data.begin())
  {
    if ((*itr)._flags&cCheatDatItem::EFolder)
    {
      ++itr;
      break;
    }
  }
  while (itr!=_data.end()&&((*itr)._flags&cCheatDatItem::EInFolder))
  {
    if ((*itr)._flags&cCheatDatItem::ESelected) _before=itr-_data.begin();
    (*itr)._flags&=~cCheatDatItem::ESelected;
    ++itr;
  }
}

bool CheatCodelist::romData(const std::string& aFileName,u32& aGameCode,u32& aCrc32)
{
  bool res=false;
  FILE* rom=fopen(aFileName.c_str(),"rb");
  if (rom)
  {
    u8 header[512];
    if (1==fread(header,sizeof(header),1,rom))
    {
      aCrc32=crc32(header,sizeof(header));
      aGameCode=gamecode((const char*)(header+12));
      res=true;
    }
    fclose(rom);
  }
  return res;
}

std::vector<u32> CheatCodelist::getCheats()
{
  std::vector<u32> cheats;
  for (uint i=0;i<_data.size();i++)
  {
    if (_data[i]._flags&cCheatDatItem::ESelected)
    {
      cheats.insert(cheats.end(),_data[i]._cheat.begin(),_data[i]._cheat.end());
    }
  }
  return cheats;
}

std::vector<cCheatDatItem> CheatCodelist::getCheatsAlt() {
    std::vector<cCheatDatItem> cheats;
    for (uint i = 0; i < _data.size(); i++) {
        if (_data[i]._flags & cCheatDatItem::ESelected) {
            cheats.push_back(_data[i]);
        }
    }
    return cheats;
}

// What lies in the folder at `at`: nothing, when all it holds are cheats without a code.
COLD_PAGE_CODE(pgs) static std::vector<cCheatDatItem *> insideFolder(std::vector<cCheatDatItem>& all, size_t at)
{
  std::vector<cCheatDatItem *> inside;
  while (++at < all.size() && (all[at]._flags & cCheatDatItem::EInFolder)) inside.push_back(&all[at]);
  return inside;
}

COLD_PAGE_CODE(pgs) void CheatCodelist::drawCheatList(std::vector<cCheatDatItem *>& list, uint curPos, uint screenPos, uint scrollPos) {
  // Print Cheats at the top
  printLarge(false, 0, 30, STR_CHEATS, Alignment::center, FontPalette::dialog);

  const int footerY = _visibleRows == 7 ? 150 : 160;
  // Print bottom text
  // A note stands under the last name, over the keyline, and the keys stay below it. A theme without that strip has one place for both.
  const bool strip = navFooterSheetActive();
  if (_footNote) printCompact(false, 0, strip ? 60 + _visibleRows * 12 : footerY, *_footNote, Alignment::center, FontPalette::dialog);
  if (_footNote && !strip) {
  } else if (list[curPos]->_comment != "") {
    if (list[curPos]->_flags&cCheatDatItem::EFolder) {
      printSmall(false, 0, footerY, (_visibleRows == 7 ? sheetFooterText(STR_CHEATS_FOLDER_INFO) : FontGraphic::utf8to16(STR_CHEATS_FOLDER_INFO)), Alignment::center, FontPalette::dialog);
    } else if (list[curPos]->_flags&cCheatDatItem::ESelected) {
      printSmall(false, 0, footerY, (_visibleRows == 7 ? sheetFooterText(STR_CHEATS_SELECTED_INFO) : FontGraphic::utf8to16(STR_CHEATS_SELECTED_INFO)), Alignment::center, FontPalette::dialog);
    } else {
      printSmall(false, 0, footerY, (_visibleRows == 7 ? sheetFooterText(STR_CHEATS_DESELECTED_INFO) : FontGraphic::utf8to16(STR_CHEATS_DESELECTED_INFO)), Alignment::center, FontPalette::dialog);
    }
  } else {
    if (list[curPos]->_flags&cCheatDatItem::EFolder) {
      printSmall(false, 0, footerY, (_visibleRows == 7 ? sheetFooterText(STR_CHEATS_FOLDER) : FontGraphic::utf8to16(STR_CHEATS_FOLDER)), Alignment::center, FontPalette::dialog);
    } else if (list[curPos]->_flags&cCheatDatItem::ESelected) {
      printSmall(false, 0, footerY, (_visibleRows == 7 ? sheetFooterText(STR_CHEATS_SELECTED) : FontGraphic::utf8to16(STR_CHEATS_SELECTED)), Alignment::center, FontPalette::dialog);
    } else {
      printSmall(false, 0, footerY, (_visibleRows == 7 ? sheetFooterText(STR_CHEATS_DESELECTED) : FontGraphic::utf8to16(STR_CHEATS_DESELECTED)), Alignment::center, FontPalette::dialog);
    }
  }

  Alignment align = ms().rtl() ? Alignment::right : Alignment::left;
  int rtlNegative = ms().rtl() ? -1 : 1;

  // Print the list
  for (uint i=0;i<(uint)_visibleRows && screenPos+i<list.size();i++) {
    if (list[screenPos+i]->_flags&cCheatDatItem::EFolder) {
      printSmall(false, (ms().rtl() ? 256 - 15 : 15) + ((screenPos+i == curPos) ? 5 * rtlNegative : 0), 60+(i*12), ms().rtl() ? "<" : ">", align, FontPalette::dialog);
      printSmall(false, (ms().rtl() ? 256 - 28 : 28) + ((screenPos+i == curPos) ? 4 * rtlNegative : 0), 60+(i*12), list[screenPos+i]->_title.substr((screenPos+i == curPos) ? scrollPos : 0, 30), align, FontPalette::dialog);
    } else {
      // One mark in front of a name: beside a second one the sheet had room for neither, and nobody saw what was on
      if (list[screenPos+i]->_flags&cCheatDatItem::ESelected)
        printSmall(false, (ms().rtl() ? 256 - 15 : 15), 60+(i*12), "x", align, FontPalette::dialog);
      else printSmall(false, (ms().rtl() ? 256 - 21 : 21) + ((screenPos+i == curPos) ? 4 * rtlNegative : 0), 60+(i*12), "-", align, FontPalette::dialog);
      printSmall(false, (ms().rtl() ? 256 - 28 : 28) + ((screenPos+i == curPos) ? 7 * rtlNegative : 0), 60+(i*12), list[screenPos+i]->_title.substr((screenPos+i == curPos) ? scrollPos : 0, 30), align, FontPalette::dialog);
    }
  }
}

COLD_PAGE_CODE(pgs) void CheatCodelist::selectCheats(std::string filename)
{
	// Explicit pad ownership (blind review v57k-blind-review-20260918):
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput cheatInput(NavArb::CtxCheats);
  unsigned action = 0;

  clearText();

  dbox_showIcon = true;

  printLarge(false, 0, 30, STR_CHEATS, Alignment::center, FontPalette::dialog);
  printSmall(false, 0, 100, STR_LOADING, Alignment::center, FontPalette::dialog);
  updateText(false);

  parse(filename);

  bool cheatsFound = true;
  // If no cheats are found
  if (_data.size() == 0) {
    snd().playWrong();
    cheatsFound = false;
    clearText();
    printLarge(false, 0, 30, STR_CHEATS, Alignment::center, FontPalette::dialog);
    printSmall(false, 0, 100, _noRoom ? CHEATS_NO_MEMORY_TEXT : STR_NO_CHEATS_FOUND, Alignment::center, FontPalette::dialog);
    printSmall(false, 0, 160, STR_B_BACK, Alignment::center, FontPalette::dialog);
	updateText(false);

    while (1) {
      action = cheatInput.take();
	  updateBoxArt();
      bgOperations(true);
      if (action == NavArb::ActCheatBack) {
        snd().playBack();
        break;
      }
    }
  }

  // Make list of all cheats not in folders and folders
  std::vector<cCheatDatItem *> currentList;
  currentList.reserve(_data.size());   // every folder open: it never grows again
  for (uint i=0;i<_data.size();i++) {
    if (!(_data[i]._flags&cCheatDatItem::EInFolder)) {
      currentList.push_back(&_data[i]);
    }
  }

  int mainListCurPos = -1, mainListScreenPos = -1,
      cheatWnd_cursorPosition = 0, cheatWnd_screenPosition = 0,
      cheatWnd_scrollPosition = 0, cheatWnd_scrollTimer = 0,
      cheatWnd_scrollDirection = 1;

  // Reserve a second native line for every footer state throughout this
  // visit, so toggling selection never changes the viewport under the cursor.
  _visibleRows = 8;
  if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
    for (const auto *footer : {&STR_CHEATS_FOLDER_INFO, &STR_CHEATS_SELECTED_INFO,
         &STR_CHEATS_DESELECTED_INFO, &STR_CHEATS_FOLDER, &STR_CHEATS_SELECTED, &STR_CHEATS_DESELECTED,
         &STR_CHEATS_NO_ROOM, &STR_CHEATS_LEFT_OUT})
      if (!sheetTextFits(*footer, 224, 18)) _visibleRows = 7;
  }
  bool unsavedChanges = false;
  // The list shows what a start really takes, also of codes chosen before the room was looked at
  const u32 room = cheatRoomHere();
  _footNote = keepCheatsThatFit(_data, cCheatDatItem::ESelected, room) ? &STR_CHEATS_LEFT_OUT : nullptr;
  while (cheatsFound) {
    // Scroll screen if needed
    if (cheatWnd_cursorPosition < cheatWnd_screenPosition) {
      cheatWnd_screenPosition = cheatWnd_cursorPosition;
    } else if (cheatWnd_cursorPosition > cheatWnd_screenPosition + _visibleRows - 1) {
      cheatWnd_screenPosition = cheatWnd_cursorPosition - _visibleRows + 1;
    }

    clearText();
    drawCheatList(currentList, cheatWnd_cursorPosition, cheatWnd_screenPosition, cheatWnd_scrollPosition);
    updateText(false);
    cheatInput.shown();

    do {
      action = cheatInput.take();
      if (currentList[cheatWnd_cursorPosition]->_title.length() > 30u) {
        if (cheatWnd_scrollTimer > 0) {
          cheatWnd_scrollTimer--;
        } else {
          if ((cheatWnd_scrollDirection == 1 && cheatWnd_scrollPosition < (int)currentList[cheatWnd_cursorPosition]->_title.length() - 30)
          || (cheatWnd_scrollDirection == -1 && cheatWnd_scrollPosition > 0)) {
            cheatWnd_scrollPosition += cheatWnd_scrollDirection;
            cheatWnd_scrollTimer = 6;
          } else {
            cheatWnd_scrollDirection *= -1;
            cheatWnd_scrollTimer = 120;
          }

          clearText();
          drawCheatList(currentList, cheatWnd_cursorPosition, cheatWnd_screenPosition, cheatWnd_scrollPosition);
          updateText(false);
        }
      }
	    updateBoxArt();
      bgOperations(true);
    } while (!action);
    _footNote = nullptr;

    if (action == NavArb::ActCheatUp) {
      if (cheatWnd_cursorPosition>0) {
        snd().playSelect();
        cheatWnd_cursorPosition--;
        cheatWnd_scrollTimer = 60;
        cheatWnd_scrollPosition = 0;
      }
    } else if (action == NavArb::ActCheatDown) {
      if (cheatWnd_cursorPosition<((int)currentList.size()-1)) {
        snd().playSelect();
        cheatWnd_cursorPosition++;
        cheatWnd_scrollTimer = 60;
        cheatWnd_scrollPosition = 0;
      }
    } else if (action == NavArb::ActCheatLeft) {
      snd().playSelect();
      if (cheatWnd_cursorPosition != 0) {
        cheatWnd_cursorPosition -= (cheatWnd_cursorPosition > _visibleRows ? _visibleRows : cheatWnd_cursorPosition);
        cheatWnd_scrollTimer = 60;
        cheatWnd_scrollPosition = 0;
      }
    } else if (action == NavArb::ActCheatRight) {
      snd().playSelect();
      if (cheatWnd_cursorPosition != (int)currentList.size() - 1) {
        cheatWnd_cursorPosition += (cheatWnd_cursorPosition < (int)(currentList.size()-_visibleRows) ? _visibleRows : currentList.size()-cheatWnd_cursorPosition-1);
        cheatWnd_scrollTimer = 60;
        cheatWnd_scrollPosition = 0;
      }
    } else if (action == NavArb::ActCheatToggle) {
      const auto chooseSound = [] { (ms().theme == TWLSettings::EThemeSaturn) ? snd().playLaunch() : snd().playSelect(); };
      if (currentList[cheatWnd_cursorPosition]->_flags&cCheatDatItem::EFolder) {
        std::vector<cCheatDatItem *> inside = insideFolder(_data, std::distance(&_data[0], currentList[cheatWnd_cursorPosition]));
        if (inside.empty()) {   // the list has no line to stand on there
          snd().playWrong();
          continue;
        }
        chooseSound();
        currentList.swap(inside);
        mainListCurPos = cheatWnd_cursorPosition;
        mainListScreenPos = cheatWnd_screenPosition;
        cheatWnd_cursorPosition = 0;
        cheatWnd_scrollTimer = 60;
        cheatWnd_scrollPosition = 0;
      } else {
        cCheatDatItem &cheat = *currentList[cheatWnd_cursorPosition];
        bool select = !(cheat._flags & cCheatDatItem::ESelected);
        _before = -1;
        if (cheat._flags & cCheatDatItem::EOne)
          deselectFolder(std::distance(&_data[0], currentList[cheatWnd_cursorPosition]));
        if (select || !(cheat._flags & cCheatDatItem::EOne))
          cheat._flags ^= cCheatDatItem::ESelected;

        if (select && chosenCheatBytes(_data, cCheatDatItem::ESelected) > room) {
          // One more than the loader takes: this one stays off and all the others stay as they were
          cheat._flags &= ~cCheatDatItem::ESelected;
          if (_before >= 0) _data[_before]._flags |= cCheatDatItem::ESelected;
          _footNote = &STR_CHEATS_NO_ROOM;
          snd().playWrong();
        } else {
          unsavedChanges = true;
          chooseSound();
        }
      }
    } else if (action == NavArb::ActCheatBack) {
      snd().playBack();
      if (mainListCurPos != -1) {
        currentList.clear();
        for (uint i=0;i<_data.size();i++) {
          if (!(_data[i]._flags&cCheatDatItem::EInFolder)) {
            currentList.push_back(&_data[i]);
          }
        }
        cheatWnd_cursorPosition = mainListCurPos;
        cheatWnd_screenPosition = mainListScreenPos;
        mainListCurPos = -1;
        cheatWnd_scrollTimer = 60;
        cheatWnd_scrollPosition = 0;
      } else {
        clearText();

        if (unsavedChanges)
        {
          NavDialogInput confirmInput(NavArb::CtxDialog);
          bool break2 = false;
          printLarge(false, 0, 30, STR_CHEATS, Alignment::center, FontPalette::dialog);

          std::string str = STR_CHEATS_DISCARD_CHANGES;
          printSmall(false, 0, (SCREEN_HEIGHT>>1) - ((calcSmallFontHeight(str) - smallFontHeight()) / 2), str, Alignment::center);
          printSmall(false, 0, 160, STR_CHEATS_DISCARD_BUTTONS, Alignment::center);
          updateText(false);

          confirmInput.shown();
          while (1)
          {
            action = confirmInput.take();

            if (action == NavArb::ActDialogCancel) // No
            {
              snd().playWrong();
              break;
            }

            if (action == NavArb::ActDialogOk) // Yes
            {
              snd().playBack();
              break2 = true;
              break;
            }

            updateBoxArt();
            bgOperations(true);
          }

          if (break2)
            break;
        }
        else
          break;
      }
    } else if (action == NavArb::ActCheatSave) {
      snd().playLaunch();
      unsavedChanges = false;
      clearText();
      printLarge(false, 0, 30, STR_CHEATS, Alignment::center, FontPalette::dialog);
      printSmall(false, 0, 100, STR_SAVING, Alignment::center, FontPalette::dialog);
	    updateText(false);
      onGenerate();
      break;
    } else if (action == NavArb::ActCheatInfo) {
      if (currentList[cheatWnd_cursorPosition]->_comment != "") {
        NavDialogInput infoInput(NavArb::CtxDialog);
        (ms().theme == TWLSettings::EThemeSaturn) ? snd().playLaunch() : snd().playSelect();
        clearText();

        std::string _topText = "";
        std::string _topTextStr(currentList[cheatWnd_cursorPosition]->_comment);
        std::vector<std::string> words;
        std::size_t pos;
		int lines = 1;

        // Process comment to stay within the box
        while ((pos = _topTextStr.find(' ')) != std::string::npos) {
          words.push_back(_topTextStr.substr(0, pos));
          _topTextStr = _topTextStr.substr(pos + 1);
        }
        if (_topTextStr.size())
          words.push_back(_topTextStr);
        std::string temp;
        for (auto word : words) {
          // Split word if the word is too long for a line
          int width = calcSmallFontWidth(word);
          if (width > 240) {
            if (temp.length())
              _topText += temp + '\n';
            for (int i = 0; i < width/240; i++) {
              word.insert((float)((i + 1) * word.length()) / ((width/240) + 1), "\n");
            }
            _topText += word + '\n';
			lines++;
            continue;
          }

          width = calcSmallFontWidth(temp + " " + word);
          if (width > 240) {
            _topText += temp + '\n';
            temp = word;
			lines++;
          } else {
            temp += " " + word;
          }
        }
        if (temp.size())
          _topText += temp;

		if (lines > 6) {
			dbox_showIcon = false;

			// Print comment
			printSmall(false, 0, 16, _topText, Alignment::center, FontPalette::dialog);
		} else {
			printLarge(false, 0, 30, STR_CHEATS, Alignment::center, FontPalette::dialog);

			// Print comment
			printSmall(false, 0, 60, _topText, Alignment::center, FontPalette::dialog);
		}
		if (lines < 10) {
			// Print 'Back' text
			printSmall(false, 0, 160, STR_B_BACK, Alignment::center, FontPalette::dialog);
		}

        updateText(false);
        while (1) {
          action = infoInput.take();
		      updateBoxArt();
          bgOperations(true);
          if (action == NavArb::ActDialogCancel) {
			  dbox_showIcon = true;
            snd().playBack();
            break;
          }
        }
      }
    } else if (action == NavArb::ActCheatClear) {
      // Delect all in the actual data so it doesn't just get the folder
      for (auto itr = _data.begin(); itr != _data.end(); itr++) {
        (*itr)._flags &= ~cCheatDatItem::ESelected;
      }
      // Also deselect them in the current list so that it updates the display
      for (auto itr = currentList.begin(); itr != currentList.end(); itr++) {
        (*itr)->_flags &= ~cCheatDatItem::ESelected;
      }
      unsavedChanges = true;
    }
  }
}

static void updateDB(u8 value,u32 offset,FILE* db)
{
  u8 oldvalue;
  if (!db) return;
  if (!offset) return;
  if (fseek(db,offset,SEEK_SET)) return;
  if (fread(&oldvalue,sizeof(oldvalue),1,db)!=1) return;
  if (oldvalue!=value)
  {
    if (fseek(db,offset,SEEK_SET)) return;
    fwrite(&value,sizeof(value),1,db);
  }
}

// Both the list and a start write the choice down: not in the list's page
void CheatCodelist::onGenerate(void)
{
#ifdef WIDE_TILES
    CheatPages::forget();
#endif
    const char* usrcheatPath = sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/extras/usrcheat.dat" : "fat:/_nds/TWiLightMenu/extras/usrcheat.dat";
	/* if (ms().secondaryDevice && !(perGameSettings_fcGameLoaderCheat == -1 ? (ms().fcGameLoader == TWLSettings::ENdsBootstrap) : (perGameSettings_fcGameLoaderCheat == TWLSettings::ENdsBootstrap)) && unitCode[CURPOS] < 3) {
		if ((memcmp(io_dldi_data->iface_name, "R4(DS) - Revolution for DS", 26) == 0)
		 || (memcmp(io_dldi_data->iface_name, "R4TF", 4) == 0)
		 || (memcmp(io_dldi_data->iface_name, "R4iDSN", 6) == 0)
     || (memcmp(io_dldi_data->iface_name, "R4iTT", 5) == 0)
     || (memcmp(io_dldi_data->iface_name, "Acekard AK2", 0xB) == 0)
     || (memcmp(io_dldi_data->iface_name, "Ace3DS+", 7) == 0)) {
			usrcheatPath = "fat:/_wfwd/cheats/usrcheat.dat";
		}
	} */
  FILE* db=fopen(usrcheatPath,"r+b");
  if (db)
  {
    std::vector<cCheatDatItem>::iterator itr=_data.begin();
    while (itr!=_data.end())
    {
      updateDB(((*itr)._flags&cCheatDatItem::ESelected)?1:0,(*itr)._offset,db);
      ++itr;
    }
    fclose(db);
  }
}

unsigned CheatCodelist::writeCheatsToFile(const char *path) {
  const unsigned leftOut = keepCheatsThatFit(_data, cCheatDatItem::ESelected, cheatRoomHere());
  FILE *file = fopen(path, "wb");
  if (file) {
    std::vector<u32> cheats(getCheats());
    fwrite(cheats.data(),4,cheats.size(),file);
    fwrite("\0\0\0\xCF",4,1,file);
    firmFile(file, path);
    fclose(file);
  }
  return leftOut;
}
