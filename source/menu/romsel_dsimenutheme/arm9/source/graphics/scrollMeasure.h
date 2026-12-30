// The paused game's scroll words of main layers 1 and 2, read before Home's
// first write to them (interface 2.5, section 6c; hgScrollPattern.h says how).
#pragma once
#ifdef HOME_GUEST_HW
// Once, in the visit's first frames, behind full black, with the main engine's
// blocks mapped as Home maps them and before anything of Home's is on its
// layers. It tells the runtime what it read (hgHwScrollMeasured): the runtime
// writes the four words back on every way out. Costs one to two frames.
void d2MeasureScroll();
void d2MeasureScrollAgain();   // a kept Home's later visits
void d2VideoAgain();           // draw2d.cpp: the block-mapping words, that reading, Home's own scroll words
#endif
