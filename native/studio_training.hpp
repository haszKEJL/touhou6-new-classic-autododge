#pragma once
#include "studio_player.hpp"

namespace training {
struct Setting {float pad,weight;};
struct Result {
    Setting config{};
    int runs=0,passed=0,frames=0;
    double clearance=0;
    float average() const {return runs ? float(clearance/runs):0;}
};
struct Attempt {bool passed=false;int frames=0;float clearance=40;};
using Sample=std::vector<capture::Frame>;
// A reproducible moving boss and rings of rotating fire, not an emulation of a particular card.
inline capture::Frame wave(int seed,int t) {
    capture::Frame f;
    f.scene=2;f.fast=4;f.slow=2;f.radius=1.25f;f.power=128;f.difficulty=3;
    f.frame=t+1; f.player={float(80+seed*37%224),360};
    auto boss=[&](int i){return Vec{192+120*std::sin(seed*.91f+i*.014f),105+26*std::cos(i*.023f)};};
    auto at=boss(t);
    f.enemies.push_back({at,subtract(boss(t+1),at),{46,46},3000,true,true,true});
    for(int age=(t+160)%24;age<156;age+=24) {
        Vec start=boss(t-age);
        for(int i=0;i<32;++i) {
            float angle=i*.19634954f+(t-age)*.014f+seed*.37f;
            float speed=2.65f+.22f*(seed%5);
            Vec v{std::cos(angle)*speed,std::sin(angle)*speed};
            Vec p{start.x+age*v.x,start.y+age*v.y};
            if(p.x>-12 && p.y>-12 && p.x<396 && p.y<460) f.bullets.push_back({p,v,3.8f,age,1,0});
        }
    }
    return f;
}
class Batch {
    std::mutex guard;
    std::vector<Result> results;
    std::string error;
    std::vector<std::jthread> workers;
    std::atomic_int next{0};
    std::vector<Sample> samples;
    int frames=0;
    void run(std::stop_token token) {
        try {
            for(int job=next.fetch_add(1);job<total && !token.stop_requested();job=next.fetch_add(1)) {
                int row=job%int(results.size()),scenario=job/int(results.size());
                Setting cfg=results[row].config;
                const Sample* part=samples.empty()?nullptr:&samples.at(scenario);
                int n=part ? int(part->size()):frames;
                Attempt attempt; Vec p{}; AutoPilot bot;bot.turnWeight=cfg.weight;
                for(int i=0;i<n;++i) {
                    if(token.stop_requested()) return;
                    capture::Frame generated;
                    if(!part) generated=wave(scenario,i);
                    auto& f=part ? (*part)[i]:generated;
                    if(i==0) p=f.player;
                    navigation::Decision move;
                    auto mask=deck::botKeys(bot,f,p,move,cfg.pad);
                    auto to=deck::advance(p,mask,move.focus?f.slow:f.fast);
                    float d=deck::swept(f,p,to);
                    attempt.clearance=std::min(attempt.clearance,d);
                    if(d<=0) break;
                    p=to;++attempt.frames;
                }
                attempt.passed=attempt.frames==n;
                {
                    std::lock_guard lock(guard);
                    auto& r=results.at(row); ++r.runs;r.passed+=attempt.passed;
                    r.frames+=attempt.frames;r.clearance+=attempt.clearance;
                }
                ++done;
            }
        } catch(const std::exception& e){std::lock_guard lock(guard);error=e.what();}
    }
public:
    int total=0,threads=0;
    std::atomic_int done{0},live{0};
    bool tuning=false;
    void cancel(){for(auto& worker:workers)worker.request_stop();}
    void wait(){for(auto& worker:workers)if(worker.joinable())worker.join();}
    ~Batch(){cancel();wait();}
    auto snapshot() {
        std::lock_guard lock(guard); auto rows=results;
        std::stable_sort(rows.begin(),rows.end(),[](auto& a,auto& b){
            if(!a.runs || !b.runs) return a.runs>b.runs;
            if(a.passed*b.runs!=b.passed*a.runs) return a.passed*b.runs>b.passed*a.runs;
            if(a.frames*b.runs!=b.frames*a.runs) return a.frames*b.runs>b.frames*a.runs;
            return a.average()>b.average();
        });
        return rows;
    }
    std::string failure(){std::lock_guard lock(guard);return error;}
    void start(int repeats,int length,std::vector<Sample> input={}) {
        if(live) return;
        wait();workers.clear();next=0;done=0;error.clear();
        samples=std::move(input);tuning=!samples.empty();frames=std::clamp(length,10,600);
        results.clear();
        for(float margin:{0.f,.5f,1.f,1.5f})
            for(float weight:{1.f,.5f,1.5f,2.f}) results.push_back({{margin,weight}});
        total=int(results.size())*(tuning?int(samples.size()):std::clamp(repeats,1,64));
        threads=std::min(total,int(std::clamp(std::thread::hardware_concurrency()/2,1u,8u)));
        for(int i=0;i<threads;++i) {
            ++live;
            try {workers.emplace_back([this](std::stop_token t){run(t);--live;});}
            catch(...){--live;cancel();throw;}
        }
    }
};
inline Sample tail(const capture::Recording& r,int n) {
    if(r.empty()) return {};
    auto end=r.frames.end();
    if(r.frames.back().playerState==2) --end;
    auto first=end;
    while(first!=r.frames.begin() && end-first<n) {
        auto& f=*(first-1);
        if(first!=end && f.frame+1!=first->frame) break;
        if(f.fast<=0 || f.slow<=0 || f.playerState==2 || f.dialogue) break;
        --first;
    }
    return {first,end};
}
} // namespace training
