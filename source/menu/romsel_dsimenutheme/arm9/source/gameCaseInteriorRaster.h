#pragma once
#include "gameCaseRaster.h"
#include "stageGround.h"
#include "stageShadow.h"
#include "stageEdges.h"
#include "stageTurnLight.h"
#include <array>
#include <cstdlib>

#if defined(HOME_GUEST) && HOME_WRITES
uint8_t *coldDrawingRoom();   // coldPages.cpp
#endif
namespace GameCaseInteriorRaster {
using namespace GameCaseRaster;
struct Vertex { int x,y,z; };
// `order` is the face's place in the scene as built; faces at equal depth are
// drawn in that order (see Scene::draw).
// One room for the two ways of drawing, which are never at work together and leave nothing in it for the next picture: the
// arena's depth here, the faces, prints and edges of a picture going straight onto the stage there (stageBands.h, Work).
constexpr size_t DrawingRoom = STAGE_OVERHAUL ? sizeof(void *) == 4 ? 68128 : 91392 : sizeof(uint16_t) * Pixels;
// The menu takes it from its working memory at the first picture and keeps it: its fixed memory has to end 32 KB below the
// linker's line, in the build for two consoles as well (tools/cold-pages/memory-budget.json). Home counts the other way
// round and keeps it fixed. nullptr: no memory; whoever draws leaves the picture out and asks again at the next.
#if STAGE_OVERHAUL && !defined(HOME_GUEST) && !defined(STAGE_ROOM_FIXED)   // STAGE_ROOM_FIXED: a test program without a working memory
inline uint8_t *drawingRoom() { static uint8_t *room = nullptr; if (!room) room = static_cast<uint8_t *>(aligned_alloc(32, DrawingRoom)); return room; }
#elif defined(HOME_GUEST) && HOME_WRITES   // it shares its place with the work on files (coldFiles.h): nullptr while that runs
inline uint8_t *drawingRoom() { return ::coldDrawingRoom(); }
#else
inline uint8_t *drawingRoom() { alignas(32) static uint8_t room[DrawingRoom]; return room; }
#endif
struct Face { Point p[4]; int depth; const uint16_t *texture; int shade; uint16_t solid; int tw,th; int order = 0; };
inline void casePlastic(uint16_t *p) {
    // Fine, stationary moulding grain. No large lighting shapes are baked
    // into the material; the bevels and channels supply their own shading.
    for(unsigned y=0;y<128;++y)for(unsigned x=0;x<128;++x) {
        unsigned hash=(x+1)*0x45d9f3bu^(y+1)*0x119de1f3u;hash^=hash>>16;
        const int c=5+((hash&15)==0);p[y*128+x]=rgb(c,c,c+1);
    }
    const char letters[]="Ninted oDS";
    const uint8_t glyphs[][7]={
        {17,25,25,21,19,19,17},{4,0,12,4,4,4,14},{0,0,30,17,17,17,17},
        {4,4,31,4,4,4,3},{0,0,14,17,31,16,14},{1,1,15,17,17,17,15},
        {0,0,0,0,0,0,0},{0,0,14,17,17,17,14},{30,17,17,17,17,17,30},
        {15,16,16,14,1,1,30}
    };
    const char *word="NintendoDS";
    for(int k=0;word[k];++k) {
        const auto &g=glyphs[strchr(letters,word[k])-letters];
        for(int y=0;y<7;++y)for(int x=0;x<5;++x)if(g[y]&(16>>x)) {
            const int u=114+y,v=120-k*6-x;
            p[(v+1)*128+u+1]=rgb(6,6,7);p[v*128+u]=rgb(3,3,4);
        }
    }
}
inline const uint16_t *contactStrip() {
    static const auto pixels=[] {
        std::array<uint16_t,68*16> p{};
        for(int y=0;y<16;++y)for(int x=0;x<68;++x)
            p[y*68+x]=(x%4==3||y==15)?rgb(3,3,3):y<3?rgb(9,17,10):rgb(25,20,7);
        return p;
    }();
    return pixels.data();
}
inline const uint16_t *insertionArrow() {
    static const auto pixels=[] {
        std::array<uint16_t,64*8> p{};p.fill(rgb(7,7,8));
        for(int y=1;y<6;++y)for(int x=32-(6-y);x<=32+(6-y);++x)p[y*64+x]=rgb(3,3,4);
        return p;
    }();
    return pixels.data();
}
inline const uint16_t *rearMould() {
#ifdef HOME_GUEST
    // Home: 24 KB that only an opened case needs, so they come from the heap then. Without them the back is plain.
    static uint16_t *pixels;
    if(pixels || !(pixels=static_cast<uint16_t *>(malloc(128*96*sizeof(uint16_t)))))return pixels;
    [] {
        uint16_t *const p=pixels;std::fill_n(p,128*96,rgb(7,7,8));
#else
    static const auto pixels=[] {
        std::array<uint16_t,128*96> p{};p.fill(rgb(7,7,8));
#endif
        const char letters[]="NintendoTR-005PA.ED";
        const uint8_t glyphs[][7]={
            {17,25,25,21,19,19,17},{4,0,12,4,4,4,14},{0,0,30,17,17,17,17},
            {4,4,31,4,4,4,3},{0,0,14,17,31,16,14},{0,0,30,17,17,17,17},
            {1,1,15,17,17,17,15},{0,0,14,17,17,17,14},
            {31,4,4,4,4,4,4},{30,17,17,30,20,18,17},{0,0,0,31,0,0,0},
            {14,17,19,21,25,17,14},{14,17,19,21,25,17,14},{31,16,16,30,1,17,14},
            {30,17,17,30,16,16,16},{14,17,17,31,17,17,17},{0,0,0,0,0,6,6},
            {31,16,16,30,16,16,31},{30,17,17,17,17,17,30}
        };
        auto text=[&](const char *s,int x,int y) {
            for(;*s;++s,x+=6) {
                const char *g=strchr(letters,*s);if(!g)continue;const auto &rows=glyphs[g-letters];
                for(int yy=0;yy<7;++yy)for(int xx=0;xx<5;++xx)if(rows[yy]&(16>>xx)) {
                    p[(y+yy+1)*128+x+xx+1]=rgb(10,10,11);
                    p[(y+yy)*128+x+xx]=rgb(4,4,5);
                }
            }
        };
        // Shallow moulded plate and logo, referenced from the cartridge backs.
        // These are material details on one surface, never extra polygons.
        for(int y=5;y<90;++y)for(int x=6;x<122;++x) {
            if((x==6||x==121||y==5||y==89)&&!(x<10&&y<9)&&!(x>117&&y<9))p[y*128+x]=rgb(6,6,7);
            const int dx=x-64,dy=y-32,d=dx*dx*100+dy*dy*1156;
            if(d>=99000&&d<116000)p[y*128+x]=dy<0?rgb(4,4,5):rgb(10,10,11);
        }
        text("Nintendo",40,28);text("NTR-005 PAT.PEND.",16,51);
#ifdef HOME_GUEST
    }();
    return pixels;
#else
        return p;
    }();
    return pixels.data();
#endif
}
GAME_CASE_ARM inline Point surfacePoint(Vertex v,const Pose &p,int u,int texV) {
    // Keep rotated coordinates fractional until projection. Rounding each
    // panel corner to whole world units makes coplanar surfaces drift apart.
    const int64_t rx=int64_t(v.x)*p.cosYaw+int64_t(v.z)*p.sinYaw;
    const int64_t rz=-int64_t(v.x)*p.sinYaw+int64_t(v.z)*p.cosYaw;
    const int64_t ry=int64_t(v.y)*p.cosTilt+( -rz*p.sinTilt >> 12);
    const int64_t depth=int64_t(v.y)*p.sinTilt+(rz*p.cosTilt >> 12);
    // The three divisions by the camera term share one reciprocal: Divisor is
    // C++'s / exactly (gameCaseRaster.h; run-exact-divide), for either camera.
    #if !NAV_SHARED_CAMERA
    int64_t vy=ry-int64_t(p.lift)*16, vz=depth; StageCamera::view(vy,vz,p.camera);
    const int64_t camera=int64_t(p.camera.distance)*4096+vz;
    const Divisor byCamera(camera);
    return {p.camera.axisXQ8+int(byCamera(rx*p.scale*p.camera.projectionScale)),
        p.camera.eyeRowQ8+int(byCamera(vy*p.scale*p.camera.projectionScale)),u<<16,texV<<16,
        int(byCamera(int64_t(1)<<36))};
#else
    const int64_t camera=CameraDistance*4096+depth;
    const Divisor byCamera(camera);
    return {96*256+int(byCamera(rx*p.scale*ProjectionScale)),
        CenterY*256+int(byCamera((ry-int64_t(p.lift)*16)*p.scale*ProjectionScale)),u<<16,texV<<16,
        int(byCamera(int64_t(1)<<36))};
#endif
}
// Where the corners of one piece are on the screen, each worked out once: several of its faces meet in one, and a corner
// is three exact divisions. Good for one piece in one pose: clear() comes first.
struct Corners {
    static constexpr int Room=64;
    struct One { int x,y,z; Point p; } one[Room]; uint32_t known[Room/32];
    void clear() { known[0]=known[1]=0; }
    // The corner's place; `have`: it holds this one already, else the caller works it out.
    GAME_CASE_ARM One &at(int x,int y,int z,bool &have) {
        const uint32_t h=(uint32_t(x)*0x9E3779B1u+uint32_t(y)*0x85EBCA77u+uint32_t(z)*0xC2B2AE3Du)>>26,bit=1u<<(h&31); One &o=one[h];
        have=(known[h>>5]&bit) && o.x==x && o.y==y && o.z==z;
        if(!have) { known[h>>5]|=bit; o.x=x;o.y=y;o.z=z; }
        return o;
    }
};
inline Corners corners;
// The case's floor line (stageGround.h): HoverPx under the closed case's
// lowest point at its browsing rest pose (gameCase.cpp: yaw -2000, tilt -420,
// 1x, the rest lift), lowered by what its own turntable reaches below that pose
// - turned edge-on, its near bottom corner comes down 3-4 rows and its
// footprint is at its deepest (CaseEnvelopePx, measured by
// tools/host-tests/stage_ground_test.cpp). The piece in hand and the card on its
// own stand on the same line. The player's zoom moves the case toward or away
// from the viewer, and StageGround::floorRow() moves the line with it.
// The case's camera: the projection its body is drawn with (surfacePoint()
// above), which its floor line, its shadow and the shadow of the piece in hand
// are cast with too. The chosen case camera and the diagnostic shared camera
// change surfacePoint() and this line together, so the ground follows.
constexpr StageGround::Camera CaseCamera=StageCamera::profile(StageCamera::Kind::Case);
#if NAV_SHARED_CAMERA
static_assert(CaseCamera.distance==CameraDistance && CaseCamera.projectionScale==ProjectionScale && CaseCamera.axisXQ8==96*256 && CaseCamera.eyeRowQ8==CenterY*256,
              "the case's ground is cast with the camera surfacePoint() draws its body with");
#endif
constexpr int CaseGround[8][3]={{-64,-57,-7},{64,-57,-7},{64,57,-7},{-64,57,-7},{-64,-57,7},{64,-57,7},{64,57,7},{-64,57,7}};
constexpr int CaseEnvelopePx=1; // chosen level case camera (A), also Today
constexpr int CaseFloorQ8=StageGround::floorUnder(StageGround::lowestRowQ8(CaseGround,8,-2000,-420,4096,RestLift,CaseCamera))+CaseEnvelopePx*256;
#if !NAV_SHARED_CAMERA
constexpr int cameraFloor(StageGround::Camera cam) {
    return StageGround::floorUnder(StageGround::lowestRowQ8(CaseGround,8,-2000,-420,4096,RestLift,cam))+CaseEnvelopePx*256;
}
constexpr int CardFloorQ8=cameraFloor(StageCamera::profile(StageCamera::Kind::Card));
// A shorter lens gives the tall held manual room to turn. Keep its floor at
// least as low as the case's so that extra room is not taken away again.
constexpr int ManualFloorQ8=std::max(CaseFloorQ8,cameraFloor(StageCamera::profile(StageCamera::Kind::Manual)));
#endif
struct Scene {
    static constexpr int Capacity=256;
    Face faces[Capacity]; int count = 0;
    bool overflowed=false;
    Pose pose;
    // offsetZ moves a piece taken out of the tray (gameCaseItem.h) toward or
    // away from the viewer; the tray and the closed case always leave it 0.
    int hingeSin, hingeCos, shift, offsetY=0, offsetZ=0;
    int hingeGap() const { return 4*(4096-hingeCos)/8192; }
    Vertex transform(Vertex v, bool lid) const {
        if (lid) {
            const int x = v.x + 64;
            v.x = -64 + (x * hingeCos + v.z * hingeSin) / 4096;
            v.z = (-x * hingeSin + v.z * hingeCos) / 4096;
        }
        v.x += shift+(lid?-hingeGap():hingeGap());
        v.y += offsetY;
        v.z += offsetZ;
        return v;
    }
    GAME_CASE_ARM void caseShadow(uint16_t *pixels,uint8_t *alpha) const {
        int corners[16][3];
        for(int i=0;i<16;++i) {
            const bool lid=i>=8;
            const auto v=transform({i&4?64:-64,i&2?57:-57,lid?(i&1?0:-7):(i&1?7:0)},lid);
            corners[i][0]=v.x;corners[i][1]=v.y;corners[i][2]=v.z;
        }
        GameCaseRaster::shadow(pose,pixels,alpha,corners,16);
    }
    // The case's corners, as caseShadow() casts from: the base and the lid,
    // through the hinge and the tray's own slide.
    void caseCorners(int (&corners)[16][3]) const {
        for(int i=0;i<16;++i) {
            const bool lid=i>=8;
            const auto v=transform({i&4?64:-64,i&2?57:-57,lid?(i&1?0:-7):(i&1?7:0)},lid);
            corners[i][0]=v.x;corners[i][1]=v.y;corners[i][2]=v.z;
        }
    }
    // The ground shadow through the one model every object on this screen
    // shares (stageGround.h): cast from `corners` (this scene's frame), onto the
    // view's floor line `floorQ8`. `restScale`/`restLiftQ8` say what REST is for
    // this pose; `anchorXQ8` is any sideways nudge the body is drawn with.
    // `under`: the floor already holds the open case and its shadow (the piece
    // in hand): meet the case's shadow as the darker of the two, stay under bodies.
    GAME_CASE_ARM StageGround::Rect groundShadow(uint16_t *pixels,uint8_t *alpha,const int (*corners)[3],int count,
                                                 int floorQ8,int restScale,int restLiftQ8,int anchorXQ8=0,bool under=false) const {
        const StageGround::Look look{pose.sinYaw,pose.cosYaw,pose.sinTilt,pose.cosTilt,pose.scale,pose.lift,
                                     restScale,restLiftQ8,anchorXQ8,0,std::clamp(pose.presence,0,4096)};
        #if !NAV_SHARED_CAMERA
        const auto cam=pose.camera;
#else
        const auto cam=CaseCamera;
#endif
        const StageGround::Band band=StageGround::cast({corners,count},look,floorQ8,cam);
        return under?StageGround::drawUnder(band,pixels,alpha):StageGround::draw(band,pixels,alpha);
    }
    // The shadow of the body just drawn inside `body` (stageShadow.h), on the
    // picture behind it. `restScale`/`restLiftQ8`: this pose at rest.
    GAME_CASE_ARM StageGround::Rect shadowBehind(uint16_t *pixels,uint8_t *alpha,const StageGround::Rect &body,
                                                 int restScale,int restLiftQ8) const {
        return StageShadow::behind(body,StageShadow::law(StageShadow::heightOf(pose.scale,restScale,pose.lift,restLiftQ8),
                                                         std::clamp(pose.presence,0,4096),StageShadow::Behind),pixels,alpha);
    }
    // The shadow a piece about to be drawn throws on what the arena holds: its
    // box `corners` in this scene's frame, `heightQ8` dots above it, and moved
    // on the screen as the body will be.
    GAME_CASE_ARM StageGround::Rect shadowUnder(uint16_t *pixels,uint8_t *alpha,const int (&corners)[8][3],
                                                int heightQ8,int moveXQ8,int moveYQ8) const {
        int seen[8][2];
        for(int i=0;i<8;++i) { const auto q=surfacePoint({corners[i][0],corners[i][1],corners[i][2]},pose,0,0); seen[i][0]=q.x+moveXQ8; seen[i][1]=q.y+moveYQ8; }
        StageShadow::outlineOf(seen,StageShadow::Outline);
        return StageShadow::cast<true>(StageShadow::Outline,StageShadow::law(heightQ8,std::clamp(pose.presence,0,4096),StageShadow::OnCase),pixels,alpha);
    }
    GAME_CASE_ARM void quad(const Vertex (&vertices)[4], bool lid, const uint16_t *texture,
              int shade=32, uint16_t solid=rgb(5,5,6), int tw=128,int th=128,const int (*uv)[2]=nullptr) {
        Face face{}; face.texture=texture;face.shade=shade;face.solid=solid;face.tw=tw;face.th=th;
        for(int i=0;i<4;++i) {
            const auto w=transform(vertices[i],lid); const int u=uv?uv[i][0]:(i==1||i==2?tw-1:0),v=uv?uv[i][1]:(i>=2?th-1:0);
            if(!onePiece) face.p[i]=surfacePoint(w,pose,u,v);
            else { bool have; auto &o=corners.at(w.x,w.y,w.z,have); if(!have)o.p=surfacePoint(w,pose,0,0); face.p[i]=o.p;face.p[i].u=u<<16;face.p[i].v=v<<16; }
            const int rz=(-w.x*pose.sinYaw+w.z*pose.cosYaw)/4096;
            #if !NAV_SHARED_CAMERA
            (void)rz; face.depth-=face.p[i].depth; // far first in this camera's view
#else
            face.depth+=(w.y*pose.sinTilt+rz*pose.cosTilt)/4096;
#endif
        }
        if(living) {
            int64_t n[3]; const Vertex &a=vertices[0],&b=vertices[1],&c=vertices[2],&d=vertices[3];
            const int ax=c.x-a.x,ay=c.y-a.y,az=c.z-a.z,bx=d.x-b.x,by=d.y-b.y,bz=d.z-b.z;   // the diagonals: right for a triangle's doubled corner too
            n[0]=-(int64_t(ay)*bz-int64_t(az)*by);n[1]=-(int64_t(az)*bx-int64_t(ax)*bz);n[2]=-(int64_t(ax)*by-int64_t(ay)*bx);
            meetFace(face,n,lid);
        }
        addFace(face);
    }
    bool onePiece=false;   // quad(): what is being added is one piece in one pose (Corners)
    // The light a face meets as the object turns (stageTurnLight.h). Off for a scene that is kept as a picture.
    bool living=false;
    StageTurnLight::Met met{};
    bool moving=false;   // in quick motion nobody sees a soft edge, and everybody sees a picture that comes late: drawn plain
    GAME_CASE_ARM void meetFace(Face &face,const int64_t (&n)[3],bool lid) const {
        (void)lid; int u[3]; if(!StageTurnLight::unit(n,u))return;
        const int nx=u[0],ny=u[1],nz=u[2];
        if(face.texture)face.shade=std::clamp((face.shade*StageTurnLight::taken(met,nx,ny,nz)+2048)>>12,0,32);
        else face.solid=StageTurnLight::plastic(face.solid,met,nx,ny,nz,8);
    }
    // The clear sleeve over a closed case's covers (128 texels wide): a streak with a thin one before it, which
    // crosses the picture while the case turns through about 40 degrees. After draw().
    GAME_CASE_ARM void sleeveStreak(const uint16_t *front,uint16_t *pixels,uint8_t *alpha) const {
        for(int k=0;k<count;++k) {
            const Face &f=faces[k]; if(!f.texture||f.tw!=128)continue;
            const int turned=f.texture==front?pose.sinYaw:-pose.sinYaw,centre=64+(turned+420)*300/4096;
            StageTurnLight::sheen(f.p,centre,22,30,8,pixels,alpha);
            StageTurnLight::sheen(f.p,centre-38,22,12,4,pixels,alpha);
        }
    }
    GAME_CASE_ARM void addFace(const Face &face) {
        const auto *p=face.p;
        if(int64_t(p[1].x-p[0].x)*(p[2].y-p[0].y)-int64_t(p[1].y-p[0].y)*(p[2].x-p[0].x)>0) {
            if(count<Capacity){faces[count]=face;faces[count].order=count;++count;}else overflowed=true;
        }
    }
    GAME_CASE_ARM void box(int x0,int y0,int z0,int x1,int y1,int z1, bool lid,
             const uint16_t *front,const uint16_t *back,int shade = 32,uint16_t solid=rgb(5,5,6)) {
        // Six faces share eight corners. Preserve fractional projection exactly,
        // but do its three long divisions only once per corner, not per face.
        Point projected[8];int depths[8];
        for(int i=0;i<8;++i) {
            const auto w=transform({i==1||i==2||i==5||i==6?x1:x0,
                i==2||i==3||i==6||i==7?y1:y0,i>=4?z1:z0},lid);
            projected[i]=surfacePoint(w,pose,0,0);
            const int rz=(-w.x*pose.sinYaw+w.z*pose.cosYaw)/4096;
            #if !NAV_SHARED_CAMERA
            (void)rz; depths[i]=-projected[i].depth;
#else
            depths[i]=(w.y*pose.sinTilt+rz*pose.cosTilt)/4096;
#endif
        }
        constexpr unsigned char corners[6][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},
            {1,5,6,2},{4,5,1,0},{3,2,6,7}};
        for(int f=0;f<6;++f) {
            Face face{};face.texture=f==0?front:f==1?back:nullptr;
            face.shade=f<2?shade:24;face.solid=solid;face.tw=face.th=128;
            for(int i=0;i<4;++i) {
                const int index=corners[f][i];face.p[i]=projected[index];
                face.p[i].u=(i==1||i==2?127:0)<<16;face.p[i].v=(i>=2?127:0)<<16;
                face.depth+=depths[index];
            }
            addFace(face);
        }
    }
    void casePanel(bool lid,const uint16_t *outside,const uint16_t *inside,const uint16_t *spine) {
        const int skin=lid?-7:7,shoulder=lid?-5:5,floor=lid?-3:3;
        auto surface=[&](const Vertex (&v)[4],bool reverse,const uint16_t *art,int shade,uint16_t color) {
            if(reverse)quad({v[1],v[0],v[3],v[2]},lid,art,shade,color);
            else quad(v,lid,art,shade,color);
        };
        // Artwork sits inside a small moulded bevel, rather than stretching
        // onto a sharp box edge. The same halves are used open and closed.
        surface({{-62,-55,skin},{62,-55,skin},{62,55,skin},{-62,55,skin}},!lid,outside,32,rgb(5,5,6));
        const int corners[4][2]={{-1,-1},{1,-1},{1,1},{-1,1}};
        for(int i=0;i<4;++i) {
            const auto &a=corners[i],&b=corners[(i+1)%4];
            surface({{a[0]*64,a[1]*57,shoulder},{b[0]*64,b[1]*57,shoulder},
                {b[0]*62,b[1]*55,skin},{a[0]*62,a[1]*55,skin}},!lid,nullptr,32,rgb(i<2?8:4,i<2?8:4,i<2?9:5));
            if(inside)surface({{a[0]*64,a[1]*57,0},{b[0]*64,b[1]*57,0},
                {b[0]*62,b[1]*54,shoulder},{a[0]*62,a[1]*54,shoulder}},lid,nullptr,32,rgb(i<2?8:3,i<2?8:3,i<2?9:4));
        }
        if(inside) {
            // The tray stops short of the outer wall. The exposed channel is
            // deeper than the tray, with a narrow raised divider and latch ribs.
            surface({{-62,-54,shoulder},{62,-54,shoulder},{62,54,shoulder},{-62,54,shoulder}},lid,nullptr,32,rgb(2,2,3));
            surface({{-59,-52,floor},{50,-52,floor},{50,52,floor},{-59,52,floor}},lid,lid?nullptr:inside,32,rgb(5,5,6));
            auto rib=[&](int x0,int y0,int x1,int y1,int lip,uint16_t color) {
                box(x0,y0,std::min(shoulder,lip),x1,y1,std::max(shoulder,lip),lid,nullptr,nullptr,32,color);
            };
            rib(50,-54,52,54,0,rgb(9,9,10));
            rib(-61,-54,-59,54,0,rgb(7,7,8));
            for(int y:{-54,52})rib(-59,y,50,y+2,0,rgb(6,6,7));
            for(int y:{-41,34}) {
                rib(57,y,62,y+7,lid?1:-1,rgb(7,7,8));
                rib(59,y+1,61,y+5,lid?2:-2,rgb(12,12,13));
            }
        }
        const int z0=std::min(0,shoulder),z1=std::max(0,shoulder);
        const int uv[4][2]={{lid?7:0,0},{lid?15:7,0},{lid?15:7,127},{lid?7:0,127}};
        quad({{-64,-57,z1},{-64,-57,z0},{-64,57,z0},{-64,57,z1}},lid,spine,26,rgb(4,4,5),16,128,uv);
        quad({{64,-57,z0},{64,-57,z1},{64,57,z1},{64,57,z0}},lid,nullptr,32,rgb(4,4,5));
        quad({{-64,-57,z1},{64,-57,z1},{64,-57,z0},{-64,-57,z0}},lid,nullptr,32,rgb(8,8,9));
        quad({{-64,57,z0},{64,57,z0},{64,57,z1},{-64,57,z1}},lid,nullptr,32,rgb(3,3,4));
    }
    void caseHinge() {
        const int cx=-64-hingeGap(),w=1+hingeGap();
        box(cx-w,-55,2,cx+w,55,5,false,nullptr,nullptr,32,rgb(3,3,4));
        for(int x:{cx-w,cx+w-1})box(x,-54,-1,x+1,54,3,false,nullptr,nullptr,32,rgb(8,8,9));
        for(int y:{-53,49})box(cx-w,y,0,cx+w,y+4,4,false,nullptr,nullptr,32,rgb(6,6,7));
    }
    void mouldedRim(const int (*outer)[2],const int (*inner)[2],int n,int top) {
        for(int i=0;i<n-1;++i) {
            const auto &a=outer[i],&b=outer[i+1],&c=inner[i+1],&d=inner[i];
            // The broad foot tapers into the ridge. Split surfaces make its
            // highlight, bevel and dark retaining wall follow the silhouette.
            const Vertex ra{a[0]+(d[0]-a[0])/3,a[1]+(d[1]-a[1])/3,top};
            const Vertex rb{b[0]+(c[0]-b[0])/3,b[1]+(c[1]-b[1])/3,top};
            quad({ra,{d[0],d[1],top},{c[0],c[1],top},rb},false,nullptr,32,rgb(9,9,10));
            const int lit=(b[1]>a[1]||b[0]<a[0])?6:3;
            quad({{a[0],a[1],3},{b[0],b[1],3},rb,ra},false,nullptr,32,rgb(lit,lit,lit+1));
            quad({{c[0],c[1],2},{d[0],d[1],2},{d[0],d[1],top},{c[0],c[1],top}},false,nullptr,32,rgb(2,2,3));
        }
        const int last=n-1;
        quad({{outer[0][0],outer[0][1],3},{outer[0][0],outer[0][1],top},
            {inner[0][0],inner[0][1],top},{inner[0][0],inner[0][1],2}},false,nullptr,32,rgb(11,11,12));
        quad({{inner[last][0],inner[last][1],2},{inner[last][0],inner[last][1],top},
            {outer[last][0],outer[last][1],top},{outer[last][0],outer[last][1],3}},false,nullptr,32,rgb(6,6,7));
    }
    void manualClip(int y) {
        // A thin bowed strap leaves the side rail, dips over the paper and
        // curls back up at its rounded tip. Both faces have actual thickness.
        const int x[]={59,56,52,47,42,40},z[]={0,4,6,4,4,6};
        for(int i=0;i<5;++i) {
            const int a=x[i],b=x[i+1],za=z[i],zb=z[i+1];
            const int inset=i==4?2:0,ya=y,yb=y+inset,ea=y+11,eb=y+11-inset;
            const int c=i==0?6:i==1?10:i==2?7:i==3?5:9;
            quad({{a,ya,za},{b,yb,zb},{b,eb,zb},{a,ea,za}},true,nullptr,32,rgb(c,c,c+1));
            quad({{a,ea,za-1},{b,eb,zb-1},{b,yb,zb-1},{a,ya,za-1}},true,nullptr,32,rgb(3,3,4));
            quad({{a,ya,za-1},{b,yb,zb-1},{b,yb,zb},{a,ya,za}},true,nullptr,32,rgb(11,11,12));
            quad({{a,ea,za},{b,eb,zb},{b,eb,zb-1},{a,ea,za-1}},true,nullptr,32,rgb(3,3,4));
        }
        quad({{40,y+2,5},{40,y+9,5},{40,y+9,6},{40,y+2,6}},true,nullptr,32,rgb(10,10,11));
    }
    void trayHardware(bool clips = true) {
        const int gbaOuter[][2]={{-31,-43},{-31,-12},{-30,-10},{-28,-9},{28,-9},{30,-10},{31,-12},{31,-43}};
        const int gbaInner[][2]={{-28,-43},{-28,-13},{-27,-12},{-26,-12},{26,-12},{27,-12},{28,-13},{28,-43}};
        mouldedRim(gbaOuter,gbaInner,8,-5);
        for(int x:{-30,26}) {
            box(x,-41,-6,x+4,-30,-3,false,nullptr,nullptr,32,rgb(8,8,9));
            quad({{x,-40,-6},{x+2,-40,-6},{x+2,-31,-6},{x,-31,-6}},false,nullptr,32,rgb(12,12,13));
        }
        cradle();
        if(clips)for(int y:{-39,28})manualClip(y);
    }
    void cradle() {
        // The DS card is seated in the lower half, with a finger release to
        // its right. The cradle remains when the card is taken out.
        box(-20,2,1,20,45,3,false,nullptr,nullptr,32,rgb(2,2,3));
        const int dsOuter[][2]={{23,16},{23,3},{20,0},{-20,0},{-23,3},{-23,44},{-20,48},{20,48},{23,44},{23,35}};
        const int dsInner[][2]={{18,16},{18,6},{16,4},{-16,4},{-18,6},{-18,41},{-16,43},{16,43},{18,41},{18,35}};
        mouldedRim(dsOuter,dsInner,10,-6);
        for(int y:{7,38}) {
            box(-19,y,-6,-16,y+5,-2,false,nullptr,nullptr,32,rgb(7,7,8));
            box(16,y,-6,19,y+5,-2,false,nullptr,nullptr,32,rgb(7,7,8));
        }
        // Rounded release well is open to the card at its right edge.
        const int release[][2]={{18,17},{31,17},{34,20},{34,32},{31,35},{18,35}};
        for(int i=0;i<5;++i)quad({{18,26,1},{release[i][0],release[i][1],1},
            {release[i+1][0],release[i+1][1],1},{release[i+1][0],release[i+1][1],1}},false,nullptr,32,rgb(3,3,4));
        // Incised arrow: three narrow strokes, not a filled bright triangle.
        quad({{24,26,0},{30,20,0},{30,21,0},{25,26,0}},false,nullptr,32,rgb(7,7,8));
        quad({{25,26,0},{30,31,0},{30,32,0},{24,26,0}},false,nullptr,32,rgb(7,7,8));
        quad({{30,20,0},{31,20,0},{31,32,0},{30,32,0}},false,nullptr,32,rgb(6,6,7));
    }
    void booklet(const uint16_t *front,const uint16_t *back,bool lid=false) {
        static const auto edge=[] {
            std::array<uint16_t,64*8> p{};
            for(int y=0;y<8;++y)for(int x=0;x<64;++x) {
                const int c=(y==2||y==5)?17:25;p[y*64+x]=rgb(c,c,c-1);
            }
            return p;
        }();
        const int xs[]={-52,-48,-32,32,48,52};
        const int frontZ[]={-1,-3,-2,-2,-2,-3},backZ[]={1,0,1,1,2,1};
        const int lift=lid?1:0;
        for(int i=0;i<5;++i) {
            const int a=xs[i],b=xs[i+1],ia=lid?5-i:i,ib=lid?4-i:i+1;
            const int za=frontZ[ia]+lift,zb=frontZ[ib]+lift,ba=backZ[ia]+lift,bb=backZ[ib]+lift;
            const int u0=(a+52)*127/104,u1=(b+52)*127/104;
            const int frontUV[4][2]={{u0,0},{u1,0},{u1,127},{u0,127}};
            const int backUV[4][2]={{127-u1,0},{127-u0,0},{127-u0,127},{127-u1,127}};
            quad({{a,-51,za},{b,-51,zb},{b,51,zb},{a,51,za}},lid,front,31,rgb(23,23,22),128,128,frontUV);
            quad({{b,-51,bb},{a,-51,ba},{a,51,ba},{b,51,bb}},lid,back,31,rgb(23,23,22),128,128,backUV);
            quad({{a,-51,ba},{b,-51,bb},{b,-51,zb},{a,-51,za}},lid,edge.data(),30,rgb(23,23,22),64,8);
            quad({{a,51,za},{b,51,zb},{b,51,bb},{a,51,ba}},lid,edge.data(),32,rgb(23,23,22),64,8);
        }
        const int a=lid?5:0,b=lid?0:5;
        quad({{-52,-51,backZ[a]+lift},{-52,-51,frontZ[a]+lift},{-52,51,frontZ[a]+lift},{-52,51,backZ[a]+lift}},lid,edge.data(),27,rgb(20,20,19),64,8);
        quad({{52,-51,frontZ[b]+lift},{52,-51,backZ[b]+lift},{52,51,backZ[b]+lift},{52,51,frontZ[b]+lift}},lid,edge.data(),32,rgb(24,24,23),64,8);
    }
    void cartridge(const uint16_t *label,bool fallback,int z0=-3,int z1=3) {
        // Reference-shaped shell: rounded silhouette, broad recessed sticker,
        // moulded insertion arrow and a single rear contact bank. All surfaces
        // partition the shell, so there are no intersecting decorative solids.
        constexpr uint16_t shell=0xA0E7; // rgb(7,7,8)
        corners.clear();onePiece=true;
        // The shell's lower left is rounded, at the real card's radius: 3 of its
        // 34 units (GameTDB scans: 30 px on a 334 px shell), where the other
        // three corners are 1. The sticker, not the shell, carries the diagonal
        // cut. (-17,12) stays a vertex so the latch wall and the rear pieces
        // keep their seams. These vertices also shape the back and side walls.
        const int outline[10][2]={{-16,-18},{16,-18},{17,-17},{17,17},{16,18},
            {-14,18},{-16,17},{-17,15},{-17,12},{-17,-17}};
        const int sticker[10][2]={{-13,-16},{13,-16},{14,-15},{14,12},{13,13},
            {-12,13},{-13,12},{-14,11},{-14,10},{-14,-15}};
        for(int i=0;i<10;++i) {
            const int n=(i+1)%10;const auto &a=outline[i],&b=outline[n],&c=sticker[n],&d=sticker[i];
            if(fallback) {
            quad({{a[0],a[1],z0},{b[0],b[1],z0},{c[0],c[1],z0},{d[0],d[1],z0}},false,
                 i==4?insertionArrow():nullptr,32,shell,i==4?64:128,i==4?8:128);
            // The clipped sticker corners share UV coordinates with the body
            // of the label; no stretching each corner into a separate image.
            const int uv[4][2]={{63,66},{(d[0]+14)*127/28,(d[1]+16)*127/29},
                {(c[0]+14)*127/28,(c[1]+16)*127/29},{(c[0]+14)*127/28,(c[1]+16)*127/29}};
            quad({{0,-1,z0},{d[0],d[1],z0},{c[0],c[1],z0},{c[0],c[1],z0}},false,label,32,shell,128,128,uv);
            } else {
                // Authentic assets contain the entire front, including its
                // plastic rim. Map that face once onto the same physical shell.
                const int uv[4][2]={{63,63},{(a[0]+17)*127/34,(a[1]+18)*127/36},
                    {(b[0]+17)*127/34,(b[1]+18)*127/36},{(b[0]+17)*127/34,(b[1]+18)*127/36}};
                quad({{0,0,z0},{a[0],a[1],z0},{b[0],b[1],z0},{b[0],b[1],z0}},false,label,32,shell,128,128,uv);
            }
            if(i!=8)quad({{a[0],a[1],z1},{b[0],b[1],z1},{b[0],b[1],z0},{a[0],a[1],z0}},false,nullptr,24,shell);
            else {
                // Right when viewed from the back is left in front-face
                // coordinates. The front lip stays intact around the latch.
                quad({{-17,12,z0},{-17,12,z0+1},{-17,-17,z0+1},{-17,-17,z0}},false,nullptr,24,shell);
                quad({{-17,3,z0+1},{-17,3,z1},{-17,-17,z1},{-17,-17,z0+1}},false,nullptr,24,shell);
                quad({{-17,12,z0+1},{-17,12,z1},{-17,6,z1},{-17,6,z0+1}},false,nullptr,24,shell);
                quad({{-16,6,z0+1},{-16,6,z1},{-16,3,z1},{-16,3,z0+1}},false,nullptr,20,shell);
                quad({{-17,3,z0+1},{-16,3,z0+1},{-16,3,z1},{-17,3,z1}},false,nullptr,24,shell);
                quad({{-17,6,z1},{-16,6,z1},{-16,6,z0+1},{-17,6,z0+1}},false,nullptr,24,shell);
                // The notch's floor: the back of the front lip. Without it an
                // oblique rear view saw through the notch (a clear pixel).
                quad({{-17,6,z0+1},{-16,6,z0+1},{-16,3,z0+1},{-17,3,z0+1}},false,nullptr,24,shell);
            }
        }
        auto rear=[&](const Vertex (&v)[4],const uint16_t *art=nullptr,int tw=128,int th=128) {
            quad({v[3],v[2],v[1],v[0]},false,art,32,shell,tw,th);
        };
        rear({{-16,-18,z1},{16,-18,z1},{17,-17,z1},{-17,-17,z1}});
        quad({{17,-17,z1},{-17,-17,z1},{-17,3,z1},{17,3,z1}},false,rearMould(),32,shell,128,96);
        rear({{-16,3,z1},{17,3,z1},{17,6,z1},{-16,6,z1}});
        rear({{-17,6,z1},{-14,6,z1},{-14,12,z1},{-17,12,z1}});
        // The rounded corner: a quad and two triangles that meet their
        // neighbours vertex to vertex at (-14,17). rear() reverses the order,
        // so a triangle's repeated vertex leads: trailing, it would zero the
        // face test and the face would be culled.
        rear({{-17,12,z1},{-14,12,z1},{-14,17,z1},{-16,17,z1}});
        rear({{-17,12,z1},{-17,12,z1},{-16,17,z1},{-17,15,z1}});
        rear({{-16,17,z1},{-16,17,z1},{-14,17,z1},{-14,18,z1}});
        rear({{14,6,z1},{17,6,z1},{17,17,z1},{14,17,z1}});
        // The bottom strip's lower edge runs exactly as far as the bottom wall's
        // (16,18)..(-14,18), so the two share both ends and no crack opens
        // between them as the card turns; the lower right is a triangle.
        rear({{14,17,z1},{14,17,z1},{17,17,z1},{16,18,z1}});
        rear({{-14,17,z1},{14,17,z1},{16,18,z1},{-14,18,z1}});
        // Reverse only horizontally on the rear face: its green PCB header
        // remains above the seventeen gold fingers as the cartridge turns.
        quad({{14,6,z1},{-14,6,z1},{-14,17,z1},{14,17,z1}},false,contactStrip(),32,shell,68,16);
        onePiece=false;
    }
    // The finished picture's edges, each once (stageEdges.h): the outline first, then those between two faces, then the
    // moulded ring of a picture (triangle()'s first texels), which is an edge of its own one texel in.
    const uint16_t *sleeveFront=nullptr;   // the front cover, for the streak's side (stageBands.h)
    GAME_CASE_ARM void smoothEdges(uint16_t *pixels,uint8_t *alpha,const uint16_t *depthBuffer) { StageEdges::Walk walk(pixels,alpha,depthBuffer); edges(walk,depthBuffer!=nullptr); }
    // Every edge of the scene, in the order they are to be laid down, to `walk`.
    template <class W> GAME_CASE_ARM void edges(W &walk,bool deep) {
        using namespace StageEdges;
        constexpr uint16_t Alone=0xFFFF, Second=0xFFFE;
        static uint16_t met[Capacity*4];   // the other face's edge there, or alone, or: the other one draws it
        auto &table=Meeting::table(); const int bits=Meeting::bits(count); const unsigned last=(1u<<bits)-1; memset(table.slot,0xFF,(last+1)*sizeof(table.slot[0])); memset(met,0xFF,size_t(count)*8);
        for(int i=0;i<count;++i) for(int e=0;e<4;++e) {
            const Point &a=faces[i].p[e],&b=faces[i].p[(e+1)&3];
            if(a.x==b.x && a.y==b.y)continue;
            for(unsigned h=Meeting::hash(a,b,bits);;h=(h+1)&last) {
                const int id=table.slot[h];
                if(id==0xFFFF){table.slot[h]=uint16_t(i*4+e);break;}
                const Point &c=faces[id>>2].p[id&3],&d=faces[id>>2].p[((id&3)+1)&3];
                if(met[id]==Alone && c.x==b.x && c.y==b.y && d.x==a.x && d.y==a.y){met[id]=uint16_t(i*4+e);met[i*4+e]=Second;break;}
            }
        }
        // A face's own colour along one of its edges.
        // The ring stands on a picture's first texels only: the raster's inner range runs to its very last (triangle()).
        const auto moulded=[](const Face &f,int e) {
            const Point &a=f.p[e],&b=f.p[(e+1)&3];
            return (a.u==0 && b.u==0)||(a.v==0 && b.v==0);
        };
        const auto colour=[&](const Face &f,int e)->int {
            if(!f.texture)return light(f.solid,f.shade,0);
            return moulded(f,e)?light(rgb(4,4,5),f.shade,0):Picture;
        };
        static Plane planes[Capacity];   // only with a depth buffer: the closed case has nothing in front of itself
        for(int pass=0;pass<2;++pass) for(int i=0;i<count;++i) {
            const Face &f=faces[i]; const Plane *plane=nullptr;
            if(deep) {
                if(pass==0 && !planeOf(f.p[0],f.p[1],f.p[2],planes[i]) && !planeOf(f.p[0],f.p[2],f.p[3],planes[i]))planes[i].high=0;
                if(!planes[i].high)continue;
                plane=&planes[i];
            }
            for(int e=0;e<4;++e) {
                const int other=met[i*4+e];
                if(other==Second || (other==Alone)!=(pass==0))continue;
                const Point &a=f.p[e],&b=f.p[(e+1)&3];
                if(pass==0) { walk.add(a,b,colour(f,e),Outline,plane); continue; }
                const Face &g=faces[other>>2];
                const int own=colour(f,e),next=colour(g,other&3);
                if(own==Picture || next==Picture ? own!=next || f.texture!=g.texture : !alike(own,next))walk.add(a,b,own,next,plane);
            }
            if(pass==1 && f.texture) for(int e=0;e<4;++e) {
                if(!moulded(f,e))continue;
                // The line one texel in from this edge: each end moved toward the corner beyond it, in perspective.
                const Point &a=f.p[e],&b=f.p[(e+1)&3],&c=f.p[(e+2)&3],&d=f.p[(e+3)&3];
                const auto toward=[](const Point &from,const Point &to) {
                    const int texels=std::max(std::abs(to.u-from.u),std::abs(to.v-from.v))>>16;
                    Point r=from; if(texels<2)return r;
                    const Divisor by(int64_t(to.depth)+int64_t(from.depth)*(texels-1));
                    r.x=from.x+int(by(int64_t(to.x-from.x)*to.depth)); r.y=from.y+int(by(int64_t(to.y-from.y)*to.depth));
                    return r;
                };
                walk.add(toward(a,d),toward(b,c),Picture,light(rgb(4,4,5),f.shade,0),plane);
            }
        }
    }
    // Returns the rectangle of the arena it can have written: its faces'
    // bounds, the same the depth buffer is cleared over (empty for no faces).
    // `convex`: no face of this scene can stand in front of another (the closed case), so none asks the depth buffer:
    // clearing it, reading it and writing it was a third of the closed case's time, nearly all of it waiting for memory.
#ifdef STAGE_EDGES_SWITCH
    static inline bool narrowOn=true; static inline int NarrowFrom=680;
#else
    static constexpr bool narrowOn=GAME_CASE_NARROW; static constexpr int NarrowFrom=680;   // Q8: a copy takes over above 2.7 texels a pixel
#endif
    StageGround::Rect draw(uint16_t *pixels,uint8_t *alpha,bool convex=false) {
        // A large tilted tray cannot be sorted by its centre against a small
        // raised clip: that erased the far wall of the upper cradle. Resolve
        // occlusion per pixel in one fixed shared arena, outside the DS stack.
        uint16_t *const depthBuffer=reinterpret_cast<uint16_t *>(drawingRoom());   // read and written in pairs (drawSpan)
        if(!depthBuffer) return {};
        GC_REGION(depthBuffer, sizeof(uint16_t)*Pixels, 0x021ad33cu, "depth");
        // triangle() only ever reads the depth of a pixel it is about to
        // cover, so only the scanlines and columns the scene's own triangles
        // can reach have to start at zero. Clearing the whole 58 KB buffer
        // when the case occupies about a third of it was the single largest
        // block of main-RAM write traffic in the frame.
        int clearLeft=Width, clearRight=0, clearTop=Height, clearBottom=0;
        for(int i=0;i<count;++i) for(const auto &q:faces[i].p) {
            const int px=q.x>>8, py=q.y>>8;
            clearLeft=std::min(clearLeft,px); clearRight=std::max(clearRight,px);
            clearTop=std::min(clearTop,py); clearBottom=std::max(clearBottom,py);
        }
        // One pixel of slack on every side: spans sample at pixel centres, so
        // a face can cover the pixel just past the integer part of its bound.
        clearLeft=std::max(0,clearLeft-1); clearRight=std::min(Width-1,clearRight+1);
        clearTop=std::max(0,clearTop-1); clearBottom=std::min(Height-1,clearBottom+1);
        if(!convex) for(int y=clearTop;y<=clearBottom;++y)
            memset(depthBuffer+y*Width+clearLeft,0,size_t(clearRight-clearLeft+1)*2);
        GC_COST(MemsetBytes, count&&!convex?(clearBottom-clearTop+1)*(clearRight-clearLeft+1)*2:0);
        // Faces at the same depth keep the order they were built in. std::sort
        // alone left their order to whatever else the scene held, so a coplanar
        // pixel of the case could flip the moment a piece left or entered the
        // tray - a flicker by the hinge on every landing and pick-up.
        // The order is deeper first, then build order - the pair differs for
        // every face, so it is the one order that comparison defines. Sorted
        // as one 64-bit key per face that carries the face's index, not as
        // the faces themselves: those are over a hundred bytes each, and the
        // sort copied them about in memory many times over when the open case
        // has a couple of hundred (lane/renderer-speed). The faces stay in the
        // order they were built.
        // (Static, like the depth buffer: the DTCM stack is small.)
        static_assert(Capacity<=256,"a face's index and build order take 8 bits each in its key");
        static uint64_t keys[Capacity];
        for(int i=0;i<count;++i)
            keys[i]=(uint64_t(int64_t(INT32_MAX)-faces[i].depth)<<16)|(uint64_t(unsigned(faces[i].order)&255)<<8)|unsigned(i);
        std::sort(keys,keys+count);
        for (int k=0;k<count;++k) {
            const auto &f=faces[keys[k]&255];
            // A cover seen at an angle reads the copy that is narrow enough for it.
            int narrow=0; const uint16_t *texture=f.texture;
            if(f.tw==128&&narrowOn) if(const uint16_t *copy=narrowFor(texture)) {
                const int wide=(std::abs(f.p[1].x-f.p[0].x)+std::abs(f.p[2].x-f.p[3].x))/2;   // Q8 pixels for 128 texels
                while(narrow<NarrowLevels&&(wide*NarrowFrom>>8)<(128*256>>narrow))++narrow;
                if(narrow)texture=copy;
            }
            triangle(f.p[0],f.p[1],f.p[2],texture,f.tw,f.th,f.shade,0,pixels,alpha,f.solid,convex?nullptr:depthBuffer,narrow);
            triangle(f.p[0],f.p[2],f.p[3],texture,f.tw,f.th,f.shade,0,pixels,alpha,f.solid,convex?nullptr:depthBuffer,narrow);
        }
        if (StageEdges::on && !moving) smoothEdges(pixels,alpha,convex?nullptr:depthBuffer);
        StageGround::Rect written;
        if(count) { written.x0=clearLeft; written.y0=clearTop; written.x1=clearRight+1; written.y1=clearBottom+1; }
        return written;
    }
};
// Soft halo plus an unbroken bright edge: selection does not depend on a
// flashing low point. Clip every sample, including during extraction and zoom.
// `presence` (Q12) fades the whole halo; at 4096 it is drawn exactly as before.
// `edges`, when given, receives each edge's rectangle: every pixel it can write.
struct HaloTap { int8_t dx, dy; uint8_t dist; };
inline constexpr HaloTap HaloTaps[13]={{0,-2,2},{-1,-1,2},{0,-1,1},{1,-1,2},{-2,0,2},{-1,0,1},{0,0,0},{1,0,1},{2,0,2},{-1,1,2},{0,1,1},{1,1,2},{0,2,2}};
struct HaloInk { int amount; uint32_t keep, add; uint16_t colour; };
GAME_CASE_ARM inline void halo(const Point (&p)[4], int strength, uint16_t *pixels, uint8_t *alpha, int presence = 4096,
                               StageGround::Rect *edges = nullptr) {
    // Each distance's strength and colour, worked out once for the whole halo
    // instead of for every pixel of every sample.
    HaloInk ink[3];
    for (int d=0;d<3;++d) {
        const int amount=(d==0?29:d==1?strength/2:strength/5)*presence/4096;
        const uint16_t c=rgb(31,d==0?25:12,28);
        ink[d].amount=amount; ink[d].colour=c; ink[d].keep=uint32_t(32-amount);
        ink[d].add=((c|uint32_t(c)<<16)&0x03E07C1Fu)*uint32_t(amount);
    }
    for (int e=0;e<4;++e) {
        const auto a=p[e], b=p[(e+1)%4];
        if (edges) {   // the samples run from a to b, each (x/256, y/256) and 2 px round it
#ifdef GAME_CASE_MUTANT_HALO_TIGHT
            constexpr int reach=1;   // a deliberate mutant: the halo's outer pixels left out of what it reports
#else
            constexpr int reach=2;
#endif
            edges[e].x0=std::min(a.x/256,b.x/256)-reach; edges[e].x1=std::max(a.x/256,b.x/256)+reach+1;
            edges[e].y0=std::min(a.y/256,b.y/256)-reach; edges[e].y1=std::max(a.y/256,b.y/256)+reach+1;
        }
        const int steps=std::max(std::abs(b.x-a.x),std::abs(b.y-a.y))/256+1;
        const int dx=b.x-a.x,dy=b.y-a.y;
        const int stepX=dx/steps,stepY=dy/steps;
        const int remainderX=std::abs(dx%steps),remainderY=std::abs(dy%steps);
        const int signX=dx<0?-1:1,signY=dy<0?-1:1;
        int alongX=a.x,alongY=a.y,errorX=0,errorY=0;
        for (int i=0;i<=steps;++i) {
            // Signed quotient/remainder stepping reproduces trunc(delta*i/n),
            // including reverse edges; retain every repeated sample and blend.
            const int x=alongX/256,y=alongY/256;
            // The 5 x 5 square round the sample, walked row by row as it always
            // was, keeping the 13 pixels within two steps (HaloTaps); the
            // pixels of a sample near the arena's edge are clipped one by one.
            const bool inside=x>=2 && x<Width-2 && y>=2 && y<Height-2;
            for (const HaloTap &t : HaloTaps) {
                const int px=x+t.dx,py=y+t.dy;
                if(!inside && (px<0||px>=Width||py<0||py>=Height))continue;
                const HaloInk &k=ink[t.dist];
                if(!k.amount)continue;
                const int at=py*Width+px;
                if(alpha[at]) {
                    // (old*(32-amount) + c*amount)/32 per channel, the three
                    // at once: keep + amount = 32, so no lane passes 10 bits.
                    constexpr uint32_t lanes=0x03E07C1F;
                    const uint32_t old=pixels[at], mixed=(((old|old<<16)&lanes)*k.keep+k.add)>>5&lanes;
                    pixels[at]=uint16_t(0x8000|mixed|mixed>>16);
                } else {pixels[at]=k.colour; alpha[at]=uint8_t(k.amount);}
            }
            if(i==steps)break;
            alongX+=stepX;alongY+=stepY;
            errorX+=remainderX;errorY+=remainderY;
            if(errorX>=steps){alongX+=signX;errorX-=steps;}
            if(errorY>=steps){alongY+=signY;errorY-=steps;}
        }
    }
}
}
