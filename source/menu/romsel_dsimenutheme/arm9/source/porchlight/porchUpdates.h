#pragma once
/* porchUpdates.h - Porchlight brings itself up to date (make PORCH_UPDATES=1; without it these are empty). How it works and what it promises: porchSwitch.h
 * (the change-over at the next start) and porchUpdate.h (what is taken, and in which order it is looked at). */
#if PORCH_UPDATES && !defined(HOME_GUEST)
#ifdef __cplusplus
extern "C" {
#endif
void porchUpdatesPass(int touched);     /* once a picture from the page itself: it stands and the keys were read. touched: one was down */
void porchUpdatesSpare(void);           /* right before the page waits for the next picture: the work itself, in the time that is left */
void porchUpdatesStart(void);           /* something is started from the menu: whatever goes on here ends */
int porchUpdatesAsks(void);              /* from the page's wait for a key: is the one question due? It stays due until it was put */
void porchUpdatesQuestion(void);         /* puts it; the page draws itself again afterwards */
int porchUpdatesRests(void);             /* when the lid shuts, before anything else: the page itself rests, no sheet, no start, no change to files. Only then may the next one be asked */
int porchUpdatesLidDue(void);            /* at once when the lid shuts and the page rests: is a look due today? If not, nothing here needs the console awake */
const char *porchUpdatesLid(int pictures);      /* once a picture while the lid is shut and all is black: the word to start updates.srldr with, or NULL */
int porchUpdatesOnTrial(void);          /* before the page: this is a new version's first start. Nothing may start boot.nds again in it, that would be the next start and put the old one back */
int porchUpdatesGoesIn(int asks);       /* 1, before the page: may a version that was kept back go in now? Then boot.nds has to be started at once. 0: it could not be started */
int porchUpdatesOther(int asks);        /* the TWiLight Menu++ from before, on the same card (porchOther.twl.cpp). 0: is it there; 1: it is wanted at the next start, and 0 comes back when all is ready for it */
#ifdef __cplusplus
}
#endif
#else
#define porchUpdatesPass(touched) ((void)0)       /* its argument is not even looked at: the menu without updates is the same program, byte for byte */
#define porchUpdatesSpare() ((void)0)
#define porchUpdatesStart() ((void)0)
#define porchUpdatesRests() 0
#define porchUpdatesAsks() 0
#define porchUpdatesQuestion() ((void)0)
#define porchUpdatesLidDue() 0
#define porchUpdatesLid(pictures) ((const char *)0)
#define porchUpdatesOnTrial() 0
#define porchUpdatesGoesIn(asks) 0
#define porchUpdatesOther(asks) (asks)
#endif
