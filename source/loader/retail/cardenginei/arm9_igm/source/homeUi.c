#include "homeUi.h"
#if !defined(B4DS) && defined(SUSPEND_HOME_EXPERIMENT)
#define RGB(r,g,b) ((uint16_t)((r)|((g)<<5)|((b)<<10)))
static const HomeCarouselAssets *assets;
static unsigned games(void){return assets?assets->count:1;}
void homeUiSetAssets(const HomeCarouselAssets *a) {
    assets=a&&a->magic==HOME_CAROUSEL_MAGIC&&a->version==HOME_CAROUSEL_VERSION
        &&a->count>=1&&a->count<=HOME_CAROUSEL_GAMES&&!a->reserved?a:0;
}
unsigned homeUiItemCount(void){return games()+1;}
bool homeUiIsBrowse(unsigned index){return index==games();}
static void text(volatile uint16_t *map,int x,int y,const char *s,unsigned limit,unsigned pal){
    for(unsigned i=0;i<limit&&s[i];++i){unsigned c=(unsigned char)s[i];map[y*32+x+i]=(c>=32&&c<127?c:'?')+(pal<<12);}
}
static void clear(volatile uint16_t *map){for(unsigned i=0;i<HOME_MAP_WORDS;++i)map[i]=0;}
void homeUiPalette(volatile uint16_t *p){
    static const uint16_t colors[4][6]={
        {0,RGB(8,10,12),RGB(12,15,17),RGB(21,23,24),RGB(28,29,28),RGB(27,23,12)},
        {0,RGB(3,10,12),RGB(5,15,17),RGB(15,24,23),RGB(29,31,28),RGB(29,25,13)},
        {0,RGB(15,7,7),RGB(22,13,11),RGB(26,19,15),RGB(31,29,24),RGB(27,23,12)},
        {0,RGB(7,11,12),RGB(30,30,27),RGB(20,23,22),RGB(29,30,27),RGB(29,30,27)}
    };
    p[0]=RGB(30,30,27);
    for(unsigned bank=0;bank<4;++bank)for(unsigned i=0;i<6;++i)p[(8+bank)*16+i]=colors[bank][i];
}
void homeUiTiles(volatile uint16_t *tiles,const uint8_t *font){
    (void)font;for(unsigned i=0;i<HOME_TILE_COUNT*16;++i)tiles[i]=0;
}
void homeUiFocusTick(volatile uint16_t *p,unsigned age){(void)p;(void)age;}
typedef struct {volatile uint16_t *tiles;uint16_t hash[HOME_TILE_COUNT];unsigned used;bool overflow;} Pool;
static unsigned tile(Pool *p,const uint16_t *bits){
    uint16_t hash=0;unsigned any=0;
    for(unsigned i=0;i<16;++i){hash=(uint16_t)((hash<<1)|(hash>>15));hash^=bits[i];any|=bits[i];}
    if(!any)return 0;
    for(unsigned t=0;t<p->used;++t)if(p->hash[t]==hash){unsigned i=0;while(i<16&&p->tiles[t*16+i]==bits[i])++i;if(i==16)return HOME_TILE_FIRST+t;}
    if(p->used==HOME_TILE_COUNT){p->overflow=true;return 0;}
    unsigned t=p->used++;p->hash[t]=hash;
    for(unsigned i=0;i<16;++i)p->tiles[t*16+i]=bits[i];
    return HOME_TILE_FIRST+t;
}
static int clamp(int x,int lo,int hi){return x<lo?lo:x>hi?hi:x;}
static int floor8(int x){return x>=0?x/8:-((-x+7)/8);}
typedef struct {int x,y,w,h,iconSize,iconX,iconY;unsigned index;bool library;} Object;
static unsigned plastic(const Object *o,int x,int y){
    x-=o->x;y-=o->y;
    if(x<0||y<0||x>=o->w||y>=o->h)return 0;
    if(o->library){
        // A shelf of three game cases, deliberately distinct from a cartridge.
        if(y<10||y>=o->h-8||x<4||x>=o->w-4)return 0;
        if(y>=o->h-12)return 1;
        unsigned column=(unsigned)(x-4)*3/(o->w-8);
        int local=(x-4)*3%(o->w-8);
        if(local<3)return 1;
        if(y<16)return column==1?4:3;
        return (y>o->h-24&&y<o->h-20)?4:2+column%2;
    }
    if((x<4&&y<4-x)||(x>=o->w-4&&y<4-(o->w-1-x)))return 0;
    if(x<2||x>=o->w-2||y<2||y>=o->h-2)return 1;
    if(x==2||y==2)return 4;
    if(x>=o->w-4||y>=o->h-4)return 2;
    if(y>=o->h-12&&y<o->h-4&&x>=7&&x<o->w-7)return ((x-7)%6<4)?5:1;
    if(o->index==0&&y>=6&&y<12&&((x>=o->w-12&&x<o->w-10)||(x>=o->w-8&&x<o->w-6)))return 4;
    return 3;
}
static void objectMap(Pool *pool,volatile uint16_t *map,const Object *o,unsigned pal){
    const int l=clamp(floor8(o->x),0,31),r=clamp(floor8(o->x+o->w-1),0,31);
    for(int ty=o->y/8;ty<=(o->y+o->h-1)/8;++ty)for(int tx=l;tx<=r;++tx){
        // Icon tiles replace this complete tile cell; do not allocate hidden plastic.
        if(assets&&!o->library&&ty>=o->iconY/8&&ty<=(o->iconY+o->iconSize-1)/8
            &&tx>=floor8(o->iconX)&&tx<=floor8(o->iconX+o->iconSize-1))continue;
        uint16_t bits[16];
        for(int y=0;y<8;++y)for(int half=0;half<2;++half){unsigned v=0;for(int k=0;k<4;++k)v|=plastic(o,tx*8+half*4+k,ty*8+y)<<(k*4);bits[y*2+half]=v;}
        map[ty*32+tx]=tile(pool,bits)+(pal<<12);
    }
}
static void iconMap(Pool *pool,volatile uint16_t *map,const Object *o,unsigned pal){
    if(!assets||o->library)return;
    const HomeCarouselGame *g=&assets->games[o->index];
    for(int ty=o->iconY/8;ty<=(o->iconY+o->iconSize-1)/8;++ty)
      for(int tx=clamp(floor8(o->iconX),0,31);tx<=clamp(floor8(o->iconX+o->iconSize-1),0,31);++tx){
        uint16_t bits[16];
        for(int y=0;y<8;++y)for(int half=0;half<2;++half){unsigned v=0;
            for(int k=0;k<4;++k){int x=tx*8+half*4+k-o->iconX,sy=ty*8+y-o->iconY;unsigned c=0;
                if(x>=0&&x<o->iconSize&&sy>=0&&sy<o->iconSize){unsigned sx=x*32/o->iconSize,py=sy*32/o->iconSize;
                    unsigned word=((py/8)*4+sx/8)*16+(py%8)*2+(sx%8)/4;c=(g->icon[word]>>((sx%4)*4))&15;}
                v|=c<<(k*4);
            }bits[y*2+half]=v;
        }
        map[ty*32+tx]=tile(pool,bits)+(pal<<12);
    }
}
static void caption(volatile uint16_t *map,const char *fallback,unsigned selected){
    const char *title=homeUiIsBrowse(selected)?"Browse All":assets?assets->games[selected].title:fallback;
    unsigned len=0;while(len<47&&title[len])++len;
    unsigned first=len>28?28:len,second=first;
    if(len>28){unsigned split=first;while(split&&title[split]!=' ')--split;
        if(split>=len-28){first=split;second=split+1;}}
    text(map,(32-first)/2,19,title,first,11);
    if(second<len)text(map,(32-(len-second))/2,20,title+second,len-second,11);
    text(map,2,22,selected==0?"A Resume":homeUiIsBrowse(selected)?"A Browse":"A Switch",8,11);
    text(map,20,22,"B Resume",8,11);
}
bool homeUiCarouselDraw(volatile uint16_t *map,volatile uint16_t *tiles,volatile uint16_t *palette,const char *title,unsigned selected,int positionQ8){
    if(selected>=homeUiItemCount())selected=0;
    positionQ8=clamp(positionQ8,0,(int)games()*256);
    clear(map);homeUiPalette(palette);text(map,2,1,"Home",4,11);text(map,23,1,"X Tools",7,11);
    Pool pool;pool.tiles=tiles;pool.used=0;pool.overflow=false;
    unsigned visible=0;
    for(unsigned i=0;i<homeUiItemCount();++i){
        int cx=128+((int)i*256-positionQ8)*116/256,dist=cx-128;if(dist<0)dist=-dist;
        int weight=clamp(256-dist*256/116,0,256);
        Object o;o.w=40+24*weight/256;o.h=56+24*weight/256;o.x=cx-o.w/2;o.y=136-o.h;
        o.iconSize=16+16*weight/256;o.iconX=cx-o.iconSize/2;o.iconY=o.y+16;o.index=i;o.library=homeUiIsBrowse(i);
        if(o.x+o.w<=0||o.x>=256)continue;
        objectMap(&pool,map,&o,i==selected?9:8);
        if(!o.library&&assets){unsigned pal=12+visible++;for(unsigned c=0;c<16;++c)palette[pal*16+c]=assets->games[i].palette[c];iconMap(&pool,map,&o,pal);}
    }
    caption(map,title,selected);return !pool.overflow;
}
void homeUiDraw(volatile uint16_t *map,const char *title,unsigned selected){
    // Compatibility caption only; target integration uses homeUiCarouselDraw.
    clear(map);text(map,2,1,"Home",4,11);caption(map,title,selected<homeUiItemCount()?selected:0);
}
uint16_t homeUiInput(HomeInput *s,uint16_t held) {
    if(!s->armed) { if(!held)s->armed=true; s->previous=held; return 0; }
    const uint16_t edge=(uint16_t)(held&~s->previous);s->previous=held;
    const uint16_t dirs=held&(HOME_UP|HOME_DOWN|HOME_LEFT|HOME_RIGHT);
    if(dirs!=s->direction){s->direction=dirs;s->repeat=0;}
    else if(dirs && ++s->repeat>=12){s->repeat=8;return edge|dirs;}
    return edge;
}
void homeUiDialog(volatile uint16_t *map,const char *title,bool close){
    clear(map);text(map,2,1,"Home",4,11);text(map,2,3,title,28,11);
    text(map,4,9,close?"Close this game?":"Can't show your games",24,11);
    text(map,4,12,close?"Unsaved progress":"Your game is paused.",24,11);
    text(map,4,14,close?"will be lost.":"Resume from Home.",24,11);
    text(map,2,22,close?"A Close":"",8,11);text(map,20,22,close?"B Cancel":"B Home",8,11);
}
unsigned homeUiMove(unsigned selected,uint16_t key){
    unsigned count=homeUiItemCount();if(selected>=count)selected=0;
    if((key&HOME_LEFT)&&selected)return selected-1;
    if((key&HOME_RIGHT)&&selected+1<count)return selected+1;
    return selected;
}
#endif
