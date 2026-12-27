// Frozen Scarlet Assist 2.6.0 engine for local replay comparison.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>
#include <utility>

struct Vec { float x{}, y{}; };
struct Bullet {
    Vec p, v;
    float radius;
    int age=-1;
    uint16_t state=1, exFlags=0;
    float speed=0, curSpeed=0, angle=0, angVel=0, speedAcc=0;
    Vec accel{};
    float exAngle=0;
    int exDuration=0, exInterval=0, exCounter=0, exLimit=0;
    bool hasPhysics() const { return state!=1 || (exFlags & 0x0df1u)!=0; }
};
struct Item { Vec p, v; int type; bool homing=false; };
struct Enemy { Vec p, v, size; int life; bool boss, damageable, collidable; int itemDrop=-1; };
inline bool redPower(int type) { return type == 0 || type == 2 || type == 4; }
struct Direction { int x{}, y{}; bool operator==(const Direction&) const = default; };
#include "laser.hpp"
inline Vec velocity(Direction d, float speed) {
    float length = std::hypot(float(d.x), float(d.y));
    return length ? Vec{d.x*speed/length, d.y*speed/length} : Vec{};
}
// Advance a single bullet one simulation tick using th06nc ex_flags mechanics.
inline Bullet stepBullet(Bullet b, Vec playerPos) {
    if(b.state!=1) {
        float div=b.state==2 ? 2.f : b.state==3 ? 2.5f : 3.f;
        b.p={b.p.x+b.v.x/div, b.p.y+b.v.y/div};
        if(b.age>=0 && ++b.age>=3) {
            b.state=1;
            b.age=0;
        }
        return b;
    }
    int age=std::max(0,b.age);
    if(b.exFlags & 0x0001u) {
        if(age<=16) {
            float base=b.curSpeed>0.f ? b.curSpeed:b.speed;
            float spd=base+5.f-float(age)*5.f*0.0625f;
            b.v={std::cos(b.angle)*spd,std::sin(b.angle)*spd};
        } else {
            b.exFlags&=~uint16_t(0x0001u);
        }
    } else if(b.exFlags & 0x0010u) {
        if(age<b.exDuration) {
            b.v.x+=b.accel.x;
            b.v.y+=b.accel.y;
            b.angle=std::atan2(b.v.y,b.v.x);
        } else {
            b.exFlags&=~uint16_t(0x0010u);
        }
    } else if(b.exFlags & 0x0020u) {
        if(age<b.exDuration) {
            b.angle=std::remainder(b.angle+b.angVel,6.283185307f);
            b.curSpeed+=b.speedAcc;
            b.v={std::cos(b.angle)*b.curSpeed,std::sin(b.angle)*b.curSpeed};
        } else {
            b.exFlags&=~uint16_t(0x0020u);
        }
    }
    if(b.exFlags & (0x0040u|0x0100u|0x0080u)) {
        if(b.exInterval>0) {
            int nextStep=(b.exCounter+1)*b.exInterval;
            if(age>=nextStep) {
                // The last scheduled turn still uses the original mode.
                if(b.exFlags & 0x0040u) b.angle=std::remainder(b.angle+b.exAngle,6.283185307f);
                else if(b.exFlags & 0x0100u) b.angle=b.exAngle;
                else b.angle=std::atan2(playerPos.y-b.p.y,playerPos.x-b.p.x)+b.exAngle;
                if(++b.exCounter>=b.exLimit) b.exFlags&=~uint16_t(0x01c0u);
                b.curSpeed=b.speed;
                b.v={std::cos(b.angle)*b.curSpeed,std::sin(b.angle)*b.curSpeed};
            } else {
                float frac=float(age-b.exCounter*b.exInterval)/float(b.exInterval);
                float spd=b.curSpeed-b.curSpeed*frac;
                b.v={std::cos(b.angle)*spd,std::sin(b.angle)*spd};
            }
        } else {
            b.exFlags&=~uint16_t(0x0040u|0x0100u|0x0080u);
        }
    } else if(b.exFlags & (0x0400u|0x0800u)) {
        bool bounced=false;
        if((b.p.x<0 && b.v.x<0) || (b.p.x>=384 && b.v.x>0)) {
            b.angle=std::remainder(3.141592654f-b.angle,6.283185307f);
            b.v.x=-b.v.x;
            bounced=true;
        }
        // Verified in th06nc.exe: 0x0400 bounces off all 4 walls (including bottom),
        // while 0x0800 bounces off left/right/top only.
        if((b.p.y<0 && b.v.y<0) || ((b.exFlags & 0x0400u) && b.p.y>=448 && b.v.y>0)) {
            b.angle=-b.angle;
            b.v.y=-b.v.y;
            bounced=true;
        }
        if(bounced) {
            b.curSpeed=b.speed;
            b.v={std::cos(b.angle)*b.curSpeed,std::sin(b.angle)*b.curSpeed};
            if(++b.exCounter>=b.exLimit) b.exFlags&=~uint16_t(0x0400u|0x0800u);
        }
    }
    b.p={b.p.x+b.v.x,b.p.y+b.v.y};
    if(b.age>=0) ++b.age;
    return b;
}
// Velocities use native game units: pixels per simulation frame.
inline float clearance(Vec p, Vec v, float playerRadius, const std::vector<Bullet>& bullets,const std::vector<Laser>& lasers={}) {
    constexpr int horizon = 12;
    if ((v.x<0 && p.x+v.x<8) || (v.x>0 && p.x+v.x>376) ||
        (v.y<0 && p.y+v.y<16) || (v.y>0 && p.y+v.y>432))
        return -10000;
    float result = 10000;
    for (const auto& b : bullets) {
        Vec a=p;
        if(!b.hasPhysics()) {
            for(int frame=0;frame<horizon;++frame) {
                Vec next{std::clamp(a.x+v.x,8.f,376.f),std::clamp(a.y+v.y,16.f,432.f)};
                Vec r{b.p.x+b.v.x*frame-a.x,b.p.y+b.v.y*frame-a.y};
                Vec u{b.v.x-(next.x-a.x),b.v.y-(next.y-a.y)};
                float q=u.x*u.x+u.y*u.y;
                float t=q>0 ? std::clamp(-(r.x*u.x+r.y*u.y)/q,0.f,1.f) : 0;
                result=std::min(result,std::hypot(r.x+u.x*t,r.y+u.y*t)-b.radius-playerRadius-2.f);
                a=next;
            }
        } else {
            Bullet cur=b;
            if(cur.state!=1 && cur.age<0) cur.age=0;
            for(int frame=0;frame<horizon;++frame) {
                Vec next{std::clamp(a.x+v.x,8.f,376.f),std::clamp(a.y+v.y,16.f,432.f)};
                Bullet stepped=stepBullet(cur,a);
                if(cur.state==1 || frame>=2) {
                    Vec bv{stepped.p.x-cur.p.x,stepped.p.y-cur.p.y};
                    Vec r{cur.p.x-a.x,cur.p.y-a.y};
                    Vec u{bv.x-(next.x-a.x),bv.y-(next.y-a.y)};
                    float q=u.x*u.x+u.y*u.y;
                    float t=q>0 ? std::clamp(-(r.x*u.x+r.y*u.y)/q,0.f,1.f) : 0;
                    result=std::min(result,std::hypot(r.x+u.x*t,r.y+u.y*t)-b.radius-playerRadius-2.f);
                }
                cur=stepped;
                a=next;
            }
        }
    }
    Vec at=p;
    for(int frame=0;frame<horizon && !lasers.empty();++frame) {
        Vec next{std::clamp(at.x+v.x,8.f,376.f),std::clamp(at.y+v.y,16.f,432.f)};
        result=std::min(result,laserClearance(at,next,playerRadius+2.f,lasers,float(frame)));
        at=next;
    }
    return result;
}
inline Direction plan(Vec p, float speed, float radius, const std::vector<Bullet>& bullets, Direction user,const std::vector<Laser>& lasers={}) {
    const float baseline = clearance(p, velocity(user, speed), radius, bullets,lasers);
    if (baseline > 4) return user;
    Direction best = user;
    float score = baseline;
    // Keep the user's movement on ties; stationary is a valid dodge.
    for (int x=-1; x<=1; ++x) for (int y=-1; y<=1; ++y) {
        Direction d{x,y};
        float candidate = clearance(p, velocity(d, speed), radius, bullets,lasers);
        if (candidate > score + .25f) { score = candidate; best = d; }
    }
    return best;
}
