#pragma once
// X2b: all positions are physical DSi pixels; centre is stored doubled so
// even-height boxes share an exact axis without rounding a half pixel.
namespace StatusLayout {
constexpr int Centre2=19, Margin=4, GroupGap=4, ClockGap=4;
inline int clockGap(int space){return space>ClockGap?space:ClockGap;}
struct Box { int left=0,top=0,width=0,height=0; };
inline int even(int h){return h+(h&1);}
inline int top(int height){return (Centre2-(height-1))/2;}
struct Grid {
    Box name{0,2,0,10},date{0,2,32,8},time{0,2,30,8},battery{0,0,17,11};
    int nameX=4,nameY=3,dateX=165,timeX=201,clockY=4,batteryX=235,batteryY=4,itemX=235;
    int dateTimeGap=ClockGap;
    bool ready=false;
    // `item`: pixels something of its own needs between the clock and the battery (navHookBarWidth), usually none.
    void place(int item=0){
        nameY=top(even(name.height))-name.top;
        clockY=top(even(date.height))-date.top;
        batteryX=256-Margin-battery.width;
        batteryY=top(even(battery.height));
        itemX=item?batteryX-GroupGap-item:batteryX;
        timeX=itemX-GroupGap-time.width;
        dateX=timeX-dateTimeGap-date.width;
        nameX=Margin-name.left;
        ready=true;
    }
    // Add a row inside the bottom housing, before its lower padding/border.
    // Every source pixel survives unchanged: no resampling of the shell,
    // charge bolt or level bars. Odd-height housing gains one interior row.
    int batterySourceY(int y)const{return battery.top+y-((battery.height&1)&&y>=battery.height-1?1:0);}
};
}
