#pragma once
#include "planner.hpp"

// Keep only the current hit geometry. No player radius, route padding,
// predicted positions or virtual obstacles belong in these outlines.
namespace hitboxes {
struct Box { Vec min, max; bool contact; };
struct Circle { Vec center; float radius; bool warning; };
struct Beam { Vec a,b,c,d; bool warning; };
struct Frame {
    std::vector<Box> enemies;
    std::vector<Circle> bullets;
    std::vector<Beam> lasers;
    Vec player{};
    float playerRadius=0;
    bool havePlayer=false;

    void clear() { enemies.clear(); bullets.clear(); lasers.clear(); player={}; playerRadius=0; havePlayer=false; }
    void capture(bool showEnemies,bool showSpells,const std::vector<Enemy>& targets,
                 const std::vector<Bullet>& shots,const std::vector<Laser>& beams,
                 bool showPlayer=false,Vec playerPos={},float playerRad=0,float dangerRadius=0) {
        clear();
        if(showPlayer && playerRad>0) { player=playerPos; playerRadius=playerRad; havePlayer=true; }
        if(showEnemies) for(const auto& e:targets) {
            if(e.life<=0 || e.size.x<=0 || e.size.y<=0) continue;
            auto box=[&](float fraction,bool contact) {
                Vec half{e.size.x*fraction,e.size.y*fraction};
                Vec lo=subtract(e.p,half),hi{e.p.x+half.x,e.p.y+half.y};
                if(lo.x<=384 && lo.y<=448 && hi.x>=0 && hi.y>=0)
                    enemies.push_back({lo,hi,contact});
            };
            if(e.damageable) box(.5f,false);  // player shots can land here
            if(e.collidable) box(1.f/3,true); // smaller body contact rectangle
        }
        if(!showSpells) return;
        for(const auto& b:shots) {
            if(dangerRadius>0 && (b.state!=1 || std::hypot(b.p.x-playerPos.x,b.p.y-playerPos.y)>dangerRadius+b.radius)) continue;
            if(b.state<1 || b.state>4 || b.radius<=0 || b.p.x < -b.radius || b.p.x>384+b.radius ||
               b.p.y < -b.radius || b.p.y>448+b.radius) continue;
            bullets.push_back({b.p,b.radius,b.state!=1});
        }
        for(const auto& l:beams) {
            if((l.phase!=0 && l.phase!=1) || l.width<=0) continue;
            auto [a,b]=laserSegment(l,0);
            if(dangerRadius>0 && (l.phase!=1 || pointSegmentDistance(playerPos,a,b)>dangerRadius+l.width*.25f)) continue;
            Vec axis=subtract(b,a);
            float length=std::hypot(axis.x,axis.y);
            if(length<.001f) continue;
            float scale=l.width*.25f/length;
            Vec n{-axis.y*scale,axis.x*scale};
            lasers.push_back({subtract(a,n),subtract(b,n),{b.x+n.x,b.y+n.y},{a.x+n.x,a.y+n.y},l.phase==0});
        }
    }
};
}
