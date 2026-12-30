#include "manualPageRaster.h"
#include <cassert>
#include <vector>
#include <string>

static void put32(unsigned char *p,unsigned n){for(int i=0;i<4;++i)p[i]=n>>(i*8);}
static uint16_t ink(int x,int y){return 0x8000 | ((x&1)?31:0) | ((y%32)<<5);}
// A colour filter's table: grey, and a little greener, so no colour stays what it was.
static const uint16_t *grey(){
    static std::vector<uint16_t> t;if(t.empty())for(int c=0;c<32768;++c){const int l=((c&31)*5+(c>>5&31)*9+(c>>10&31)*2)/16;t.push_back(uint16_t(l|std::min(31,l+1)<<5|l<<10));}
    return t.data();
}
static void fixture(ManualTiles &t,std::vector<uint8_t> &loan,int w,int h,bool cached,uint16_t *const *lent=nullptr,int count=0){
    unsigned char header[32]{};memcpy(header,"TWMT",4);header[4]=1;memcpy(header+8,"TEST",4);
    header[12]=w;header[13]=w>>8;header[14]=h;header[15]=h>>8;
    unsigned pos=32;std::vector<uint16_t> pixels;
    for(int l=0;l<4;++l){
        put32(header+16+l*4,pos);
        int mw=ManualTiles::dimension(w,l),mh=ManualTiles::dimension(h,l);
        for(int ty=0;ty<(mh+63)/64;++ty)for(int tx=0;tx<(mw+63)/64;++tx)
            for(int y=0;y<64;++y)for(int x=0;x<64;++x)pixels.push_back(ink(tx*64+x,ty*64+y));
        pos=32+pixels.size()*2;
    }
    FILE *f=tmpfile();assert(f);assert(fwrite(header,1,32,f)==32);
    assert(fwrite(pixels.data(),2,pixels.size(),f)==pixels.size());fflush(f);
    loan.resize(pos-32);assert(t.open(f,header,"TEST",0,cached?nullptr:loan.data(),cached?0:loan.size(),lent,count));
}
static void load(ManualTiles&t,const GameCover::View&v){t.prepare(v);while(t.step()){}assert(!t.error&&t.complete());}
// Home lends the tiles one by one, 40 or as few as LeastSlots: no view needs more than there are, at one scale panning
// never changes the mip, and with all 40 the picture is the block's.
static void lentTiles(int w,int h){
    std::unique_ptr<uint16_t[]> own[ManualTiles::Slots];uint16_t *tile[ManualTiles::Slots];for(int i=0;i<ManualTiles::Slots;++i)own[i].reset(new uint16_t[ManualTiles::TilePixels]),tile[i]=own[i].get();
    std::vector<uint16_t> out(256*192),other(out.size());std::vector<uint8_t> a,b;ManualTiles full;fixture(full,a,w,h,false);
    for(int count:{int(ManualTiles::LeastSlots),27,int(ManualTiles::Slots)}){
        ManualTiles few;fixture(few,b,w,h,true,tile,count);GameCover::View v;v.reset(w,h);v.fit();const int fit=v.fitScale();
        for(int scale=fit;scale<=std::max(768,fit);scale+=scale<200?7:37){
            int level=-1;
            for(int step=0;step<=24;++step){
                v.scale=scale;v.x=v.width*256*step/24;v.y=v.height*256*((step*7)%25)/24;v.clamp();
                load(few,v);assert(few.needed<=count);if(level<0)level=few.level;assert(few.level==level&&"panning changed the mip");
                full.prepare(v);assert(few.level<=std::min(3,full.level+1)&&(count<ManualTiles::Slots||few.level==full.level));
                if(count==ManualTiles::Slots&&step%8==0){load(full,v);ManualPageRaster::paint(full,v,out.data());ManualPageRaster::paint(few,v,other.data());assert(out==other);}
            }
            if(scale==fit){full.prepare(v);assert(few.level==full.level&&"a whole page is as sharp with the fewest tiles");}
        }
    }
}
// With a filter every dot of the page is its filtered one, from the block and from single tiles; what lies beside the page is not the filter's.
static void filteredPage(){
    std::vector<uint16_t> plain(256*192),out(plain.size());std::vector<uint8_t> a,b;
    for(bool cached:{false,true}){
        ManualTiles t,f;f.filter=grey();fixture(t,a,256,512,cached);fixture(f,b,256,512,cached);
        GameCover::View v;v.reset(256,512);v.scale=256;v.y=130*256;v.clamp();load(t,v);load(f,v);ManualPageRaster::paint(t,v,plain.data());ManualPageRaster::paint(f,v,out.data());
        for(size_t i=0;i<out.size();++i)assert(out[i]==(plain[i]==0x8c63?0x8c63:uint16_t(grey()[plain[i]&0x7fff]|0x8000))&&"the page goes through the colour filter once");
    }
}
int main(int argc,char**argv){
    std::vector<uint16_t> out(256*192),other(out.size());
    if(argc==3){
        FILE*f=fopen(argv[1],"rb");assert(f);unsigned char h[32];assert(fread(h,1,32,f)==32);
        std::vector<uint8_t> loan(ManualTiles::MaxPageBytes);ManualTiles t;
        assert(t.open(f,h,reinterpret_cast<char*>(h+8),h[5],loan.data(),loan.size()));
        GameCover::View v;v.reset(t.width,t.height);v.fit();load(t,v);ManualPageRaster::paint(t,v,out.data());
        FILE*p=fopen(argv[2],"wb");assert(p);fprintf(p,"P6\n256 192\n255\n");
        for(auto c:out){unsigned char rgb[3]={static_cast<unsigned char>((c&31)*255/31),static_cast<unsigned char>(((c>>5)&31)*255/31),static_cast<unsigned char>(((c>>10)&31)*255/31)};fwrite(rgb,1,3,p);}fclose(p);
        printf("PASS page %s: %dx%d scale %d/256 crop [0,0,%d,%d] mip %d\n",argv[1],t.width,t.height,v.scale,t.width,t.height,t.paintLevel());return 0;
    }
    for(auto size: {std::pair<int,int>{256,192},{919,1024},{1024,683},{1024,1024},{257,513},{3,1024},{1024,1}})lentTiles(size.first,size.second);
    filteredPage();
    unsigned views=0;
    std::vector<uint16_t> scene(256*192);for(int i=0;i<256*192;++i)scene[i]=uint16_t(0x8000|i*40503u>>3);
    for(auto size: {std::pair<int,int>{256,192},{255,191},{256,256},{919,1024},{879,1024},{1024,683},{257,513},{3,1024},{1024,1}}){
        std::vector<uint8_t>a,b;ManualTiles full,cache;
        fixture(full,a,size.first,size.second,false);fixture(cache,b,size.first,size.second,true);
        GameCover::View v;v.reset(size.first,size.second);v.fit();
        // Fit contains all four source edges. User zoom is intentionally still allowed.
        assert(v.x-v.halfWidth()<=0&&v.y-v.halfHeight()<=0);
        assert(v.x+v.halfWidth()>=v.width*256&&v.y+v.halfHeight()>=v.height*256);
        for(int scale: {v.fitScale(),192,256,384,512,768})for(int edge: {-1,0,1}){
            v.scale=scale;v.x=edge<0?0:edge>0?v.width*256:v.width*128;v.y=edge<0?0:edge>0?v.height*256:v.height*128;v.clamp();
            load(full,v);load(cache,v);ManualPageRaster::paint(full,v,out.data());ManualPageRaster::paint(cache,v,other.data());
            assert(out==other);assert(cache.needed<=ManualTiles::Slots);++views;
            // Before a background: the page is the same, and beside it stands the background in the shade, pixel for pixel as two at a time leave it.
            ManualPageRaster::paint(full,v,other.data(),scene.data(),11);
            const auto lanes=ManualLeaf::lanes();
            for(int i=0;i<256*192;i+=2){
                const uint32_t two=ManualLeaf::dimTwo(scene[i]|uint32_t(scene[i+1])<<16,11,lanes);
                for(int k=0;k<2;++k)assert(other[i+k]==(out[i+k]==0x8c63?uint16_t(two>>16*k):out[i+k])&&"the page before its background");
            }
            const auto bounds=ManualPageRaster::bounds(v);
            for(int y=0;y<192;++y)for(int x=0;x<256;++x)
                if(out[y*256+x]!=0x8c63)assert(x>=bounds.left&&x<bounds.right&&y>=bounds.top&&y<bounds.bottom);
            if(size.first==256&&size.second==192&&v.scale==256){for(int y=0;y<192;++y)for(int x=0;x<256;++x)assert(out[y*256+x]==ink(x,y));}
            if(v.scale%256==0){
                const int zoom=v.scale/256;
                for(int y=0;y<192;++y)for(int x=0;x<256;++x){
                    const int sx=v.rasterLeft()/256+x/zoom,sy=v.rasterTop()/256+y/zoom;
                    const uint16_t expected=sx<0||sy<0||sx>=v.width||sy>=v.height?0x8c63:ink(sx,sy);
                    assert(out[y*256+x]==expected&&"integer zoom must preserve source pixels, including odd pages");
                }
            }
            if(size.first==256&&size.second==256&&v.scale==192){
                bool mixed=false;for(auto p:out)if((p&31)!=0&&(p&31)!=31&&(p&31)!=3)mixed=true;
                assert(mixed&&"fractional fit must retain ink between nearest samples");
            }
        }
    }
    // All supported dimension pairs: Q8 fit cannot crop, including odd pages.
    for(int w=1;w<=1024;++w)for(int h=1;h<=1024;++h){
        GameCover::View v;v.reset(w,h);v.fit();assert(v.x-v.halfWidth()<=0&&v.x+v.halfWidth()>=w*256);assert(v.y-v.halfHeight()<=0&&v.y+v.halfHeight()>=h*256);
    }
    puts("PASS manual_page_test: whole-page fit at every supported size, native pixel identity, fractional ink retention, full/cache equality");
    printf("PASS %u rendered pan/zoom/cache views\n",views);
}
