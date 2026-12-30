#include "navRenamePrototype.h"
#if NAV_RENAME_PROTOTYPE
#include "navRenameLayout.h"
#include "graphics/fontHandler.h"
#include "navDialogInput.h"
#include "navSelectSheetView.h"
#include <algorithm>
#include "graphics/navFooter.h"
#include "graphics/navSheetText.h"
#include "myDSiMode.h"
#include "common/flashcard.h"
#include <memory>
#include <new>
#include <utility>
#include <cstring>
#include "language.h"
#include "sound.h"
#include <nds.h>

#include "navEarly.h"
extern bool showdialogbox, dbox_showIcon, dbox_selectMenu, bannerTextShown;
extern volatile u32 vblankCount;
extern void bgOperations(bool);
namespace {
constexpr auto palette=FontPalette::dialog;
void dot(int x,int y,int ink) {
    if(NavSheet::contains({16,16,240,178},x,y))FontGraphic::textBuf[0][y*256+x]=ink;
}
void line(int x,int y,int dx,int dy,int length,int ink) {
    for(int i=0;i<length;++i)dot(x+i*dx,y+i*dy,ink);
}
void border(NavSheet::Rect r,bool selected) {
    const int ink=int(palette)*4+(selected?3:navSheetWoven()?2:1);
    line(r.left+2,r.top,1,0,r.right-r.left-4,ink);
    line(r.left+2,r.bottom-1,1,0,r.right-r.left-4,ink);
    line(r.left,r.top+2,0,1,r.bottom-r.top-4,ink);
    line(r.right-1,r.top+2,0,1,r.bottom-r.top-4,ink);
    dot(r.left+1,r.top+1,ink);dot(r.right-2,r.top+1,ink);
    dot(r.left+1,r.bottom-2,ink);dot(r.right-2,r.bottom-2,ink);
    if(selected)line(r.left+2,r.bottom-2,1,0,r.right-r.left-4,ink);
}
// What is chosen: filled and framed in the theme's colour, as on every other sheet. The words stand there already.
void chosen(NavSheet::Rect r) {
    for(int y=r.top+1;y<r.bottom-1;++y) {
        u8 *const row=FontGraphic::textBuf[0]+y*256;
        const int in=y==r.top+1||y==r.bottom-2?2:1;
        for(int x=r.left+in;x<r.right-in;++x)if(!row[x])row[x]=NavChoiceFill;
    }
    line(r.left+2,r.top,1,0,r.right-r.left-4,NavChoiceLine);
    line(r.left+2,r.bottom-1,1,0,r.right-r.left-4,NavChoiceLine);
    line(r.left,r.top+2,0,1,r.bottom-r.top-4,NavChoiceLine);
    line(r.right-1,r.top+2,0,1,r.bottom-r.top-4,NavChoiceLine);
    for(int x:{r.left+1,r.right-2})for(int y:{r.top+1,r.bottom-2})dot(x,y,NavChoiceLine);
}
void icon(const NavRename::Key &key,bool enabled) {
    using namespace NavRename;
    const int x=(key.rect.left+key.rect.right)/2,y=key.rect.top+4;
    const int ink=int(palette)*4+(enabled?3:1);
    if(key.kind==Shift) {
        line(x,y,1,1,4,ink);line(x,y,-1,1,4,ink);line(x,y,0,1,8,ink);
    } else if(key.kind==Space) {
        line(x-7,y+1,0,1,5,ink);line(x+7,y+1,0,1,5,ink);line(x-7,y+5,1,0,15,ink);
    } else if(key.kind==Erase) {
        line(x-7,y+4,1,-1,4,ink);line(x-7,y+4,1,1,4,ink);
        line(x-4,y+1,1,0,11,ink);line(x-4,y+7,1,0,11,ink);line(x+6,y+1,0,1,7,ink);
        line(x-1,y+2,1,1,5,ink);line(x-1,y+6,1,-1,5,ink);
    } else if(key.kind==Clear) {
        line(x-3,y+1,1,1,7,ink);line(x-3,y+7,1,-1,7,ink);
    }
}
void open() {
    navInputEnable(false);navSheetChoiceShow();
    dbox_selectMenu=false;dbox_showIcon=false;showdialogbox=true;
    navFooterSheetBare();
}
void close() {
    showdialogbox=false;
    clearText(false);updateText(false);
    bannerTextShown=false;
}
int take(const std::vector<NavRename::Key> &keys,int &selected,unsigned action) {
    using namespace NavArb;
    if(action==ActDialogUp)selected=NavRename::move(keys,selected,0,-1);
    else if(action==ActDialogDown)selected=NavRename::move(keys,selected,0,1);
    else if(action==ActDialogPagePrev)selected=NavRename::move(keys,selected,-1,0);
    else if(action==ActDialogPageNext)selected=NavRename::move(keys,selected,1,0);
    else if(action==ActDialogTouch) {
        int x,y;navDialogPointerPosition(x,y);
        const int hit=NavRename::hit(keys,x,y);
        if(hit>=0){selected=hit;return hit;}
    }
    return action==ActDialogOk?selected:-1;
}
void compose(FontGraphic &body,const std::string &title,const NavRename::Field &field,
        const std::vector<NavRename::Key> &keys,int selected,bool caps,unsigned age,
        const std::vector<std::u16string> &reason={},int page=0,bool menu=false) {
    clearText(false);updateText(false,false);
    const auto runs=NavRename::layout(title,field,keys,reason,page,age,menu,
        body.height(),compactFontHeight(),
        [&](std::u16string_view s){return body.calcWidth(s);},
        [](std::u16string_view s){return calcCompactFontWidth(s);},
        [](std::string_view s){return FontGraphic::utf8to16(s);});
    // Use the packaged Unicode face regardless of theme coverage. Its glyph
    // cache is bounded; all text and keylines share the moving panel bitmap.
    // The title (the first of them, capitals from row 20) starts two rows under what the theme draws at the top of its sheet; the
    // field below leaves it up to six.
    const int lower=navSheetArtEnd()?std::min(6,std::max(0,navSheetArtEnd()+2-20)):0;
    for(const auto &run:runs) {
        const int y=run.y+(&run==&runs.front()?lower:0);
        if(run.compact)printCompact(false,run.x,y,run.text,Alignment::left,palette);
        else body.print(run.x,y,false,run.text,Alignment::left,palette);
        updateText(false,false);
    }
    border({20,menu?42:59,236,menu?64:81},field.selectedAll&&!menu);   // the menu only says the name
    for(size_t i=0;i<keys.size();++i) {
        if(NAV_SELECT_SHEET&&int(i)==selected)chosen(keys[i].rect);else border(keys[i].rect,int(i)==selected);
        icon(keys[i],keys[i].kind==NavRename::Shift && caps);
    }
}
void present(){fontTextTouched(false);navPresentText();}
template<class... A> void draw(A &&...a){compose(std::forward<A>(a)...);present();}
// The sheet's own face is a big file: opened once and kept, its letters with it, where there is room for that.
struct Face {
    std::unique_ptr<FontGraphic> own;
    FontGraphic &font;
    static std::unique_ptr<FontGraphic> &kept(){static std::unique_ptr<FontGraphic> k;return k;}
    // null: no memory for it. The sheet stands in the compact face then, which is there from the start.
    static FontGraphic *open(){
        std::unique_ptr<FontGraphic> f(new(std::nothrow) FontGraphic("nitro:/graphics/font/rename.nftr",true,false));
        return f && f->whole()?f.release():nullptr;
    }
    static FontGraphic *keep(){if(!kept())kept().reset(open());return kept().get();}
    static FontGraphic &or_(FontGraphic *f){return f?*f:*compactFont;}
#if defined(HOME_GUEST) && !HOME_WRITES
    Face():own(open()),font(or_(own.get())){}
#else
    Face():own(!kept()&&!dsiFeatures()?open():nullptr),font(or_(own?own.get():keep())){}
#endif
};
NavFileOps::Outcome cancel() {
    NavFileOps::Outcome out;out.refusal=NavFileOps::refuse(NavFileOps::Why::Nothing);return out;
}
std::string backLabel(){return "\xee\x80\x81 "+STR_FO_CANCEL;}
std::string saveLabel(){return "\xee\x80\x83 "+STR_RN_RENAME;}
}
static std::vector<NavRename::Key> menuKeys(bool carry) {
    return {{{20,77,236,100},STR_RN_TITLE,NavRename::Save},
        {{20,108,236,131},carry?STR_FO_DELETE+" / "+STR_FO_HIDE:STR_RN_OPTIONS,NavRename::MenuOptions},
        {{20,157,236,177},backLabel(),NavRename::Cancel}};
}
#if !defined(HOME_GUEST) || HOME_WRITES
// The folder's sheet, drawn while its tile rests: SELECT then only has to put it up.
static std::string aheadFolder;
static std::unique_ptr<u8[]> aheadPage;
void navRenameThemeCame(){aheadFolder.clear();navSheetEarlyHold(NavSheetFolder,nullptr);}
bool navRenameMenuKept(const std::string &folder){return !folder.empty()&&folder==aheadFolder;}
void navRenameMenuAhead(const std::string &folder) {
    if(!dsiFeatures() || folder.empty() || folder==aheadFolder)return;
    if(!Face::kept()) {   // that much for one pass; ahead of a press only where plenty is left
        void *volatile room=malloc(224*1024);   // volatile: a request nobody uses may be optimised away
        if(!room)return;
        free(room);
        Face::kept().reset(Face::open());return;
    }
    if(!aheadPage)aheadPage.reset(new(std::nothrow)u8[256*192]);
    if(!aheadPage)return;
    static const std::string *name;name=&folder;
    aheadFolder.clear();navSheetEarlyHold(NavSheetFolder,nullptr);navSheetChoiceShow();   // the interrupt may put it up by itself
    const u8 *page=navTextAhead([]{
        NavRename::Field field;field.text=*name;field.selectedAll=true;
        compose(*Face::kept(),STR_SELECT_MENU,field,menuKeys(false),0,false,0,{},0,true);
    },true);
    navSheetEarlyHold(NavSheetFolder,page);
    if(page){memcpy(aheadPage.get(),page,256*192);aheadFolder=folder;}
}
#endif
int navRenameFolderMenu(const std::string &folder,bool carry) {
    Face face;FontGraphic &body=face.font;
    const std::vector<NavRename::Key> keys=menuKeys(carry);
    NavRename::Field field;field.text=folder;field.selectedAll=true;
    int selected=0;unsigned start=vblankCount,last=start;
    NavDialogInput input(NavArb::CtxDialog);
    const bool early=navSheetEarlyTake(NavSheetFolder);
    open();
#if !defined(HOME_GUEST) || HOME_WRITES
    if(!carry && folder==aheadFolder && aheadPage){clearText(false);updateText(false,false);memcpy(FontGraphic::textBuf[0],aheadPage.get(),256*192);present();}
    else
#endif
    draw(body,STR_SELECT_MENU,field,keys,selected,false,0,std::vector<std::u16string>{},0,true);
    if(early)navSheetEarlyAwait();
    input.shown();
    for(;;) {
        navEarlyLeave=true;bgOperations(true);navEarlyLeave=false;
        const auto action=input.take();
        if(action==NavArb::ActDialogCancel || !showdialogbox){snd().playBack();close();return 0;}
        const int old=selected,choice=take(keys,selected,action);
        if(choice>=0){snd().playSelect();close();return choice==0?1:choice==1?2:0;}
        if(old!=selected || (vblankCount-last>=12 && body.calcWidth(field.text)>198)) {
            if(old!=selected)snd().playSelect();
            last=vblankCount;draw(body,STR_SELECT_MENU,field,keys,selected,false,last-start,std::vector<std::u16string>{},0,true);
        }
    }
}
NavFileOps::Outcome navRenameFolder(const std::string &parent,const std::string &folder) {
    NavFileOps::Info info;
    if(!navFileOpsIo().info(NavFileOps::join(parent,folder),info) || !info.exists || !info.dir)return cancel();
    std::vector<NavFileOps::DirEntry> entries;
    std::vector<std::string> titles,extensions;
    if(navFileOpsIo().list(NavFileOps::join(parent,folder),entries)) {
        std::sort(entries.begin(),entries.end(),[](const auto &a,const auto &b){return a.name<b.name;});
        for(const auto &entry:entries) {
            if(titles.size()>=16)break;
            if(!entry.dir && !entry.hidden && NavFileOps::isGame(navFileOpsContext(),entry.name)) {
                titles.push_back(NavFileOps::baseOf(entry.name));extensions.push_back(NavFileOps::extOf(entry.name));
            }
        }
    }
    Face face;FontGraphic &body=face.font;
    NavRename::Editor editor(NavRename::suggestions(folder,titles,extensions,STR_RN_FAVOURITES));
    auto keys=NavRename::keys(editor.caps,editor.symbols,editor.names,backLabel(),saveLabel());
    std::vector<std::u16string> reason;
    int page=0;unsigned start=vblankCount,last=start;
    NavDialogInput input(NavArb::CtxDialog);
    open();draw(body,STR_RN_TITLE,editor.field,keys,editor.selected,editor.caps,0);input.shown();
    for(;;) {
        bgOperations(true);
        const auto action=input.take();
        if(action==NavArb::ActDialogCancel){snd().playBack();close();return cancel();}
        const int old=editor.selected;
        bool dirty=false;
        int choice=-1;
        if(!reason.empty() && (action==NavArb::ActDialogPagePrev || action==NavArb::ActDialogPageNext)) {
            const int pages=(reason.size()+NavRename::LinesPerPage-1)/NavRename::LinesPerPage;
            page=(page+(action==NavArb::ActDialogPageNext?1:pages-1))%pages;dirty=true;
        } else choice=take(keys,editor.selected,action);
        if(old!=editor.selected) {
            if(reason.empty())editor.select(editor.selected,keys);
            start=vblankCount;dirty=true;snd().playSelect();
        }
        if(reason.empty() && action==NavArb::ActDialogDontShow){editor.caps=!editor.caps;dirty=true;}
        if(action==NavArb::ActDialogAlt)choice=int(keys.size())-1;
        if(choice>=0) {
            const auto key=keys[choice];
            if(key.kind==NavRename::Cancel){snd().playBack();close();return cancel();}
            if(!reason.empty()) {
                reason.clear();page=0;editor.selected=editor.names.size();editor.field.selectedAll=true;
            } else if(editor.activate(key)==NavRename::Save) {
                // No writes here: the journal session runs only after closing.
                auto out=NavFileMenu::Planner().rename(parent,folder,editor.field.text);
                if(!out.refusal){close();return out;}
                if(out.refusal.why==NavFileOps::Why::Nothing){close();return cancel();}
                reason=NavRename::lines(FontGraphic::utf8to16(navFileOpsSay(out.refusal)),204,
                    [&](std::u16string_view s){return body.calcWidth(s);});
                editor.selected=1;page=0;snd().playWrong();
            } else snd().playSelect();
            dirty=true;start=vblankCount;
        }
        if(dirty) {
            if(reason.empty())keys=NavRename::keys(editor.caps,editor.symbols,editor.names,backLabel(),saveLabel());
            else keys={{{20,157,125,177},backLabel(),NavRename::Cancel},
                       {{131,157,236,177},"\xee\x80\x80 "+STR_RN_EDIT,NavRename::Save}};
            editor.selected=std::min(editor.selected,int(keys.size())-1);
        }
        if(dirty || (vblankCount-last>=12 && body.calcWidth(editor.field.text)>198)) {
            last=vblankCount;
            draw(body,reason.empty()?STR_RN_TITLE:STR_RN_CANT,editor.field,keys,editor.selected,editor.caps,last-start,reason,page);
        }
    }
}
#endif
