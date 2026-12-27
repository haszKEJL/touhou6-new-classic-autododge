#pragma once
#include "studio_capture.hpp"
namespace live3 {
struct Stats {
    int dodges=0,hits=0,bombs=0,target=0,on=0,eta=-1;
    bool nearMiss=false,bomb=false,dead=false;
    Vec prev{};
    uint32_t tick=0;
    bool valid=false;
    void update(const State& s,bool shot,bool forecast) {
        if(valid && tick==s.simulationFrame && dead==(s.playerState==2)) return;
        bool lost=s.playerState==2;
        if(lost && !dead) {++hits;nearMiss=false;}
        if(s.bombActive && !bomb) {++bombs;nearMiss=false;}
        dead=lost;bomb=s.bombActive;
        if(!lost && !s.dialogue) {
            for(auto& e:s.enemies) if(e.life>0 && e.boss && e.damageable) {
                ++target;
                if(shot && e.p.y<s.player.y && std::abs(e.p.x-s.player.x)<=std::max(18.f,e.size.x*.55f)) ++on;
                break;
            }
        }
        eta=-1;
        if(forecast && !lost && !bomb && !s.dialogue) {
            navigation::Forecast field(s.bullets,s.lasers);
            field.addContactBoxes(s.enemies);
            Vec p=s.player,v{};
            if(valid && s.simulationFrame>tick && s.simulationFrame-tick<=4) {
                float dt=float(s.simulationFrame-tick);
                v={(p.x-prev.x)/dt,(p.y-prev.y)/dt};
                if(std::hypot(v.x,v.y)>s.fast+.2f) v={};
            }
            for(int t=0;t<navigation::probeFrames;++t) {
                Vec q{std::clamp(p.x+v.x,8.f,376.f),std::clamp(p.y+v.y,16.f,432.f)};
                float gap=field.clearance(p,q,t,s.radius);
                if(!t) {
                    if(gap<6) nearMiss=true;
                    else if(nearMiss && gap>12) {++dodges;nearMiss=false;}
                }
                if(gap<=0) {eta=t+1;break;}
                p=q;
            }
        }
        valid=true;tick=s.simulationFrame;prev=s.player;
    }
};
struct Restart {
    int losses=0,phase=0;
    ULONGLONG since=0;
    unsigned step(bool armed,bool death,bool paused,int limit,ULONGLONG now) {
        if(!armed) {*this={};return 0;}
        if(!phase && death && !paused && ++losses>=limit) {phase=1;since=now;}
        if(!phase) return 0;
        auto age=now-since;
        if(age>2200) {*this={};return 0;}
        if(phase==1 && paused) {phase=2;since=now;return 0;}
        if(phase==1) return age<90?8:0;
        if(!paused) {*this={};return 0;}
        return age>=350 && age<450?16:0;
    }
};
struct Session {
    capture::Writer w;
    Stats stats;
    Restart restart;
    int stage=0,card=-2,profile=0;
    bool failed=false;
    uint32_t last=0;
    std::wstring key;
    void close() {
        if(w.out.is_open()) w.finish();
        w.count=0;
    }
    void record(const std::filesystem::path& dir,const State& s,int st,bool enabled,int phase) {
        try {
            if(!enabled || st!=stage || s.simulationFrame<last || s.spell!=card || w.count>=100000 || (w.out.is_open() && w.out.tellp()>440*1024*1024)) close();
            if(enabled && st>=1 && st<=7 && (!w.out.is_open() || last!=s.simulationFrame)) {
                if(!w.out.is_open()) {
                    std::filesystem::create_directories(dir);
                    if(std::filesystem::space(dir).available<500000000) throw std::runtime_error("disk");
                    w.open(dir,st);
                    auto name=w.file.parent_path()/(w.file.stem().wstring()+L"_card"+std::to_wstring(s.spell)+L".srec");
                    w.out.close();std::filesystem::rename(w.file,name);w.file=name;
                    w.out.open(name,std::ios::binary|std::ios::app);
                }
                w.append(s,phase);
            }
            last=s.simulationFrame;stage=st;card=s.spell;
        } catch(...) {failed=true;w.out.close();w.out.clear();}
    }
};
}
