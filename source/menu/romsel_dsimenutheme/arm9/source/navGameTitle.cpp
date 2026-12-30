#include "navGameTitle.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <strings.h>

namespace NavGameTitle {
namespace {
unsigned le16(const unsigned char *p) { return p[0] | unsigned(p[1]) << 8; }
std::string basename(const std::string &p) { return p.substr(p.find_last_of('/') + 1); }
std::string parent(const std::string &p) { const auto slash=p.find_last_of('/'); return slash == p.npos ? "" : p.substr(0,slash+1); }
bool ds(const std::string &p) {
 const auto dot = p.find_last_of('.');
 if (dot == p.npos) return false;
 for (const char *ext : {".nds", ".dsi", ".ids", ".srl", ".app"}) if (!strcasecmp(p.c_str()+dot,ext)) return true;
 return false;
}
std::string banner(FILE *f, long offset, const Options &o) {
 if (fseek(f, offset, SEEK_SET)) return {};
 std::vector<unsigned char> bytes(0xa40,0);
 if (fread(bytes.data(),1,bytes.size(),f) < 0x840) return {};
 const int lang = language(le16(bytes.data()),o.gameLanguage,o.titleLanguage,[&](int i) {
  const auto *p=bytes.data()+0x240+i*256;
  return le16(p)==0 || (le16(p)==32 && le16(p+2)==0);
 });
 char16_t title[129] = {};
 for (int i=0;i<128;++i) title[i]=le16(bytes.data()+0x240+lang*256+i*2);
 return body(title);
}
}
std::string read(const std::string &path, const Options &o) {
 if (o.custom) {
  const std::string sidecar=o.icons+"/"+basename(path)+".bin";
  if (FILE *f=fopen(sidecar.c_str(),"rb")) { auto title=banner(f,0,o); fclose(f); return title; }
 }
 std::string rom=path;
 const auto dot=path.find_last_of('.');
 if (dot!=path.npos && !strcasecmp(path.c_str()+dot,".argv")) {
  FILE *f=fopen(path.c_str(),"rb");
  if (!f) return {};
  char line[1024]; rom.clear();
  while (fgets(line,sizeof(line),f)) {
   if (auto *comment=strchr(line,'#')) *comment=0;
   if (auto *word=strtok(line," \t\r\n")) { rom=word; break; }
  }
  fclose(f);
  if (rom.find(':')==rom.npos && !rom.empty() && rom[0]!='/') rom=parent(path)+rom;
  if (ds(rom)) return read(rom,o); // the target's sidecar follows the .argv's
 }
 if (!ds(rom)) return {};
 FILE *f=fopen(rom.c_str(),"rb");
 if (!f) return {};
 unsigned char offset[4];
 std::string title;
 if (!fseek(f,0x68,SEEK_SET) && fread(offset,1,4,f)==4) {
  const uint32_t at=le16(offset) | uint32_t(le16(offset+2))<<16;
  if (at && at<=0x7fffffff) title=banner(f,long(at),o);
 }
 fclose(f);
 return title;
}
}
