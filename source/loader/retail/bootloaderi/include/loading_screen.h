#ifndef LOADING_SCREEN_H
#define LOADING_SCREEN_H

#include "common.h"

void clearScreen(void);
void esrbOutput(void);
void pleaseWaitOutput(void);
void errorOutput(void);
extern char slot1Other[]; // the name of that program, once a real card's file is read

#endif // LOADING_SCREEN_H
