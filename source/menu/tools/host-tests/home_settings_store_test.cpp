#include "common/inifile.h"
#include "common/homeSettingsStore.h"
#include "common/homeSettingsStoreFormat.h"
#include "common/homeSettingsRecord.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>
#include <unistd.h>
static const char *path="sd:/_nds/TWiLightMenu/gamesettings/Mario Kart DS.nds.ini";
int main() {
 char temp[]="/tmp/home-settings-host-XXXXXX"; assert(mkdtemp(temp)); assert(!chdir(temp));
 std::filesystem::create_directories("sd:/_nds/TWiLightMenu/gamesettings");
 // Ordinary installation without a store retains the existing INI path.
 {CIniFile ini;ini.SetInt("GAMESETTINGS","LANGUAGE",1);ini.SetInt("GAMESETTINGS","NO_SHOW_AP_MSG",1);assert(ini.SaveIniFile(path));}
 {CIniFile ini(path);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==1);assert(homeSettingsSave(ini,path)==-1);}
 {FILE*f=fopen(HGS_STORE_FILE,"wb");assert(f);unsigned char zero[512]={0};for(unsigned i=0;i<512;i++)assert(fwrite(zero,1,512,f)==512);assert(!fclose(f));}
 // Page save updates only the journal; the legacy file and unknown key survive.
 std::ifstream input(path);const std::string before((std::istreambuf_iterator<char>(input)),{});input.close();
 {CIniFile ini(path);ini.SetInt("GAMESETTINGS","LANGUAGE",2);assert(homeSettingsSave(ini,path)==1);}
 {CIniFile ini(path);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==2);assert(ini.GetInt("GAMESETTINGS","NO_SHOW_AP_MSG",0)==1);}
 std::ifstream reread(path);assert(std::string((std::istreambuf_iterator<char>(reread)),{})==before);reread.close();
 // Ordinary generic writes must not silently discard unrelated changed keys.
 {CIniFile ini(path);ini.SetInt("GAMESETTINGS","NO_SHOW_AP_MSG",0);ini.SetString("CUSTOM","future","retained");assert(ini.SaveIniFile(path));}
 {CIniFile ini(path);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==2);assert(ini.GetInt("GAMESETTINGS","NO_SHOW_AP_MSG",1)==0);assert(ini.GetString("CUSTOM","future","")=="retained");}
 // A missing INI can be saved and reopened wholly from a record.
 const char *fresh="sd:/_nds/TWiLightMenu/gamesettings/New Game.nds.ini";
 {CIniFile ini(fresh);ini.SetInt("GAMESETTINGS","LANGUAGE",4);assert(homeSettingsSave(ini,fresh)==1);assert(access(fresh,F_OK));}
 {CIniFile ini(fresh);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==4);}
 // A remembered place is only a place: the record is read again there, and a file somebody else wrote is searched again.
 {auto at=std::filesystem::last_write_time(HGS_STORE_FILE);unsigned char pair[1024],zero[1024]={0};int from=-1;
  const char *other="sd:/_nds/TWiLightMenu/gamesettings/Not Here.nds.ini";
  {CIniFile ini(fresh);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==4);}                        // remembered
  FILE*f=fopen(HGS_STORE_FILE,"r+b");assert(f);
  for(int i=0;i<256;i++){assert(!fseek(f,i*1024,SEEK_SET)&&fread(pair,1,1024,f)==1024);if(memmem(pair,1024,"New Game.nds",12)){from=i;break;}}
  assert(from>=0);assert(!fseek(f,from*1024,SEEK_SET)&&fwrite(zero,1,1024,f)==1024);assert(!fseek(f,15*1024,SEEK_SET)&&fwrite(pair,1,1024,f)==1024);assert(!fclose(f));
  std::filesystem::last_write_time(HGS_STORE_FILE,at);                                             // moved, and the file's time says nothing
  {CIniFile ini(fresh);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==4);}
  {CIniFile ini(other);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==9);}{CIniFile ini(other);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==9);}   // "not there" remembered
  {CIniFile ini(other);ini.SetInt("GAMESETTINGS","LANGUAGE",3);assert(homeSettingsSave(ini,other)==1);}
  {CIniFile ini(other);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==3);}{CIniFile ini(fresh);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==4);}}
 // Looked for ahead, a piece a call: as many as were ever written and one, 16 of them at most, for one that is not there; from any piece the options asked for are the ones a whole
 // search finds; another game, a save and a file with another time begin anew; two copies that disagree are said by who asks, not by it.
 {const char *other="sd:/_nds/TWiLightMenu/gamesettings/Other.nds.ini",*none="sd:/_nds/TWiLightMenu/gamesettings/None.nds.ini";
  const auto says=[&](const char*p){CIniFile ini(p);return ini.GetInt("GAMESETTINGS","LANGUAGE",9);};
  const auto pieces=[&](const char*p){int n=1;while(homeSettingsAhead(p)){++n;assert(n<40);}return n;};
  assert(says(path)==2);assert(pieces(none)==2);assert(says(none)==9);
  std::vector<unsigned char> store(256*1024);{FILE*f=fopen(HGS_STORE_FILE,"rb");assert(f&&fread(store.data(),1,store.size(),f)==store.size()&&!fclose(f));}
  const auto lay=[&](const std::vector<unsigned char>&all,int later){FILE*f=fopen(HGS_STORE_FILE,"r+b");assert(f&&fwrite(all.data(),1,all.size(),f)==all.size()&&!fclose(f));
   std::filesystem::last_write_time(HGS_STORE_FILE,std::filesystem::last_write_time(HGS_STORE_FILE)+std::chrono::seconds(later));};
  {auto written=store;for(int i=1;i<16;i++)memset(&written[i*16384+15*1024],0xA5,1024);lay(written,2);}   // something in every piece: a much used store
  assert(says(path)==2);assert(pieces(none)==16);assert(pieces(none)==1);assert(says(none)==9);assert(!*homeSettingsError());
  for(int n=0;n<18;++n)for(const char*p:{fresh,none}){assert(says(path)==2);for(int i=0;i<n;++i)homeSettingsAhead(p);assert(says(p)==(p==fresh?4:9));assert(says(p)==(p==fresh?4:9));}
  assert(says(path)==2);for(int i=0;i<15;++i)homeSettingsAhead(none);                                   // nearly through, then another game's are asked for and saved
  {CIniFile ini(other);ini.SetInt("GAMESETTINGS","LANGUAGE",1);assert(homeSettingsSave(ini,other)==1);}
  assert(pieces(none)==16);assert(says(other)==1);
  assert(says(path)==2);for(int i=0;i<15;++i)homeSettingsAhead(none);                                   // the one that is looked for is saved meanwhile
  {CIniFile ini(none);ini.SetInt("GAMESETTINGS","LANGUAGE",5);assert(homeSettingsSave(ini,none)==1);}
  assert(says(none)==5);assert(says(path)==2);assert(says(none)==5);
  assert(says(path)==2);const char *late="sd:/_nds/TWiLightMenu/gamesettings/Late.nds.ini";for(int i=0;i<15;++i)homeSettingsAhead(late);
  unsigned char rec[512];int32_t v[29]={};v[3]=3;assert(hgsRecordBuild(rec,"Late.nds",1,8,v));
  FILE*f=fopen(HGS_STORE_FILE,"r+b");assert(f&&!fseek(f,100*1024,SEEK_SET)&&fwrite(rec,1,512,f)==512&&!fclose(f));
  std::filesystem::last_write_time(HGS_STORE_FILE,std::filesystem::last_write_time(HGS_STORE_FILE)+std::chrono::seconds(4));
  assert(says(late)==3);                                                                                // written by somebody else, behind the piece it had come to
  assert(says(path)==2);v[3]=4;assert(hgsRecordBuild(rec,"Late.nds",1,8,v));
  f=fopen(HGS_STORE_FILE,"r+b");assert(f&&!fseek(f,100*1024+512,SEEK_SET)&&fwrite(rec,1,512,f)==512&&!fclose(f));
  std::filesystem::last_write_time(HGS_STORE_FILE,std::filesystem::last_write_time(HGS_STORE_FILE)+std::chrono::seconds(8));
  assert(says(fresh)==4||*homeSettingsError());homeSettingsAnew();
  assert(pieces(late)==7);assert(!*homeSettingsError());{CIniFile ini(late);assert(*homeSettingsError());}homeSettingsAnew();
  lay(store,12);assert(says(fresh)==4&&says(late)==9&&says(none)==9);}
 // The search ends at the first batch of sixteen places that was never written, and not before: a store filled in order keeps
 // every record in sight, over the edges of the batches too, a spoiled batch hides nothing, and the next new one goes behind the last.
 {auto name=[](int i){return "sd:/_nds/TWiLightMenu/gamesettings/Row "+std::to_string(i)+".nds.ini";};
  auto have=[&](int i){CIniFile ini(name(i));return ini.GetInt("GAMESETTINGS","LANGUAGE",9);};
  auto place=[&](const std::string&key){FILE*f=fopen(HGS_STORE_FILE,"rb");unsigned char pair[1024];int at=-1;for(int i=0;i<256&&at<0;i++){assert(fread(pair,1,1024,f)==1024);if(memmem(pair,1024,key.c_str(),key.size()+1))at=i;}fclose(f);return at;};
  for(int i=0;i<60;i++){CIniFile ini(name(i));ini.SetInt("GAMESETTINGS","LANGUAGE",i%6);assert(homeSettingsSave(ini,name(i))==1);}
  for(int i=0;i<60;i++)assert(have(i)==i%6);
  assert(have(99)==9);assert(place("Row 59.nds")>=48);
  int first=-1;{FILE*f=fopen(HGS_STORE_FILE,"r+b");unsigned char junk[16384];memset(junk,0xA5,sizeof junk);first=16;assert(!fseek(f,first*1024,SEEK_SET)&&fwrite(junk,1,sizeof junk,f)==sizeof junk);assert(!fclose(f));}
  assert(have(59)==59%6);
  {CIniFile ini(name(99));ini.SetInt("GAMESETTINGS","LANGUAGE",5);assert(homeSettingsSave(ini,name(99))==1);}
  assert(have(99)==5&&place("Row 99.nds")==first);assert(have(59)==59%6);
  for(int i=100;i<100+256;i++){CIniFile ini(name(i));ini.SetInt("GAMESETTINGS","LANGUAGE",i%6);if(homeSettingsSave(ini,name(i))!=1){assert(i>250);break;}assert(have(i)==i%6);assert(i<350);}
  assert(have(400)==9);assert(place("Row 100.nds")==first+1);}
 // Invalid data cannot overwrite the previously durable value, and does not keep the other options from being saved.
 {CIniFile ini(fresh);ini.SetInt("GAMESETTINGS","LANGUAGE",88);ini.SetInt("GAMESETTINGS","SAVE_NUMBER",2);assert(homeSettingsSave(ini,fresh)==1);}
 {CIniFile ini(fresh);assert(ini.GetInt("GAMESETTINGS","SAVE_NUMBER",0)==2);}
 // Looked for ahead, 16 KB a call: what a start reads afterwards is the same, found or not, and a record written in between counts.
 {const char *none="sd:/_nds/TWiLightMenu/gamesettings/Nobody.nds.ini";int calls=0;
  while(homeSettingsAhead(fresh))assert(++calls<=17);
  assert(calls==0);assert(!homeSettingsAhead(fresh)); // already remembered by the read above
  {CIniFile ini(fresh);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==4);}
  for(calls=0;homeSettingsAhead(none);)assert(++calls<=17);
  assert(calls==HGS_STORE_SECTORS/HGS_SD_READ_MAX-1); // the call that finishes returns false
  // The fill test above exhausted every slot. Check refusal first, then make a free slot in the synthetic file.
  {CIniFile ini(none);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==9);ini.SetInt("GAMESETTINGS","LANGUAGE",2);assert(!homeSettingsSave(ini,none));assert(*homeSettingsError());}
  {FILE *f=fopen(HGS_STORE_FILE,"r+b");assert(f);unsigned char clear[1024]={};assert(!fseek(f,-long(sizeof clear),SEEK_END));assert(fwrite(clear,1,sizeof clear,f)==sizeof clear); assert(!fclose(f));}
  homeSettingsAnew();
  {CIniFile ini(none);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==9);ini.SetInt("GAMESETTINGS","LANGUAGE",2);assert(homeSettingsSave(ini,none)==1);}
  {CIniFile ini(none);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==2);}{CIniFile ini(fresh);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==4);}
  const char *lateRow="sd:/_nds/TWiLightMenu/gamesettings/Row 59.nds.ini";assert(homeSettingsAhead(lateRow)); // begin a read, then ask for a different game
  {CIniFile ini(none);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==2);}
  while(homeSettingsAhead(lateRow)){} {CIniFile ini(lateRow);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==59%6);}
  {CIniFile ini(path);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==2);}
  assert(!homeSettingsAhead("fat:/_nds/TWiLightMenu/gamesettings/New Game.nds.ini"));}
 {CIniFile ini(fresh);assert(ini.GetInt("GAMESETTINGS","LANGUAGE",9)==4);}
 // Malformed existing store fails visibly instead of using the legacy writer.
 assert(!truncate(HGS_STORE_FILE,512));
 {CIniFile ini(path);ini.SetInt("GAMESETTINGS","LANGUAGE",5);assert(!ini.SaveIniFile(path));assert(*homeSettingsError());}
 std::filesystem::current_path("/");std::filesystem::remove_all(temp);
 puts("PASS actual CIniFile + store: missing store legacy behavior, fresh missing INI, durable reopen, preserved unknown keys, invalid value and malformed storage failures");
}
