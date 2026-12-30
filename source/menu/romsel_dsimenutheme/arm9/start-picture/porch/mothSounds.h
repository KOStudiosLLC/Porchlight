// made by lanes/STRING/voice.py from moth.h: the moth's answer to a tap (Hop, one recording at four heights) and its low note while it sleeps
enum { MothTapWords = 400 }; static const unsigned short MothTapTimer[4] = { 849, 756, 636, 567 }, MothTapVolume[4] = { 186, 194, 208, 219 };      // for soundPreparePcm, of 2047, beside the click at 2047
static const unsigned MothTap[401] = {0};   // silent here: see README.md, the sounds
enum { MothSleepWords = 660 }; static const unsigned short MothSleepTimer[1] = { 994 }, MothSleepVolume[1] = { 151 };      // for soundPreparePcm, of 2047, beside the click at 2047
static const unsigned MothSleep[661] = {0};   // silent here: see README.md, the sounds
