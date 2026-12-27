#pragma once
#include "autoplay.hpp"
namespace assist34 {
struct Map {
    static constexpr int cols=16,rows=19;
    std::array<unsigned char,cols*rows> cells{};
    float risk=0;
    unsigned long long stamp=0;
    void sample(const State& s,bool zones,unsigned long long now) {
        stamp=now;risk=0;cells.fill(0);
        // Keep this separate from path scoring. Check the player's stationary
        // clearance every frame and mark cells with a conservative tile radius.
        navigation::Forecast field(s.bullets,s.lasers);
        field.addContactBoxes(s.enemies);
        for(int t=0;t<12;t++) {
            float room=field.clearance(s.player,s.player,t,s.radius,true);
            risk=std::max(risk,std::clamp((20.f-room)/20.f,0.f,1.f)*(1.f-.044f*t));
        }
        if(!zones) return;
        for(int y=0;y<rows;y++) for(int x=0;x<cols;x++){
            Vec p{x*24.f+12,std::min(440.f,y*24.f+12)};
            bool ok=true;
            for(int t=0;t<8 && ok;t++) ok=field.clearance(p,p,t,s.radius+12,true)>0;
            cells[y*cols+x]=ok;
        }
    }
};
// Menu input is a single rising edge, never a repeated confirm on a timer.
struct Prompt {
    int kind=0,phase=0,age=0,index=0;
    bool operator==(const Prompt&) const=default;
};
struct Menu {
    int kind=0,phase=0;
    bool sent=false;
    unsigned long long since=0;
    unsigned step(Prompt p,unsigned long long now) {
        if(!p.kind || p.kind!=kind || p.phase!=phase) {
            kind=p.kind;phase=p.phase;sent=false;since=now;
        }
        if(!kind || sent || now-since<140 || p.age<6) return 0;
        // Spell practice list: return, save replay, retry. Continue defaults
        // to No (2). Move once, then require the Yes state before confirming.
        if(kind==1 && (phase!=1 || p.index!=2)) return 0;
        if(kind==2 && phase==2) {
            if(p.age<31) return 0;
            sent=true;return 4;
        }
        if(phase!=1) return 0;
        sent=true;return 2;
    }
};
}
