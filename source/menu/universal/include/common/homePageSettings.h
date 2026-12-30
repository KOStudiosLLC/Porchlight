#pragma once
#include <string>
class CIniFile;
namespace HomePageSettings {
// Call after mounting the SD and before reading Settings. An ordinary, writable
// menu folds prior changes into the files. A guest only reads the mapped pairs.
bool begin();
// Only the applications which call begin() install an overlay.
using Reader = bool (*)(CIniFile &, const std::string &);
inline Reader &reader() { static Reader read; return read; }
#ifdef HOME_GUEST
const char *filter(); // nullptr = use the ordinary file, "" = default
bool autoboot(bool onCard);
// Capture the two external file versions along with the draft. A failed
// read cannot silently turn into an edit based on a default value.
void extras(std::string &filterName, bool &hiya);
bool unconfirmed();
bool save(const std::string *before, const std::string *after, unsigned unread = 0);
#endif
}
