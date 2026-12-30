#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

// Which game is a file really? Its four-letter ID is what everything kept "by ID" is found under (details, box, contents,
// cover scans, clip, sound), but a changed copy (a hack, a translation) and some homebrew carry another game's ID.
//
// Told apart by, in this order:
//   homebrew                       never the ID's game
//   gameinfo/copies.txt            made with the art, from the files themselves: "YHNE 0B1C own 5C3D" (the original, and
//                                  its icon's check sum), "CPUE 312D copy", "A2DE 2542 other". The first number is the
//                                  header's check sum: it differs between an original and its changed copy even where
//                                  title and icon do not, and a rename leaves it alone
//   title and icon                 only where nothing is listed
// A changed copy whose title or icon is still the original's has everything of the original's until something of its own
// is there, each kind for itself (navGameKey). A file with another title and another icon only borrows the ID: nothing.
// Titles alone cannot decide it. Over 403 files plain comparison doubted 40 real games ("GTA", "FFCC", a translated
// Japanese title) for 5 changed copies; the rule below doubts one (its maker in the title) and finds 4 of the 5.
namespace NavGameIdentity {
enum class Is : uint8_t { Unknown, Own, Copy, Other };

inline bool idUsable(const char *id) {
 for (int i = 0; i < 4; ++i) if (!((id[i] >= 'A' && id[i] <= 'Z') || (id[i] >= '0' && id[i] <= '9'))) return false;
 return true;
}

// Made with Nintendo's kit, by the four words the program starts with: getGameInfo()'s own test (navApplyRomFacts).
inline bool commercial(const uint32_t *sig, const char *id) {
 if ((sig[0] == 0xE3A0C301 || (sig[0] >= 0xEA000000 && sig[0] < 0xEC000000)) && sig[1] == 0xE58CC208)
  return (sig[2] >= 0xEB000000 && sig[2] < 0xEC000000 && sig[3] >= 0xE3A00000 && sig[3] < 0xE3A01000)
      || (sig[2] == 0xE1DC00B6 && sig[3] == 0xE3500000) || (sig[2] == 0xEAFFFFFF && sig[3] == 0xE1DC00B6);
 return id[0] == 'H' && id[1] == 'N' && id[2] == 'A';
}

// Lower-case words of letters and digits; accents off, apostrophes and marks dropped. Other scripts give no words.
inline std::vector<std::string> words(std::string_view text) {
 static const char fold[] = "aaaaaaaceeeeiiiidnooooo ouuuuypsaaaaaaaceeeeiiiidnooooo ouuuuypy";   // U+00C0..00FF
 std::vector<std::string> out(1);
 for (size_t i = 0; i < text.size(); ++i) {
  const unsigned char c = text[i];
  char put = ' ';
  if (c == '\'') continue;
  if (c == '&') { if (out.back().empty()) out.back() = "and"; else out.push_back("and"); out.emplace_back(); continue; }
  if (c >= '0' && c <= '9') put = c;
  else if ((c | 32) >= 'a' && (c | 32) <= 'z') put = c | 32;
  else if (c == 0xC3 && i + 1 < text.size()) put = fold[(unsigned char)text[++i] & 63];
  else if (c == 0xC2 && i + 1 < text.size()) { ++i; continue; }                                       // ® and the like
  else if (c == 0xE2 && i + 2 < text.size()) { const bool mark = (unsigned char)text[i+1] == 0x84 || (unsigned char)text[i+2] == 0x99; i += 2; if (mark) continue; }
  else if (c >= 0x80) { while (i + 1 < text.size() && ((unsigned char)text[i+1] & 0xC0) == 0x80) ++i; }
  if (put != ' ') out.back() += put; else if (!out.back().empty()) out.emplace_back();
 }
 if (out.back().empty()) out.pop_back();
 return out;
}
inline bool small(const std::string &w) {
 for (const char *s : {"the", "a", "an", "of", "and", "ds", "in", "to", "for", "on", "version", "edition", "game"}) if (w == s) return true;
 return false;
}
// The word itself, or "wario" and "ware" in WarioWare; not "new" in "newer".
inline bool has(const std::vector<std::string> &of, const std::string &w) {
 std::string joined;
 for (const auto &o : of) { if (o == w) return true; joined += o; }
 return w.size() > 3 && joined.find(w) != joined.npos;
}
// "gta" for Grand Theft Auto, "cnt" for Connection.
inline bool shortFor(const std::string &w, const std::vector<std::string> &of) {
 if (w.size() < 2) return false;
 for (size_t at = 0; at + w.size() <= of.size(); ++at) {
  size_t k = 0;
  while (k < w.size() && of[at + k][0] == w[k]) ++k;
  if (k == w.size()) return true;
 }
 for (const auto &o : of) {
  if (o[0] != w[0] || o.size() <= w.size()) continue;
  size_t k = 0;
  for (const char c : o) if (k < w.size() && c == w[k]) ++k;
  if (k == w.size()) return true;
 }
 return false;
}
// How many words of `own` say something the record does not, not even in full.
inline int foreign(const std::vector<std::string> &own, const std::vector<std::string> &record) {
 int n = 0;
 for (const auto &w : own) n += !small(w) && !has(record, w) && !shortFor(w, record);
 return n;
}
// Does a file that calls itself `own` name another game than its ID's `record`? Both ways: it leaves out a word of the
// record's and brings one of its own. Only between English titles: a Japanese, Korean or Chinese edition, and one
// language's own edition, differ from the record's name honestly.
inline bool namesAnother(const char *id, std::string_view record, std::string_view own) {
 if (std::string_view("EOTUPVWXYZ").find(id[3]) == std::string_view::npos) return false;
 const auto r = words(record), o = words(own);
 bool leavesOut = false;
 for (const auto &w : r) leavesOut |= !small(w) && !has(o, w);
 return leavesOut && !o.empty() && foreign(o, r);
}
// A file that names another game: `its` icon and the original's, by check sum. 0: there is none to compare; then a title
// that still says half of the original's ("Mega Man Star Force DX") is taken for a changed copy.
inline Is borrowed(std::string_view record, std::string_view own, uint16_t its, uint16_t original) {
 if (its && original) return its == original ? Is::Copy : Is::Other;
 const auto o = words(own);
 int said = 0, all = 0;
 for (const auto &w : words(record)) if (!small(w)) { ++all; said += has(o, w); }
 return said * 2 >= all ? Is::Copy : Is::Other;
}
constexpr int IconBytes = 0x220;   // a banner's picture and its colours, from 0x20 on
inline uint16_t iconSum(const uint8_t *icon) {
 uint16_t sum = 0xFFFF;
 for (int i = 0; i < IconBytes; ++i) { sum ^= icon[i]; for (int b = 0; b < 8; ++b) sum = sum & 1 ? sum >> 1 ^ 0xA001 : sum >> 1; }
 return sum;
}
// A file's name without its ending and what stands in brackets: "(USA) (Rev 1)", "[Undub]".
inline std::string plainName(std::string_view file) {
 std::string out; int depth = 0;
 for (const char c : file.substr(0, file.rfind('.'))) {
  if (c == '(' || c == '[') ++depth;
  else if (c == ')' || c == ']') depth -= depth > 0;
  else if (!depth) out += c;
 }
 return out;
}

class List {
public:
 struct Row { uint32_t id; uint16_t sum, icon; Is is; };
 static uint32_t pack(const char *id) { return uint32_t((uint8_t)id[0]) | uint32_t((uint8_t)id[1]) << 8 | uint32_t((uint8_t)id[2]) << 16 | uint32_t((uint8_t)id[3]) << 24; }
 // One line of copies.txt. Anything else on a line is a note for people.
 void line(std::string_view l) {
  if (l.size() < 13 || l[4] != ' ' || l[9] != ' ' || !idUsable(l.data())) return;
  const int sum = hex(l.substr(5, 4));
  if (sum < 0) return;
  const auto word = l.substr(10);
  if (word.substr(0, 4) == "copy") set(l.data(), sum, Is::Copy);
  else if (word.substr(0, 5) == "other") set(l.data(), sum, Is::Other);
  else if (word.substr(0, 3) == "own") { const int icon = word.size() > 7 ? hex(word.substr(4, 4)) : 0; set(l.data(), sum, Is::Own, icon > 0 ? icon : 0); }
 }
 void set(const char *id, uint16_t sum, Is is, uint16_t icon = 0) {
  for (auto &r : rows) if (r.id == pack(id) && r.sum == sum) { r.is = is; r.icon = icon; return; }
  if (rows.size() < Most) rows.push_back({pack(id), sum, icon, is});
 }
 // The original's icon, if the original of this ID is listed with one.
 uint16_t icon(const char *id) const {
  for (const auto &r : rows) if (r.id == pack(id) && r.is == Is::Own && r.icon) return r.icon;
  return 0;
 }
 Is find(const char *id, uint16_t sum) const {
  for (const auto &r : rows) if (r.id == pack(id) && r.sum == sum) return r.is;
  return Is::Unknown;
 }
 size_t size() const { return rows.size(); }
 void cut(size_t n) { if (rows.size() > n) rows.erase(rows.begin() + n, rows.end()); }
 static constexpr size_t Most = 512;   // 6 KB
private:
 static int hex(std::string_view four) {
  int n = 0;
  for (const char c : four) {
   const int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
   if (d < 0) return -1;
   n = n << 4 | d;
  }
  return n;
 }
 std::vector<Row> rows;
};

constexpr int KeySize = 13;   // "en/A2DE-2542"
// Artwork may be there twice: as it was made, and in English. The English files have the same names in the same folders, but inside the menu's folder "en";
// a key that means them says so in front. keptId(): the key without that, as it stands in the files themselves.
constexpr const char *English = "en/";
inline const char *keptId(const char *key) { return key[0] == 'e' && key[1] == 'n' && key[2] == '/' ? key + 3 : key; }
inline void keptPath(char *out, size_t size, const char *card, const char *folder, const char *key, const char *end) {
	const char *const id = keptId(key);
	snprintf(out, size, "%s:/_nds/TWiLightMenu/%s%s/%s%s", card, id == key ? "" : English, folder, id, end);
}
inline void inEnglish(char (&key)[KeySize]) { if (key[0] && keptId(key) == key) { memmove(key + 3, key, KeySize - 3); memcpy(key, English, 3); key[KeySize - 1] = 0; } }
// What a file finds things kept by ID under: its ID; with its check sum when it only borrows the ID, or when something of
// its own is kept there (`apart`); homebrew nothing.
inline void key(char (&out)[KeySize], const char *id, uint16_t sum, bool homebrew, Is is, bool apart = false) {
 out[0] = 0;
 if (homebrew || !idUsable(id)) return;
 for (int i = 0; i < 4; ++i) out[i] = id[i];
 out[4] = 0;
 if (is != Is::Other && !apart) return;
 out[4] = '-';
 for (int i = 0; i < 4; ++i) out[5 + i] = "0123456789ABCDEF"[sum >> (12 - 4 * i) & 15];
 out[9] = 0;
}
}
