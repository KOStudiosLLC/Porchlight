#ifndef LOGGING_H
#define LOGGING_H

#ifdef HOME_GUEST
// Home keeps no log.txt: opening it there would empty the menu's, and its 13 KB of text and calls are room for the theme.
#define logInit() ((void)0)
#define logPrint(...) ((void)0)
#else
extern void logInit(void);
extern void logPrint(const char *format, ...);
#endif

#endif // LOGGING_H

