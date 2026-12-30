#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

// The title panel's banner text, not its filename or its maker's line.
namespace NavGameTitle {
template<class Empty> int language(unsigned version, int game, int title, Empty empty) {
 int lang = (version == 2 || version == 3 || version == 0x103) ? game : title;
 lang = std::max(0, std::min(7, lang));
 while (lang && empty(lang)) --lang;
 return lang;
}
__attribute__((cold)) inline std::string utf8(const std::u16string &text) {   // once a game: for size
 std::string out;
 for (size_t i = 0; i < text.size(); ++i) {
  uint32_t cp = text[i];
  if (cp >= 0xd800 && cp <= 0xdbff && i + 1 < text.size() && text[i+1] >= 0xdc00 && text[i+1] <= 0xdfff)
   cp = 0x10000 + ((cp - 0xd800) << 10) + (text[++i] - 0xdc00);
  else if (cp >= 0xd800 && cp <= 0xdfff) cp = 0xfffd;
  if (cp < 0x80) out += char(cp);
  else if (cp < 0x800) { out += char(0xc0 | cp >> 6); out += char(0x80 | (cp & 63)); }
  else if (cp < 0x10000) { out += char(0xe0 | cp >> 12); out += char(0x80 | ((cp >> 6) & 63)); out += char(0x80 | (cp & 63)); }
  else { out += char(0xf0 | cp >> 18); out += char(0x80 | ((cp >> 12) & 63)); out += char(0x80 | ((cp >> 6) & 63)); out += char(0x80 | (cp & 63)); }
 }
 return out;
}
// Words a company's name ends in, but never begins with: "Entertainment USA".
inline bool companyWords(std::u16string_view line) {
 static constexpr std::u16string_view known[] = {u"interactive", u"entertainment", u"software", u"games", u"studios", u"publishing",
  u"company", u"inc", u"ltd", u"co", u"corp", u"llc", u"of", u"america", u"europe", u"usa"};
 bool any = false;
 for (size_t i = 0; i < line.size();) {
  std::u16string word;
  for (; i < line.size() && line[i] != u' '; ++i)
   if (line[i] != u'.' && line[i] != u',') word += line[i] >= u'A' && line[i] <= u'Z' ? char16_t(line[i] + 32) : line[i];
  ++i;
  if (word.empty()) continue;
  if (std::find(std::begin(known), std::end(known), word) == std::end(known)) return false;
  any = true;
 }
 return any;
}
// A maker's line without a copyright mark and its year: "©2007 Electronic Arts Inc."
__attribute__((cold)) inline std::u16string companyName(std::u16string line) {
 for (const std::u16string_view mark : {u"(c)", u"(C)", u"©"}) if (line.compare(0, mark.size(), mark) == 0) line.erase(0, mark.size());
 const auto start = line.find_first_not_of(u' ');
 line.erase(0, start == line.npos ? line.size() : start);
 if (line.size() > 5 && line[4] == u' ' && std::all_of(line.begin(), line.begin() + 4, [](char16_t c) { return c >= u'0' && c <= u'9'; })) line.erase(0, 5);
 return line;
}
// Titles whose spaces the maker left out: "PhoenixWright:AceAttorney" (so it stands in two of Capcom's games). A colon in front of a
// capital gets one; a line without any that is run together on both sides of the colon gets them all. "Re:coded", "WarioWare: Touched!"
// and "PictoChat" stay. Of 496 games in six languages each it changes five titles.
__attribute__((cold)) inline void spaced(std::u16string &text) {
 const auto capital = [](char16_t c) { return c >= u'A' && c <= u'Z'; };
 const auto joint = [&](size_t i) { return capital(text[i]) && text[i-1] >= u'a' && text[i-1] <= u'z'; };
 const auto runs = [&](size_t a, size_t b) { while (++a < b) if (joint(a)) return true; return false; };
 for (size_t from = 0, to; from < text.size(); from = to + 1) {
  to = std::min(text.find(u'\n', from), text.size());
  const size_t colon = text.find(u':', from);
  const bool all = colon < to && text.find(u' ', from) >= to && runs(from, colon) && runs(colon + 1, to);
  for (size_t i = from + 2; i < to; ++i) if ((capital(text[i]) && text[i-1] == u':') || (all && joint(i))) { text.insert(i++, 1, u' '); ++to; }
 }
}
// A title of two or more lines ends with its maker's: so in the 463 games this was
// read from. A long name takes two ("Warner Bros." over "Interactive Entertainment",
// five of them); one title is left above it. Splits `text` there and returns the maker as companyName() has it; empty for one line.
// The wide Japanese space between two Latin words becomes a plain one.
inline std::u16string takeMakerAsWritten(std::u16string &text) {
 constexpr auto blank = u" \t\r\n";
 for (size_t i = 1; i + 1 < text.size(); ++i) if (text[i] == u'\u3000' && text[i-1] < 0x80 && text[i+1] < 0x80) text[i] = u' ';
 const auto end = text.find_last_not_of(blank);
 text.erase(end == text.npos ? 0 : end + 1);
 const auto cut = text.find_last_of(u'\n');
 if (cut == text.npos || text.find_first_not_of(blank) > cut) return {};
 auto maker = text.substr(text.find_first_not_of(blank, cut));
 text.erase(text.find_last_not_of(blank, cut) + 1);
 const auto above = text.find_last_of(u'\n');
 if (above == text.npos || !companyWords(maker)) return companyName(maker);
 // "Videogame / Warner Bros.": the title's end and the maker's beginning in one line.
 const auto slash = text.rfind(u" / ");
 const auto from = slash != text.npos && slash > above ? slash + 3 : text.find_first_not_of(blank, above);
 maker = text.substr(from) + u' ' + maker;
 text.erase(text.find_last_not_of(blank, (slash != text.npos && slash > above ? slash : above)) + 1);
 return companyName(maker);
}
__attribute__((cold)) inline std::u16string takeMaker(std::u16string &text) {
 auto maker = takeMakerAsWritten(text);
 spaced(text);
 return maker;
}
// No title in any language holds these: half a character, a number that is no character, a control mark. The banner
// is damaged or was never one, and the file's name says more.
inline bool rubbish(std::u16string_view text) {
 for (size_t i = 0; i < text.size(); ++i) {
  const char16_t c = text[i];
  if (c >= 0xd800 && c <= 0xdbff && i + 1 < text.size() && text[i+1] >= 0xdc00 && text[i+1] <= 0xdfff) { ++i; continue; }
  if ((c >= 0xd800 && c <= 0xdfff) || c >= 0xfffe || (c >= 0xfdd0 && c <= 0xfdef) || (c < 0x20 && c != u'\n' && c != u'\r' && c != u'\t')) return true;
 }
 return false;
}
inline std::u16string words(const char16_t *banner) {
 std::u16string text;
 for (int i = 0; banner && i < 128 && banner[i]; ++i) text += banner[i];
 if (rubbish(text)) text.clear();
 return text;
}
inline std::string body(const char16_t *banner) {
 std::u16string text = words(banner);
 takeMaker(text);
 std::u16string joined;
 bool space = false;
 for (const char16_t c : text) {
  if (c == u'\n' || c == u'\r' || c == u'\t' || c == u' ') { space = !joined.empty(); continue; }
  if (space) joined += u' ';
  joined += c; space = false;
 }
 return utf8(joined);
}
// The banner's first line only: what a game-on-game folder is named from
// (sharedTitleWords). Owner-facing prompts use body() instead.
inline std::string firstLine(const char16_t *banner) {
 std::u16string text = words(banner);
 text.erase(std::min(text.find_first_of(u"\r\n"), text.size()));
 spaced(text);
 return utf8(text);
}
inline std::string maker(const char16_t *banner) {
 std::u16string text = words(banner);
 return utf8(takeMaker(text));
}
inline std::string stem(const std::string &name) {
 const auto dot = name.find_last_of('.');
 return dot == name.npos || dot == 0 ? name : name.substr(0, dot);
}
struct Options { int gameLanguage = 1, titleLanguage = 1; std::string icons; bool custom = false; };
template<class Measure> std::u16string window(const std::u16string &name, unsigned age, Measure measure) {
 if (measure(name) <= 220) return name;
 size_t offset = age < 90 ? 0 : std::min<size_t>(((age-90)/10) % (name.size()+12), name.size()-1);
 if (offset && name[offset] >= 0xdc00 && name[offset] <= 0xdfff) --offset;
 size_t end=offset;
 while (end<name.size()) {
  const size_t next=end+((name[end]>=0xd800 && name[end]<=0xdbff && end+1<name.size()) ? 2 : 1);
  if (measure(std::u16string_view(name).substr(offset,next-offset))>220) break;
  end=next;
 }
 return name.substr(offset,end-offset);
}
// Read-only cold path for games outside the current icon slots. Uses the same
// banner language and title-body functions as those slots, never repurposes 40.
std::string read(const std::string &path, const Options &options);
}
