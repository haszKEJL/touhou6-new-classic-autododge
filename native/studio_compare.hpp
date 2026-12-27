#pragma once
#include "studio_training.hpp"
#include <map>
#include <bit>

// The archived planner uses its own helpers. The scoring harness and input
// frames are shared; neither planner sees output or positions from the other.
namespace legacy260 {
#include "legacy260/autoplay.hpp"
}
namespace compare_engines {
inline uint32_t archived(legacy260::AutoPilot& bot,const capture::Frame& f,Vec p) {
    auto x=blackbox_player::toState(f);
    legacy260::State s;
    s.scene=x.scene;s.simulationFrame=x.simulationFrame;s.playerState=x.playerState;
    s.spell=x.spell;s.spellState=x.spellState;s.spellKey=x.spellKey;s.active=x.active;
    s.dialogue=x.dialogue;s.bombs=x.bombs;s.power=x.power;s.difficulty=x.difficulty;
    s.player={p.x,p.y};s.radius=x.radius;s.fast=x.fast;s.slow=x.slow;s.speed=x.speed;
    for(auto& b:x.bullets) s.bullets.push_back({{b.p.x,b.p.y},{b.v.x,b.v.y},b.radius,b.age,b.state,b.exFlags});
    for(auto& e:x.enemies) s.enemies.push_back({{e.p.x,e.p.y},{e.v.x,e.v.y},{e.size.x,e.size.y},
                                                e.life,e.boss,e.damageable,e.collidable,e.itemDrop});
    for(auto& l:x.lasers) s.lasers.push_back({{l.origin.x,l.origin.y},{l.drift.x,l.drift.y},
        l.angle,l.turn,l.start,l.end,l.maxLength,l.speed,l.width,l.phase,l.timer,l.startTime,l.duration,l.slot});
    double now=double(f.frame)/60.;
    auto m=bot.decide(s,legacy260::obstacles(s.bullets,s.enemies),now,true,false,false,true,false,true);
    return deck::buttons({m.direction.x,m.direction.y},m.focus,bot.entry.canFire(s,now,true));
}
struct Stats {
    int passed=0,safe=0,shots=0;
    float margin=10000;
};
struct Result {
    Stats older,current;
    int pairs=0,frames=0;
};
inline Result compare(const training::Sample& frames,std::stop_token token={},std::atomic_int* progress=nullptr) {
    Result out;
    auto playable=[](const capture::Frame& f) {
        return f.scene==2 && !f.dialogue && (f.playerState==0 || f.playerState==3);
    };
    for(size_t begin=0;begin<frames.size();) {
        if(token.stop_requested()) return {};
        if(!playable(frames[begin])) {++begin;continue;}
        size_t end=begin+1;
        while(end<frames.size() && playable(frames[end]) && frames[end].frame==frames[end-1].frame+1) ++end;
        if(end-begin>=2) {
            ++out.pairs;out.frames+=int(end-begin);
            legacy260::AutoPilot oldBot;
            AutoPilot newBot;
            Vec a=frames[begin].player,b=a;
            bool okA=true,okB=true;
            for(size_t i=begin;i<end && (okA||okB);++i) {
                if(token.stop_requested()) return {};
                const auto& f=frames[i];
                auto step=[&](Stats& scores,Vec& pos,uint32_t mask) {
                    auto to=deck::advance(pos,mask,(mask&replay::kFocus)?f.slow:f.fast);
                    float d=deck::swept(f,pos,to);
                    scores.margin=std::min(scores.margin,d);
                    if(d<=0) return false;
                    ++scores.safe;scores.shots+=bool(mask&replay::kShot);pos=to;
                    return true;
                };
                if(okA) okA=step(out.older,a,archived(oldBot,f,a));
                navigation::Decision move;
                if(okB) okB=step(out.current,b,deck::botKeys(newBot,f,b,move));
                if(progress) *progress=int(i+1);
            }
            out.older.passed+=okA;out.current.passed+=okB;
        }
        begin=end;
    }
    if(progress) *progress=int(frames.size());
    return out;
}
struct Job {
    std::atomic_int done{0};
    std::atomic_bool live{false};
    int total=0;
    std::string source,error;
    Result result;
    std::jthread worker;
    void cancel(){if(worker.joinable())worker.request_stop();}
    void start(std::shared_ptr<const capture::Recording> rec) {
        if(live || !rec || rec->empty()) return;
        if(worker.joinable()) worker.join();
        result={};source=rec->fileName;error.clear();done=0;total=int(rec->frames.size());live=true;
        try {
            worker=std::jthread([this,rec](std::stop_token token) {
                try {
                    auto r=compare(rec->frames,token,&done);
                    if(token.stop_requested()) error="Przerwano porównanie.";
                    else if(!r.pairs) error="Brak ciągłych fragmentów walki.";
                    else result=r;
                } catch(const std::exception& e){error=e.what();}
                live=false;
            });
        } catch(...) {live=false;throw;}
    }
};
}
