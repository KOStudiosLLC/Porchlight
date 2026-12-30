#pragma once
bool navTransitionHolding(); inline bool navTransitionRowComing() { return navTransitionHolding(); }
int navTransitionRowAt(bool going);
bool navTransitionLifts(int x, int y);
