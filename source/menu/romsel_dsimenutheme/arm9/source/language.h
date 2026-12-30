// Language functions.
#ifndef DSIMENUPP_LANGUAGE_H
#define DSIMENUPP_LANGUAGE_H

#include <string>

#define STRING(what,def) extern std::string STR_##what;
#include "language.inl"
#undef STRING

/**
 * Initialize translations.
 * Uses the language ID specified in settings.ui.language.
 *
 * Check the language variable outside of settings to determine
 * the actual language in use.
 */
void langInit(void);
void langThemeCame(bool newLetters);   // the words stay: the new theme's copy hears of them, and new letters are read for them

#endif /* DSIMENUPP_LANGUAGE_H */
