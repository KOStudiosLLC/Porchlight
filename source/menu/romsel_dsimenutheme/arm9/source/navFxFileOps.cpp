#include "navFx.h"
#include "navFileOpsMenu.h"
#include "navUndo.h"
#include "navBurst.h"

// This strong hook replaces the file-operation owner's no-op only after its
// verified commit and final row scanout. MoveAllOut reports once, not per item.
void navFileOpsDidFinish(NavFileOps::Op op, const char *) {
    if (NavUndo::quietly() || navBurstSaid()) return;
    navFxPublished(op == NavFileOps::Op::DeleteGame || op == NavFileOps::Op::DeleteFolder || op == NavFileOps::Op::PutAway || op == NavFileOps::Op::RemoveDeleted);
}
