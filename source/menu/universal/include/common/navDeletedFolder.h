#pragma once
// Where a card's deleted games lie until they are put back or removed for good (navFileOpsNotes.h, navUndo.h): its place on the card and its name in the row.
// Here, because the settings know it too (twlmenusettings.cpp).
namespace NavFileOps {
constexpr const char *DeletedFolder = "Deleted";
}
