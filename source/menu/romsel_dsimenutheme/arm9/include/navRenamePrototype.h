#pragma once
#include "common/navRenameConfig.h"
#if NAV_RENAME_PROTOTYPE
#include "navFileOpsMenu.h"
// 0 Back, 1 Rename, 2 Other menu/actions. Neither UI writes to the card.
int navRenameFolderMenu(const std::string &folder, bool carry = false);
bool navRenameMenuKept(const std::string &folder);
void navRenameMenuAhead(const std::string &folder);   // its sheet drawn while the folder's tile rests
NavFileOps::Outcome navRenameFolder(const std::string &parent, const std::string &folder);
#endif
