#pragma once
#include "gameCaseRaster.h"
#include "navGameIdentity.h"
#include "stageCompose.h"
#include <array>
#include <tuple>

// The cache that knows what was drawn over the arena since (restoreDamage);
// the host tools key their transcription of gameCase.cpp off this.
#define GAME_CASE_TRAY_DAMAGE 1
namespace GameCaseTrayCache {
struct Key {
    GameCaseRaster::Pose pose{0,0,0,0,0,0,0};
    std::array<char,NavGameIdentity::KeySize> caseId{}, contentsId{};
    uint32_t artRevision=0, contentsRevision=0;
    unsigned caseFlags=0, contentsFlags=0, readiness=0, occupied=0;
    bool operator==(const Key &b) const {
        return std::tie(pose.sinYaw,pose.cosYaw,pose.sinTilt,pose.cosTilt,pose.scale,pose.lift,pose.presence,
            caseId,contentsId,artRevision,contentsRevision,caseFlags,contentsFlags,readiness,occupied)
            ==std::tie(b.pose.sinYaw,b.pose.cosYaw,b.pose.sinTilt,b.pose.cosTilt,b.pose.scale,b.pose.lift,b.pose.presence,
            b.caseId,b.contentsId,b.artRevision,b.contentsRevision,b.caseFlags,b.contentsFlags,b.readiness,b.occupied);
    }
};
// One settled tray only. Never retain selection glow, case fade, or extracted
// contents here; those are applied after restoring this opaque/alpha base.
//
// It also knows the arena it restores into: after a save or a restore the
// arena IS the cached tray, and whatever is drawn over it afterwards (the
// halo, the piece in hand and its shadow, the lid's clips) is recorded in
// `damage` by the caller. The next restore then puts back only that
// (restoreDamage) instead of all 87 KB, and hands back what it put back: with
// what the frame then draws, that is everything that can differ from the frame
// before, which is all the composite has to rewrite (stageCompose.h). Anything
// else that writes the arena (the closed case, the object scene) calls
// arenaChanged() - or invalidate() - and the next restore is a whole one.
//
// Its pixels are read only while valid, so they need no zero fill: the cache
// lives in a heap block made the first time the case is painted (gameCase.cpp
// DetailsStore), and 87 KB of zeroing would land on that tick, work the
// static cache never did.
struct Cache {
    uint16_t pixels[GameCaseRaster::Pixels];
    alignas(4) uint8_t alpha[GameCaseRaster::Pixels];
    Key key{};
    bool valid=false;
    bool arenaHolds=false;              // the arena is this picture except inside `damage`
    StageCompose::Damage damage;        // drawn over the arena since it last was this picture
    // FLAT: laid over the stage's backdrop, so that a piece in hand has it for its picture behind (stageUnder.h) and
    // the tray is neither put back nor laid down again for every picture of the piece. The dots that are not wholly
    // the tray's (its soft edge, its shadow) keep what they were made of, so the cache can be itself again.
    static constexpr int SoftMost=3072;
    uint16_t soft[SoftMost]; bool flat=false; const void *flatOver=nullptr; uint32_t flatSerial=0;
    // `back`: the backdrop's dots behind the arena, `stride` to a row; `serial` changes with its picture. False: too many
    // soft dots, and nothing is changed. `fresh`: the picture was made now.
    GAME_CASE_ARM bool flatten(const uint16_t *back,int stride,uint32_t serial,bool &fresh) {
        fresh=false; if(flat && flatOver==back && flatSerial==serial)return true;
        if(flat)unflatten();
        typedef uint32_t __attribute__((may_alias)) Word;
        const Word *w=reinterpret_cast<const Word *>(alpha);
        int n=0; for(int i=0;i<GameCaseRaster::Pixels;i+=4) if(const uint32_t four=w[i/4]; four && four!=0x1F1F1F1Fu)
            for(int k=i;k<i+4;++k) if(alpha[k] && alpha[k]<31 && pixels[k]!=StageGround::Black && ++n>SoftMost)return false;
        n=0;
        for(int y=0;y<GameCaseRaster::Height;++y) for(int x=0;x<GameCaseRaster::Width;x+=4) {
            const int i=y*GameCaseRaster::Width+x; const uint32_t four=w[i/4];
            if(four==0x1F1F1F1Fu)continue;
            const uint16_t *const b=back+y*stride+x; uint16_t *const p=pixels+i;
            if(!four) { Word *const d=reinterpret_cast<Word *>(p); asm volatile("" : : "r"(*const_cast<const volatile Word *>(d))); const Word *const s=reinterpret_cast<const Word *>(b); d[0]=s[0]; d[1]=s[1]; continue; }
            for(int k=0;k<4;++k) {
                uint8_t &a=alpha[i+k];
                if(a==31)continue;
                if(!a){p[k]=b[k];continue;}
                const uint16_t c=p[k]; p[k]=StageCompose::over(c,a,b[k]);
                if(c!=StageGround::Black){soft[n++]=c;a|=0x80;}
            }
        }
        flat=fresh=true; flatOver=back; flatSerial=serial; return true;
    }
    GAME_CASE_ARM void unflatten() {
        if(!flat)return;
        int n=0; for(int i=0;i<GameCaseRaster::Pixels;++i) { if(!(i&3)) { const uint32_t four=reinterpret_cast<const uint32_t __attribute__((may_alias)) *>(alpha)[i/4]; if(!four || four==0x1F1F1F1Fu) {i+=3;continue;} }
            const uint8_t a=alpha[i]; if(!a || a==31)continue; if(a&0x80){pixels[i]=soft[n++];alpha[i]=a&31;} else pixels[i]=StageGround::Black; }
        flat=false;
    }
    void invalidate() { valid=false; arenaHolds=false; flat=false; }
    void arenaChanged() { arenaHolds=false; }
    // Something drawn over the restored or saved tray.
    void drawnOver(const StageCompose::Rect &r) { if(arenaHolds) damage.add(StageCompose::clipped(r)); }
    void drawnOverAll() { if(arenaHolds) damage.everything(); }
    bool restore(const Key &wanted,uint16_t *out,uint8_t *outAlpha) const {
        if(!valid || !(key==wanted))return false;
        memcpy(out,pixels,sizeof(pixels));memcpy(outAlpha,alpha,sizeof(alpha));return true;
    }
    // As restore(), but when the arena still holds this picture only what was
    // drawn over it is copied back; `restored` says what that was (everything
    // after a whole restore).
    bool restoreDamage(const Key &wanted,uint16_t *out,uint8_t *outAlpha,StageCompose::Damage &restored) {
        if(!valid || !(key==wanted))return false;
        unflatten();
        if(!arenaHolds || damage.all) {
            memcpy(out,pixels,sizeof(pixels));memcpy(outAlpha,alpha,sizeof(alpha));
            restored.everything();
        } else {
            restored=damage;
            int y0,y1; damage.rows(y0,y1);
            int run[StageCompose::Damage::Max][2];
            for(int y=y0;y<y1;++y) for(int k=0,n=damage.runs(y,run);k<n;++k) {
                const int at=y*GameCaseRaster::Width+run[k][0], w=run[k][1]-run[k][0];
                memcpy(out+at,pixels+at,size_t(w)*sizeof(uint16_t));memcpy(outAlpha+at,alpha+at,size_t(w));
            }
        }
        arenaHolds=true; damage.clear();
        return true;
    }
    void save(const Key &rendered,const uint16_t *in,const uint8_t *inAlpha) {
        memcpy(pixels,in,sizeof(pixels));memcpy(alpha,inAlpha,sizeof(alpha));key=rendered;valid=true;flat=false;
        arenaHolds=true; damage.clear();
    }
};
}
