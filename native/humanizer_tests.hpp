#pragma once
#include "navigation.hpp"

template<class Require> void humanizerTests(Require require) {
    Humanizer style;
    style.begin(100,Objective::Attack);
    style.remember({1,0},true);
    style.begin(100,Objective::Attack);
    require(style.moved==100 && style.focus,"Repeated polls preserve Humanizer timing");
    style.begin(2,Objective::Attack);
    require(style.last==Direction{} && !style.focus,"Frame rewind resets Humanizer");
    Vec start{192,365};
    navigation::Forecast empty({},{});
    auto track=[&](bool enabled) {
        Vec p=start;
        Humanizer h;
        int changes=0,focusChanges=0;
        float error=0;
        for(unsigned f=0;f<180;++f) {
            Vec goal{192.f+80.f*std::sin(.03f*f),365};
            auto d=toward(p,goal,4,14);
            h.begin(f,Objective::Attack);
            auto move=navigation::choose(p,4,2,1.25f,empty,goal,d,!d.x,false,h.last,.22f,{},false,enabled ? &h:nullptr);
            changes+=move.direction!=h.last;
            focusChanges+=move.focus!=h.focus;
            h.remember(move.direction,move.focus);
            Vec v=velocity(move.direction,move.focus ? 2:4);
            p={p.x+v.x,p.y+v.y};
            error+=std::abs(p.x-goal.x);
        }
        require(error/180<12,"Keep tracking the moving firing lane");
        return std::pair{changes,focusChanges};
    };
    auto baseline=track(false),smooth=track(true);
    require(smooth.first<baseline.first && smooth.second<baseline.second,
            "Humanizer makes fewer turns and focus changes while tracking");
    style.remember({1,0},false);
    navigation::Forecast incoming({{{200,365},{-3,0},3}},{});
    auto escape=navigation::choose(start,4,2,1.25f,incoming,{300,365},{1,0},false,false,
                                   style.last,.22f,{},true,&style);
    require(escape.safeFrames==navigation::horizon && escape.direction!=style.last,
            "A new threat interrupts a fresh key press immediately");
    auto v=velocity(escape.direction,escape.focus ? 2:4);
    require(escape.path.count==navigation::horizon+1 && escape.path.points[1].x==start.x+v.x && escape.path.points[1].y==start.y+v.y,
            "Humanizer preview matches the selected movement");
    auto forced=navigation::choose(start,4,2,1.25f,empty,{300,365},{1,0},false,true,{},.22f,{},false,&style);
    require(forced.focus,"Humanizer respects physical focus");
    navigation::Forecast blocked({{start,{},5}},{});
    auto fallback=navigation::choose(start,4,2,1.25f,blocked,start,{},false,false);
    auto assisted=navigation::choose(start,4,2,1.25f,blocked,start,{},false,false,{},.22f,{},false,&style);
    require(assisted.safeFrames==0 && assisted.direction==fallback.direction && assisted.focus==fallback.focus,
            "No style changes during emergency recovery");
}
