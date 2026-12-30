#pragma once
#include "navSelectSheet.h"
#include "common/navShortcutTable.h"
namespace NavSelectSheet {
// Presentation observes the arbiter's immutable decisions. The main thread
// remains their sole consumer and performs all settings/I/O/sound work.
struct Input {
    NavArb::Intent seen[8] = {};
    unsigned at = 0;
    bool observe(Sheet &sheet, unsigned ctx, const NavArb::Intent &it) {
        if(sheet.phase==Phase::Leaving || ctx!=(sheet.L.page==Page::Menu?NavArb::CtxSelectMenu:NavArb::CtxPrefs))return false;
        for(const auto &s:seen)if(s.gen==it.gen&&s.frame==it.frame&&s.row==it.row&&s.action==it.action)return false;
        seen[at++%8]=it;
        if(sheet.L.page==Page::Menu&&(it.action==NavArb::ActPrefPrevious||it.action==NavArb::ActPrefNext))sheet.turned=sheet.row==sheet.valueRow||sheet.row==sheet.turnRow?sheet.row:-1;
        if(sheet.L.page==Page::Menu&&sheet.row==sheet.valueRow&&(it.action==NavArb::ActMenuChoose||it.action==NavArb::ActPrefPrevious||it.action==NavArb::ActPrefNext)){
            sheet.value(it.action==NavArb::ActMenuChoose?0:it.action==NavArb::ActPrefNext?1:-1);return false;}
        if(sheet.L.page==Page::Menu&&(it.action==NavArb::ActPrefPrevious||it.action==NavArb::ActPrefNext)){
            if(sheet.row==sheet.turnRow)sheet.value(it.action==NavArb::ActPrefNext?1:-1);
            return false;}   // the others have none
        switch(it.action){
        case NavArb::ActMenuUp:case NavArb::ActPrefUp:sheet.step(-1);break;
        case NavArb::ActMenuDown:case NavArb::ActPrefDown:sheet.step(1);break;
        case NavArb::ActMenuChoose:case NavArb::ActPrefChange:
        case NavArb::ActPreferences:case NavArb::ActPrefClose:sheet.choose();break;
        case NavArb::ActPrefPrevious:sheet.change(-1);sheet.choose();break;
        case NavArb::ActPrefNext:sheet.change(1);sheet.choose();break;
        case NavArb::ActMenuClose:sheet.leave();return true;
        default:break;
        }
        return false;
    }
};
}
