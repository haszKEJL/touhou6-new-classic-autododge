// Standalone Laevateinn stress test. Movement and emission times between
// samples are hypotheses. No teleportation, bombs, or scripted player inputs.
// Compile against either set of headers to compare on the same fixtures.
#include "autoplay.hpp"
#include "matrix_profiles.hpp"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

namespace {
constexpr float down=1.570796327f, turn=.03926991f;
constexpr int period=700, right=254, left=408;
Vec mix(Vec a,Vec b,float t) {
    t=std::clamp(t,0.f,1.f); t=t*(2-t);
    return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t};
}
struct Pattern {
    int variant;
    int reverse() const { return left+90+(variant%3==1 ? 20:0); }
    Vec pivot(int f) const {
        const float edge=variant%3==2 ? 18.f:0.f;
        const Vec middle{192,96}, low{32+edge,50}, origin{edge,40};
        const Vec far{352-edge,variant%3==1 ? 52.f:96.f}, high{384-edge,40};
        const int depart=variant%3==0 ? 142:variant%3==1 ? 120:98;
        if(f<depart) return middle;
        if(f<right) return mix(middle,origin,(f-depart)/90.f);
        if(f<right+90) return mix(origin,far,(f-right)/90.f);
        if(f<left) return mix(far,high,(f-right-90)/60.f);
        if(f<reverse()+44) return mix(high,low,(f-left)/90.f);
        if(f<reverse()+134) return mix(low,{192,70},(f-reverse()-44)/90.f);
        return mix({192,70},middle,(f-reverse()-134)/60.f);
    }
    float angle(int f) const {
        if(f<142) return down-std::min(96,142-f)*turn;
        return down-std::max(0,f-reverse())*turn;
    }
    void fill(State& s,int f) const {
        const Vec boss=pivot(f);
        s.enemies={Enemy{boss,subtract(pivot(f+1),boss),{56,56},5100,true,true,true}};
        s.lasers.clear();
        // Exercise both an uninterrupted laser and a replacement which warns
        // while short child beams are already active.
        const bool replaced=variant%2==0;
        const int birth=f>=reverse()+44 && replaced ? reverse()+44:f>=left-61 ? left-61:10;
        if(f>=10 && f<reverse()+97 && !(replaced && f>=238 && f<right-4)) {
            int age=f-birth;
            Laser l{boss,{},angle(f),0,32,400,368,0,24,age<60 ? 0:1,age<60 ? age:age-60,60,800,0};
            s.lasers.push_back(l);
        }
        for(int i=0;i<8;i++) {
            int t=f-i;
            if(t<46 || t>=reverse()+97 || (replaced && t>=238 && t<right-4)) continue;
            Laser ray{pivot(t),{},angle(t),0,32,420,388,0,12,i==0 ? 0:i>6 ? 2:1,i?i:1,1,6,unsigned(1+t%27)};
            s.lasers.push_back(ray);
        }
        s.bullets.clear();
        for(int start:{right,left}) for(int dt=0;dt<90;dt+=5) {
            // NC snapshot 1376: groups 5 ticks apart, slow then accelerating,
            // 2px radius. The rightward rows are older by 154 ticks.
            int t=f-(start+dt);
            if(t<=0 || t>217) continue;
            auto p=pivot(start+dt);
            float sign=start==left ? -1.f:1.f;
            const int a=std::max(0,t-14),n=std::min(a,96);
            float speed=.3f+n*.02f;
            float x=p.x+sign*(.15f*std::min(t,14)+n*.3f+n*(n-1)*.01f+(a-n)*2.22f);
            if(x< -6 || x>390) continue;
            for(int j=0;j<10;j++) {
                float y=p.y+(j ? 32+48*(j-1):0);
                if(y>456) continue;
                Bullet row{{x,y},{sign*speed,0},2,a ? a:t};
                s.bullets.push_back(row);
                // In the capture, most positions below the top have two
                // coincident projectiles. Retain the load for timing checks.
                if(j) s.bullets.push_back(row);
            }
        }
    }
};
const char* contact(Vec before,Vec after,const State& s) {
    for(const auto& l:s.lasers) if(l.phase==1) {
        const auto [a,b]=laserSegment(l,0);
        if(segmentDistance(a,b,before,after)<=s.radius+l.width*.25f)
            return l.duration<=8 ? "trail":"blade";
    }
    for(const auto& e:s.enemies) if(e.collidable &&
        std::abs(e.p.x-after.x)<=e.size.x/3.f+s.radius &&
        std::abs(e.p.y-after.y)<=e.size.y/3.f+s.radius) return "body";
    for(const auto& b:s.bullets) if(b.state==1) {
        Vec end{b.p.x+b.v.x,b.p.y+b.v.y};
        if(pointSegmentDistance({},subtract(b.p,before),subtract(end,after))<=b.radius+s.radius) return "row";
    }
    return nullptr;
}
std::string run(int id,int cycles,bool debug) {
    const auto& player=matrix::pilots[id%4];
    int variant=id/4;
    Pattern pattern{variant};
    State s;
    s.fast=player.fast; s.slow=player.slow; s.radius=player.radius;
    s.spellKey="ST_ECLDATA7_SUB36_0"; s.difficulty=4; s.spell=122;
    s.spellState=1; s.active=true; s.dialogue=false; s.scene=2; s.power=128;
    s.player={player.typeB ? 284.f:112.f,365};
    AutoPilot pilot; LaserTracker tracker;
    navigation::Decision move{};
    Vec pending{};
    std::vector<double> times;
    int f=0,shots=0,peak=0;
    const char* cause=nullptr;
    for(;f<cycles*period;++f) {
        s.simulationFrame=f+1;
        pattern.fill(s,f%period);
        peak=std::max(peak,int(s.bullets.size()));
        tracker.update(s.lasers,f+1);
        auto then=std::chrono::steady_clock::now();
        if(variant%3==0 || f%37!=id%37 || !f)
            move=pilot.decide(s,obstacles(s.bullets,s.enemies),f/60.,true,false,false,true,true,true);
        times.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-then).count());
        Vec old=s.player, v=velocity(move.direction,move.focus?s.slow:s.fast);
        if(variant>=3) std::swap(pending,v); // one extra frame of input latency
        s.player={std::clamp(old.x+v.x,8.f,376.f),std::clamp(old.y+v.y,16.f,432.f)};
        const auto& boss=s.enemies[0].p;
        if(s.player.y>boss.y && std::abs(s.player.x-boss.x)<28) shots++;
        cause=contact(old,s.player,s);
        if(debug && (f%5==0 || cause)) {
            auto g=pilot.intent.target.value_or(Vec{});
            std::cerr<<f<<" phase "<<pilot.extra.phase<<" b "<<boss.x<<' '<<boss.y<<" p "<<s.player.x<<' '<<s.player.y
                     <<" goal "<<g.x<<' '<<g.y<<" safe "<<move.safeFrames<<" us "<<int(times.back())<<'\n';
        }
        if(cause) break;
    }
    std::sort(times.begin(),times.end());
    std::ostringstream line;
    line<<id<<','<<player.name<<','<<variant<<','<<f<<','<<(cause?cause:"clear")<<','<<pilot.extra.phase<<','
        <<s.player.x<<','<<s.player.y<<','<<shots<<','<<peak<<','<<int(times[times.size()*99/100]);
    return line.str();
}
}
int main(int argc,char** argv) {
    int n=argc>1 ? std::clamp(std::atoi(argv[1]),1,24):24;
    int workers=argc>2 ? std::clamp(std::atoi(argv[2]),1,8):3;
    int cycles=argc>3 ? std::clamp(std::atoi(argv[3]),1,5):2;
    int just=argc>4 ? std::atoi(argv[4]):-1;
    std::atomic_int next{just<0 ? 0:just};
    std::mutex out;
    std::cout<<"id,player,variant,frames,result,phase,x,y,aligned,peak_bullets,p99_us"<<std::endl;
    auto work=[&]() {
        for(int i=next++;i<(just<0 ? n:just+1);i=next++) {
            auto result=run(i,cycles,just>=0);
            std::lock_guard lock(out);
            std::cout<<result<<std::endl;
        }
    };
    std::vector<std::thread> pool;
    for(int i=1;i<workers;i++) pool.emplace_back(work);
    work();
    for(auto& thread:pool) thread.join();
}
