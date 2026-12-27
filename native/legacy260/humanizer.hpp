// Frozen Scarlet Assist 2.6.0 engine for local replay comparison.
#pragma once
#include "behavior.hpp"

// Keep time in simulation frames. Repeated polls must not shorten a key press.
struct Humanizer {
    Objective objective=Objective::Manual;
    Direction last{};
    bool focus=false;
    uint32_t now=0, moved=0, focused=0;

    void begin(uint32_t frame,Objective next) {
        if(next!=objective || frame<now || frame-now>8) {
            *this={};
            objective=next;
            moved=focused=frame;
        }
        now=frame;
    }
    void remember(Direction d,bool slow) {
        if(last!=d) moved=now;
        if(focus!=slow) focused=now;
        last=d; focus=slow;
    }
    // Applied only to comparable, fully checked paths. A short focused tap,
    // a longer dash, and a pause have different natural release points.
    float penalty(Direction d,bool slow,Vec p,Vec goal,bool preferSlow) const {
        const bool idle=d==Direction{};
        const bool nearGoal=std::hypot(goal.x-p.x,goal.y-p.y)<14;
        const bool linedUp=nearGoal && last==Direction{} && (objective==Objective::Attack || objective==Objective::Wait);
        const unsigned hold=last==Direction{} ? 3u:focus ? 4u:6u;
        float score=0;
        if(d!=last) {
            score+=now-moved<hold ? .85f:.2f;
            if(d.x*last.x<0 || d.y*last.y<0) score+=.65f;
        }
        if(slow!=focus) score+=now-focused<12 ? 1.f:.35f;
        if(slow!=preferSlow) score+=.15f;
        if(linedUp && !idle) score+=.8f;
        if(nearGoal && !slow && preferSlow) score+=.45f;
        if(d.x && d.y && std::abs(goal.y-p.y)<8) score+=.2f;
        return score;
    }
};
