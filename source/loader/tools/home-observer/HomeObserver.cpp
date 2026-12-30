// Opt-in host observer. No emulated writes, clocks, breakpoints or state changes.
#include "HomeObserver.h"
#include "ARM.h"
#include "NDS.h"
#include "GPU.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>
#include <fcntl.h>
#include <unistd.h>

namespace melonDS {
bool HomeObserverEnabled = std::getenv("MELONDS_HOME_OBSERVER") != nullptr;
namespace {
[[noreturn]] void fail(const char* reason) {
    std::fprintf(stderr,"HOME OBSERVER FAIL: %s\n",reason); std::fflush(stderr); std::exit(2);
}
FILE* exclusive(const std::string& path) {
    int fd=open(path.c_str(),O_WRONLY|O_CREAT|O_EXCL,0600);
    if(fd<0) fail("output exists or cannot be created");
    FILE* f=fdopen(fd,"wb"); if(!f) fail("fdopen"); return f;
}
struct Point { unsigned width,opcode; int reg; unsigned mask,value,start; std::string name; };
struct State {
    std::unordered_map<unsigned,Point> points[2];
    unsigned lo[2]={~0u,~0u},hi[2]={0,0};
    FILE *events=nullptr,*pixels=nullptr;
    unsigned limit=0,frames=0,eventCount=0;
    bool armed=false,previous=false;
    NDS* owner=nullptr;
    uint64_t previousCycles=0; unsigned previousFrame=0;
    std::vector<uint32_t> previousPixels=std::vector<uint32_t>(256*192*2);
    std::vector<std::pair<unsigned,std::string>> words;
    State() {
        std::ifstream in(std::getenv("MELONDS_HOME_OBSERVER"));
        if(!in)fail("missing config");
        std::string line,out; unsigned starts=0;
        while(std::getline(in,line)) {
            if(line.empty()||line[0]=='#')continue;
            std::istringstream row(line);std::string kind;row>>kind;
            if(kind=="output"){std::getline(row,out);out.erase(0,out.find_first_not_of(" \t"));}
            else if(kind=="frames")row>>limit;
            else if(kind=="word"){
                unsigned address;std::string name;row>>std::hex>>address>>name;
                if(!row||address<0x02000000u||address>=0x03000000u||(address&3)||words.size()>=16||name.empty()||name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=std::string::npos)fail("invalid RAM word");
                words.emplace_back(address,name);
            }
            else if(kind=="point"){
                unsigned cpu,pc;Point p;
                row>>cpu>>std::hex>>pc>>std::dec>>p.width>>std::hex>>p.opcode>>std::dec>>p.reg>>std::hex>>p.mask>>p.value>>std::dec>>p.start>>p.name;
                if(!row||cpu>1||(p.width!=2&&p.width!=4)||p.reg< -1||p.reg>15||p.start>1||p.name.empty()||p.name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=std::string::npos)fail("invalid point");
                if(!points[cpu].emplace(pc,p).second)fail("duplicate point");
                lo[cpu]=std::min(lo[cpu],pc);hi[cpu]=std::max(hi[cpu],pc);starts+=p.start;
            } else fail("unknown config line");
        }
        if(out.empty()||limit<2||limit>1800||!starts)fail("config requires output, frames2..1800 and trigger");
        events=exclusive(out+".jsonl");pixels=exclusive(out+".rgba");
        std::fprintf(events,"{\"type\":\"header\",\"version\":1,\"width\":256,\"height\":192,\"screens\":2,\"pixel_format\":\"native_u32_framebuffer\",\"frame_limit\":%u}\n",limit);std::fflush(events);
    }
    ~State(){if(events)std::fclose(events);if(pixels)std::fclose(pixels);}
    void frame(const uint32_t* data,uint64_t cycles,unsigned frame,bool pre) {
        if(std::fwrite(data,sizeof(uint32_t),previousPixels.size(),pixels)!=previousPixels.size())fail("frame write");
        std::fprintf(events,"{\"type\":\"frame\",\"index\":%u,\"cycles\":%llu,\"guest_frame\":%u,\"pretrigger\":%s}\n",frames++,static_cast<unsigned long long>(cycles),frame,pre?"true":"false");
    }
};
State& state(){static State s;return s;}
}
void HomeObserveInstruction(const ARM& cpu) {
    State& s=state(); unsigned n=cpu.Num;
    unsigned width=(cpu.CPSR&0x20)?2:4,pc=cpu.R[15]-(width==2?4:8);
    if(pc<s.lo[n]||pc>s.hi[n])return;
    auto it=s.points[n].find(pc);if(it==s.points[n].end())return;
    const Point& p=it->second;
    if(width!=p.width||(cpu.CurInstr&(width==2?0xffffu:~0u))!=p.opcode)fail("point opcode/state mismatch");
    if(p.reg>=0&&(cpu.R[p.reg]&p.mask)!=p.value)return;
    if(!s.armed&&!p.start)return;
    if(s.owner&&s.owner!=&cpu.NDS)fail("multiple emulated instances");s.owner=&cpu.NDS;
    if(!s.armed){s.armed=true;if(!s.previous)fail("no pre-input frame");s.frame(s.previousPixels.data(),s.previousCycles,s.previousFrame,true);}
    if(++s.eventCount>8192)fail("event limit");
    uint64_t cycles=n?cpu.NDS.ARM7Timestamp:(cpu.NDS.ARM9Timestamp>>cpu.NDS.ARM9ClockShift);
    std::fprintf(s.events,"{\"type\":\"point\",\"name\":\"%s\",\"cpu\":%u,\"pc\":%u,\"cycles\":%llu,\"guest_frame\":%u,\"vcount\":%u,\"registers\":[",p.name.c_str(),n,pc,static_cast<unsigned long long>(cycles),cpu.NDS.NumFrames,cpu.NDS.GPU.VCount);
    for(unsigned i=0;i<16;i++)std::fprintf(s.events,"%s%u",i?",":"",cpu.R[i]);
    std::fprintf(s.events,"]}\n");if(std::fflush(s.events))fail("event flush");
}
void HomeObserveFrame(NDS& nds,uint64_t cycles) {
    State& s=state();if(s.owner&&s.owner!=&nds)fail("multiple emulated instances");s.owner=&nds;
    if(nds.GPU.GPU3D.IsRendererAccelerated())fail("requires software renderer");
    for(unsigned screen=0;screen<2;screen++){
        const uint32_t* f=nds.GPU.Framebuffer[nds.GPU.FrontBuffer][screen].get();
        if(!f)fail("CPU framebuffer unavailable");
        std::memcpy(s.previousPixels.data()+screen*256*192,f,256*192*sizeof(uint32_t));
    }
    s.previousCycles=cycles;s.previousFrame=nds.NumFrames;s.previous=true;
    if(!s.armed)return;
    s.frame(s.previousPixels.data(),cycles,nds.NumFrames,false);
    if(!s.words.empty()){
        std::fprintf(s.events,"{\"type\":\"state\",\"frame_index\":%u,\"words\":{",s.frames-1);
        for(unsigned i=0;i<s.words.size();i++){
            uint32_t value;std::memcpy(&value,nds.MainRAM+(s.words[i].first&nds.MainRAMMask),4);
            std::fprintf(s.events,"%s\"%s\":%u",i?",":"",s.words[i].second.c_str(),value);
        }
        std::fprintf(s.events,"}}\n");
    }
    if(std::fflush(s.events))fail("frame metadata flush");
    if(s.frames>=s.limit){
        std::fprintf(s.events,"{\"type\":\"complete\",\"frames\":%u,\"events\":%u}\n",s.frames,s.eventCount);
        if(std::fflush(s.events)||std::fflush(s.pixels))fail("completion flush");
        HomeObserverEnabled=false;
    }
}
}
