#pragma once
// THE FOLDER AND THE PLAQUE STRAIGHT ON THE STAGE: ONE SWITCH. OBJECT_UNDER 1: their shadow is laid under them on the stage
// itself (objectUnder.h), painted with the runs of stageRuns.h. 0: everything as without either, the same program byte for byte.
// Home only: in the menu the top box falls as a layer of its own, and the plaque would stand without its shadow meanwhile.
#ifndef OBJECT_UNDER
#ifdef HOME_GUEST
#define OBJECT_UNDER 1
#else
#define OBJECT_UNDER 0
#endif
#endif
