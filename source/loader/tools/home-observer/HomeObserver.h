#pragma once
#include <cstdint>
namespace melonDS {
class ARM;
class NDS;
extern bool HomeObserverEnabled;
void HomeObserveInstruction(const ARM& cpu);
void HomeObserveFrame(NDS& nds, uint64_t systemCycles);
}
