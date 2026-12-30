/*
    common/inifile.h
    Copyright (C) 2007 Acekard, www.acekard.com
    Copyright (C) 2007-2009 somebody
    Copyright (C) 2009-2010 yellow wood goblin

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

#ifndef _INIFILE_H_
#define _INIFILE_H_

#include <string>
#include <vector>
#include <map>

extern bool gbar2Fix;

class CIniFile
{
  public:
    CIniFile();
    CIniFile(const std::string& filename);
    virtual ~CIniFile();

  public:
    bool LoadIniFile(const std::string& FileName);
    bool SaveIniFile(const std::string& FileName);
    bool SaveIniFileModified(const std::string& FileName);
    // The file is there and could not be read (or nobody can say whether it is there): what this holds is not what is in it.
    // No save then: it would leave the file with only what was set since.
    bool Unread() const { return m_bUnread; }
    // What SaveIniFile would write (for Home, which may not write it itself).
    std::string Text();

    std::string GetString(const std::string& Section,const std::string& Item,const std::string& DefaultValue);
    void SetString(const std::string& Section,const std::string& Item,const std::string& Value);
    int GetInt(const std::string& Section,const std::string& Item,int DefaultValue);
    // Was the key actually present in the file? Read-only: unlike the 3-arg
    // GetInt it does NOT write the default back into the container. That matters
    // because GetInt(Section,Item,Default) calls SetInt() on a miss, so after a
    // config load every key reads as "present" and presence can only be captured
    // during the first read of each key.
    bool HasItem(const std::string& Section,const std::string& Item);
    void SetInt(const std::string& Section,const std::string& Item,int Value);
    void GetStringVector(const std::string& Section,const std::string& Item,std::vector<std::string>& strings,char delimiter=',');
    void SetStringVector(const std::string& Section,const std::string& Item,std::vector<std::string>& strings,char delimiter=',');
  protected:
    std::string m_sFileName;
    typedef std::vector<std::string> StringArray;
    StringArray m_FileContainer;
    bool m_bLastResult;
    bool m_bModified;
    bool m_bReadOnly;
    bool m_bUnread = false;
    typedef std::map<std::string,size_t> SectionCache;
    SectionCache m_Cache;

    // The lookup index: for every item GetFileString() can find (the first
    // section of each name, the first line of each item in it), "section\nitem"
    // -> that line. Built when first needed after a load or a change that moves
    // lines; kept exact by InsertLine()/ReplaceLine(). A subclass that edits
    // m_FileContainer directly must call IndexChanged() afterwards.
    SectionCache m_Index;
    SectionCache m_IndexEnds;      // section -> the line its first block ends at (where a new item goes)
    bool m_IndexValid = false;
    bool m_IndexOverlap = false;   // a line is both a header and an item ("[a]b=1"): blocks may overlap
    bool m_IndexNone = false;      // it would take too much memory: the lines are looked through instead
    size_t m_IndexLines = 0;
    void IndexBuild();
    void IndexChanged() { m_IndexValid = false; }
    bool IndexFind(const std::string& Section,const std::string& Item,size_t& line);
    void IndexInserted(size_t line,const std::string& str,const std::string* Section,const std::string* Item);
    bool InsertItemLine(size_t line,const std::string& str,const std::string& Section,const std::string& Item);

    bool InsertLine(size_t line,const std::string& str);
    bool ReplaceLine(size_t line,const std::string& str);

    void SetFileString(const std::string& Section,const std::string& Item,const std::string& Value);
    std::string GetFileString(const std::string& Section,const std::string& Item);

    std::string GetString(const std::string& Section,const std::string& Item);
    int GetInt(const std::string& Section,const std::string& Item);
};

#endif // _INIFILE_H_

