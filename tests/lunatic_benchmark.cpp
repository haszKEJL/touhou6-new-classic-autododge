// Deterministic stress test for Score priority. The outcome is blue item
// points, not a full playthrough. No kills, bombs, clear bonus or graze score.
#include "autoplay.hpp"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <random>
struct Totals {
    long long points=0;
    int items=0, high=0, hits=0, stuck=0, power=0, peak=0;
    std::vector<double> time;
};
void trial(int pattern,int seed,Totals& s,bool rage=false) {
    // The last two scenarios repeat the late and laser patterns with more shots.
    const bool dense=pattern>=4;
    if(dense) pattern-=2;
    std::mt19937 rng(seed*13u+pattern+(dense ? 8753u:0u));
    auto randf=[&](int n){return float(rng()%n);};
    State state{};
    auto& p=state.player; p={140+randf(105),330+randf(52)};
    const bool smooth=seed%2;
    const float fast=seed%3 ? 4:5,slow=fast*.5f;
    auto& drops=state.items;
    for(int k=0;k<10;++k) {
        float y=pattern==2 ? 262+randf(108):70+randf(210);
        drops.push_back({{24+randf(336),y},{0,(pattern==2 ? 1.2f:-1.6f)+randf(16)*.1f},k<8 ? 1:0});
    }
    auto& shots=state.bullets;
    auto& lasers=state.lasers;
    if(pattern==0) { // Descending curtains with shifting gaps.
        for(int j=0;j<7;++j) {
            float gap=62+randf(260);
            for(float x=10;x<384;x+=16) if(std::abs(x-gap)>31)
                shots.push_back({{x,264.f-j*56},{j%2 ? .4f:-.4f,2.1f},3});
        }
    } else if(pattern==1) { // Radial waves leaving a moving opening.
        for(int i=0;i<5;++i) {
            float start=randf(360)*.017453293f;
            for(int j=0;j<42;++j) {
                float a=start+j*6.2831853f/45;
                Vec dir{std::cos(a),std::sin(a)};
                shots.push_back({{192+(32+40*i)*dir.x,82+(32+40*i)*dir.y},{dir.x*2.35f,dir.y*2.35f},2.5f});
            }
        }
    } else {
        const int density=dense ? (pattern==3 ? 640:360):(pattern==3 ? 240:120);
        for(int j=0;j<density;++j)
            shots.push_back({{randf(384),randf(400)-104},{.1f*randf(17)-.8f,dense ? 1.45f+randf(33)*.1f:1.3f+randf(23)*.1f},2+randf(3)});
        if(pattern==3) {
            Laser l; l.origin={0,220};l.end=l.maxLength=384;l.width=24;l.phase=0;l.startTime=16;l.duration=40;
            lasers.push_back(l);
        }
    }
    s.peak=std::max(s.peak,(int)shots.size());
    state.fast=fast; state.slow=slow; state.power=128; state.difficulty=3;
    state.radius=1.25f; state.dialogue=false; state.active=true;
    AutoPilot pilot;
    bool risk=false;
    for(unsigned f=0;f<195 && !drops.empty();++f) {
        const auto start=std::chrono::steady_clock::now();
        state.simulationFrame=f;
        auto action=pilot.decide(state,shots,f/60.,true,smooth,false,false,rage);
        bool stuck=!escapeAvailable(p,1.25f,shots,fast,slow,lasers);
        s.time.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count());
        if(stuck && !risk) ++s.stuck;
        risk=stuck;
        auto v=velocity(action.direction,action.focus ? slow:fast);
        Vec before=p;
        p={std::clamp(p.x+v.x,8.f,376.f),std::clamp(p.y+v.y,16.f,432.f)};
        if(laserClearance(before,p,1.25f,lasers,0)<=0) {++s.hits;return;}
        for(auto& l:lasers) {
            if(l.phase==0 && ++l.timer>=l.startTime){l.phase=1;l.timer=0;}
            else if(l.phase==1 && ++l.timer>l.duration)l.phase=2;
        }
        for(auto& b:shots) {
            Vec r=subtract(b.p,before);
            b.p={b.p.x+b.v.x,b.p.y+b.v.y};
            if(pointSegmentDistance({},r,subtract(b.p,p))<=1.25f+b.radius){++s.hits;return;}
        }
        std::erase_if(shots,[](auto& b){return b.p.y>480 || b.p.x<-40 || b.p.x>424;});
        for(auto& d:drops) {
            if(before.y<128) d.homing=true;
            if(d.homing) {
                Vec to=subtract(p,d.p);float dist=std::max(1.f,std::hypot(to.x,to.y));
                d.v={to.x*8/dist,to.y*8/dist};
            }
            d.p.x+=d.v.x;d.p.y+=d.v.y;
            d.v.y=std::min(d.v.y+.03f,3.f);
            if(std::abs(d.p.x-p.x)<=20 && std::abs(d.p.y-p.y)<=20){
                if(d.type==1) {
                    s.items++;
                    s.high+=d.p.y<128;
                    s.points+=d.p.y<128 ? 200000:184560-270*int(d.p.y);
                } else s.power++;
                d.p.y=500;
            }
        }
        std::erase_if(drops,[](auto& d){return d.p.y>=464;});
    }
}
struct CombatStats { int mobsTotal=0, mobsKilled=0, hits=0, frames=0; };
void combatTrial(bool exPhysics,int seed,CombatStats& cs,std::vector<double>& times,bool rage=false) {
    std::mt19937 rng(seed*31u+(exPhysics ? 997u:313u));
    auto randf=[&](int n){return float(rng()%n);};
    State state{};
    auto& p=state.player; p={192.f,370.f};
    const float fast=seed%3 ? 4.f:5.f, slow=fast*.5f;
    auto& mobs=state.enemies;
    for(int k=0;k<6;++k) {
        float x=48.f+float((k*61)%288);
        float vx=(k%2 ? 1.f:-1.f)*(.45f+.1f*(k%3));
        mobs.push_back({{x,86.f+18.f*(k%3)},{vx,.08f},{24,24},24,false,true,true,k==5 ? 5:1});
    }
    cs.mobsTotal+=int(mobs.size());
    auto& shots=state.bullets;
    auto& drops=state.items;
    state.fast=fast; state.slow=slow; state.power=128; state.difficulty=3;
    state.radius=1.25f; state.dialogue=false; state.active=true;
    AutoPilot pilot;
    for(unsigned f=0;f<360 && (!mobs.empty() || !shots.empty());++f) {
        if(f%14==0 && !mobs.empty()) {
            const auto& e=mobs[f/14%mobs.size()];
            float aim=std::atan2(p.y-e.p.y,p.x-e.p.x);
            for(int k=-2;k<=2;++k) {
                float a=aim+k*.18f;
                float spd=2.2f+randf(8)*.12f;
                Bullet b{{e.p.x,e.p.y},{std::cos(a)*spd,std::sin(a)*spd},2.8f,0,uint16_t(exPhysics ? 2:1),0};
                if(exPhysics) {
                    if(std::abs(k)==1) { b.exFlags=0x0020u; b.speed=spd; b.curSpeed=spd; b.angle=a; b.angVel=k*.018f; b.speedAcc=.02f; b.exDuration=45; }
                    else if(k==0 && (f%28==0)) { b.exFlags=0x0080u; b.speed=3.0f; b.curSpeed=3.0f; b.angle=a; b.exInterval=28; b.exLimit=1; }
                }
                shots.push_back(b);
            }
        }
        auto obstaclesList=obstacles(shots,mobs);
        const auto start=std::chrono::steady_clock::now();
        state.simulationFrame=f;
        auto action=pilot.decide(state,obstaclesList,f/60.,true,false,false,false,rage);
        times.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count());
        ++cs.frames;
        auto v=velocity(action.direction,action.focus ? slow:fast);
        Vec before=p;
        p={std::clamp(p.x+v.x,8.f,376.f),std::clamp(p.y+v.y,16.f,432.f)};
        for(auto& b:shots) {
            Vec prevP=b.p;
            bool active=(b.state==1);
            b=stepBullet(b,before);
            if(active && pointSegmentDistance({},subtract(prevP,before),subtract(b.p,p))<=1.25f+b.radius) {
                ++cs.hits; return;
            }
        }
        std::erase_if(shots,[](const auto& b){return b.p.y>480 || b.p.y<-40 || b.p.x<-40 || b.p.x>424;});
        for(auto& e:mobs) {
            e.p.x+=e.v.x; e.p.y+=e.v.y;
            if(e.p.x<28 || e.p.x>356) e.v.x=-e.v.x;
            if(std::abs(e.p.x-p.x)<=e.size.x/3+state.radius && std::abs(e.p.y-p.y)<=e.size.y/3+state.radius) {
                ++cs.hits; return;
            }
            float hitHalf=action.focus ? 16.f:24.f;
            if(e.p.y<p.y && std::abs(e.p.x-p.x)<=hitHalf) {
                e.life-=action.focus ? 3:2;
                if(e.life<=0) {
                    ++cs.mobsKilled;
                    if(e.itemDrop>=0) drops.push_back({e.p,{0,-1.5f},e.itemDrop});
                }
            }
        }
        std::erase_if(mobs,[](const auto& e){return e.life<=0 || e.p.y>404;});
        for(auto& d:drops) {
            if(before.y<128) d.homing=true;
            if(d.homing) {
                Vec to=subtract(p,d.p); float dist=std::max(1.f,std::hypot(to.x,to.y));
                d.v={to.x*8/dist,to.y*8/dist};
            }
            d.p.x+=d.v.x; d.p.y+=d.v.y;
            d.v.y=std::min(d.v.y+.03f,3.f);
            if(std::abs(d.p.x-p.x)<=20 && std::abs(d.p.y-p.y)<=20) d.p.y=500;
        }
        std::erase_if(drops,[](const auto& d){return d.p.y>=464;});
    }
}
int main(int argc,char** argv){
    int n=argc>1 ? std::atoi(argv[1]):12;
    int first=argc>2 ? std::atoi(argv[2]):100;
    bool rage=argc>3 && std::atoi(argv[3])!=0;
    if(n<1 || n>1000 || first<0 || first>10000000) return 2;
    Totals s;
    const char* names[]={"curtains","rings","late","laser","dense-late","dense-laser"};
    for(int i=0;i<6;i++) {
        const auto pre=s.points;
        int items=s.items, high=s.high, hits=s.hits, stuck=s.stuck, power=s.power;
        for(int j=first;j<first+n;++j)trial(i,j,s,rage);
        std::cout<<names[i]<<" points "<<s.points-pre<<" blue "<<s.items-items<<" max "<<s.high-high
                 <<" power "<<s.power-power<<" hits "<<s.hits-hits<<" trapped "<<s.stuck-stuck<<std::endl;
    }
    CombatStats linear{}, curved{};
    for(int j=first;j<first+n;++j) { combatTrial(false,j,linear,s.time,rage); combatTrial(true,j,curved,s.time,rage); }
    std::cout<<"mob-wave cleared "<<linear.mobsKilled<<'/'<<linear.mobsTotal<<" hits "<<linear.hits
             <<" | lunatic-physics cleared "<<curved.mobsKilled<<'/'<<curved.mobsTotal<<" hits "<<curved.hits<<std::endl;
    std::sort(s.time.begin(),s.time.end());
    std::cout<<(rage ? "RAGE ":"SCORE ")<<"runs "<<6*n<<" peak "<<s.peak<<" total "<<s.points<<" blue "<<s.items<<"/"<<48*n
             <<" max "<<s.high<<" hits "<<s.hits+linear.hits+curved.hits<<" trapped "<<s.stuck<<" frames "<<s.time.size()
             <<" timing us p50 "<<s.time[s.time.size()/2]<<" p95 "<<s.time[s.time.size()*95/100]<<" p99 "<<s.time[s.time.size()*99/100]<<std::endl;
}
