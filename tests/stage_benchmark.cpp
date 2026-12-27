// Closed-loop stress scenarios. Fire speed, damage and wave timing are test
// parameters, not a reconstruction of a specific stage or shot type.
#include "autoplay.hpp"
#include "matrix_profiles.hpp"
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <random>
#include <string_view>

namespace {
struct Result {
    int spawned=0,kills=0,hits=0,body=0,beam=0,power=0,maxAt=-1,shortRoute=0,skips=0;
    int blueDrops=0,blueCollected=0,blueHigh=0,powerCollected=0,bulletHits=0;
};
struct Shot { Vec p; float damage, speed, width; };
struct WaveOptions {
    const matrix::Pilot& pilot;
    int difficulty;
    bool humanizer,oneCC;
    int minimumPower=0;
};
using Times=std::vector<double>;
Result run(int seed,bool pressure,bool score,bool mixed,Times& timings,bool rage=false,
           const WaveOptions* options=nullptr) {
    std::mt19937 rng(seed*79u+(pressure ? 17u:0u));
    auto random=[&](int n){return float(rng()%n);};
    State s{};
    s.fast=options ? options->pilot.fast:(seed%3 ? 4.f:5.f);
    s.slow=options ? options->pilot.slow:s.fast*.5f;
    s.radius=options ? options->pilot.radius:1.25f;
    s.player={192,380};
    s.difficulty=options ? options->difficulty:3;
    s.power=pressure ? 128:(options ? options->minimumPower:0);
    s.active=true;
    s.dialogue=false;
    Result totals;
    AutoPilot pilot;
    std::vector<Shot> fire;
    Vec key{};
    int cooldown=0;
    const bool smooth=options ? options->humanizer:(seed%2)!=0;
    const bool oneCC=options && options->oneCC;
    const float shotSpeed=16+random(7);
    if(pressure) {
        for(int i=0;i<380;++i) {
            s.bullets.push_back({{random(384),random(410)-90},
                {(random(31)-15)*.1f,2+random(36)*.1f},2+random(3)});
        }
        for(int i=0;i<8;++i) s.items.push_back({{20+random(344),120+random(180)},{0,1.3f},1});
    }
    // A longer start also exercises small P, the first idle interval,
    // a full-power transition, and play after the damage upgrade.
    const int interval=mixed ? 212:170, waves=mixed ? 10:6, warmup=mixed ? 66:0;
    const int duration=pressure ? 205:warmup+interval*waves+130;
    for(int f=0;f<duration;++f) {
        s.simulationFrame=f;
        if(!pressure && f>=warmup && (f-warmup)%interval==0 && f<warmup+interval*waves) {
            // Alternating crossing and departing enemies. A late kill still
            // has to leave time for the drop to be collected.
            int wave=(f-warmup)/interval;
            for(int j=0;j<4;++j) {
                float x=47+93*j+random(22)-11;
                float vx=(j&1 ? -1:1)*(.38f+.01f*random(44));
                if((j==0 || j==3) && ((j+wave)%2)) vx*=-.74f;
                s.enemies.push_back({{x,52+random(50)},{vx,.74f+random(5)*.09f},{22,24},
                    17+int(random(9)),false,true,true,(j+wave)%4==0 ? 1:2});
                if(mixed && (j+wave)%4==2) s.enemies.back().itemDrop=0;
                ++totals.spawned;
            }
        }
        if(!pressure && f%19==6) for(const auto& e:s.enemies) {
            float aim=std::atan2(s.player.y-e.p.y,s.player.x-e.p.x);
            for(int k=-2;k<=2;++k) {
                float a=aim+.163f*k, speed=2.8f+.3f*(k+2);
                s.bullets.push_back({e.p,{std::cos(a)*speed,std::sin(a)*speed},2.75f});
            }
        }
        if(pressure && f%12==0) {
            float x=32+random(320);
            float aim=std::atan2(s.player.y-40,s.player.x-x);
            for(int k=-15;k<=15;++k) {
                float a=aim+.072f*k;
                s.bullets.push_back({{x,40},{std::cos(a)*4.1f,std::sin(a)*4.1f},3});
            }
        }
        if(pressure && f==38) {
            Laser laser{};
            laser.origin={s.player.x,0};laser.angle=1.570796327f;laser.width=32;
            laser.end=laser.maxLength=448;laser.duration=40;laser.startTime=15;
            s.lasers.push_back(laser);
        }
        // Repeat the last input on occasional missed polls. No future
        // knowledge of these skipped frames is given to the planner.
        bool skip=f>0 && ((f+seed)%(pressure ? 11:37)==0);
        static constexpr auto frameSeconds=1./60;
        if(!skip) {
            auto start=std::chrono::steady_clock::now();
            auto decision=pilot.decide(s,obstacles(s.bullets,s.enemies),f*frameSeconds,score,smooth,false,true,rage,oneCC);
            timings.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count());
            totals.shortRoute+=decision.safeFrames<8;
            key=velocity(decision.direction,decision.focus ? s.slow:s.fast);
        } else ++totals.skips;
        Vec before=s.player;
        s.player={std::clamp(before.x+key.x,8.f,376.f),std::clamp(before.y+key.y,16.f,432.f)};
        bool body=false,bullet=false,beam=laserClearance(before,s.player,s.radius,s.lasers,0)<=0;
        for(auto& l:s.lasers) {
            ++l.timer;
            if(l.phase==0 && l.timer>=l.startTime){l.phase=1;l.timer=0;}
            else if(l.phase==1 && l.timer>l.duration) l.phase=2;
        }
        for(auto& b:s.bullets) {
            Vec a=subtract(b.p,before);
            b.p.x+=b.v.x;b.p.y+=b.v.y;
            if(pointSegmentDistance({},a,subtract(b.p,s.player))<=s.radius+b.radius) bullet=true;
        }
        std::erase_if(s.bullets,[](auto& b){return b.p.y>468 || b.p.x<-24 || b.p.x>408 || b.p.y<-110;});
        if(!pressure && f%2==0) {
            // A/B proxies for these mixed waves only. A covers 4 more units
            // on either side. B uses the original width and 1 more damage.
            const float wide=options && !options->pilot.typeB ? 4.f:0.f;
            const float bonus=options && options->pilot.typeB ? 1.f:0.f;
            fire.push_back({s.player,3.f+s.power/32+bonus,shotSpeed,4.f+s.power/24+wide});
        }
        for(auto& e:s.enemies) {
            e.p.x+=e.v.x; e.p.y+=e.v.y;
            if(std::abs(e.p.x-s.player.x)<=e.size.x/3+s.radius &&
               std::abs(e.p.y-s.player.y)<=e.size.y/3+s.radius) body=true;
        }
        for(auto& shot:fire) {
            float y=shot.p.y;
            shot.p.y-=shot.speed;
            Enemy* first=nullptr;
            for(auto& e:s.enemies) if(e.life>0 && e.p.y+e.size.y*.5f>=shot.p.y && e.p.y-e.size.y*.5f<=y &&
                std::abs(e.p.x-shot.p.x)<=e.size.x*.5f+shot.width && (!first || e.p.y>first->p.y)) first=&e;
            if(first) {
                first->life-=int(shot.damage);
                shot.p.y=-50;
                if(first->life<=0) {
                    s.items.push_back({first->p,{0,-1.4f},first->itemDrop});
                    ++totals.kills;
                    totals.blueDrops+=first->itemDrop==1;
                }
            }
        }
        std::erase_if(fire,[](auto& shot){return shot.p.y<-16;});
        std::erase_if(s.enemies,[](auto& e){return e.life<=0 || e.p.x<0 || e.p.x>384 || e.p.y>404;});
        if(f>=cooldown && (body || bullet || beam)) {
            ++totals.hits; totals.body+=body; totals.beam+=beam; totals.bulletHits+=bullet;
            cooldown=f+60;
            s.power=std::max(options ? options->minimumPower:0,s.power-16);
        }
        for(auto& i:s.items) {
            if(s.player.y<128) i.homing=true;
            if(i.homing) {
                Vec to=subtract(s.player,i.p); float r=std::max(1.f,std::hypot(to.x,to.y));
                i.v={8*to.x/r,8*to.y/r};
            }
            i.p.x+=i.v.x; i.p.y+=i.v.y; i.v.y=std::min(i.v.y+.03f,3.f);
            if(std::abs(i.p.x-s.player.x)<=20 && std::abs(i.p.y-s.player.y)<=20) {
                totals.powerCollected+=redPower(i.type);
                totals.blueCollected+=i.type==1;
                totals.blueHigh+=i.type==1 && i.p.y<128;
                int old=s.power;
                if(i.type==0) s.power=std::min(128,s.power+1);
                if(i.type==2) s.power=std::min(128,s.power+8);
                if(old<128 && s.power==128) {
                    if(totals.maxAt<0) totals.maxAt=f;
                    s.bullets.clear();
                }
                i.p.y=500;
            }
        }
        std::erase_if(s.items,[](auto& i){return i.p.y>=464;});
    }
    totals.power=s.power;
    return totals;
}

// --matrix [rounds=1] [firstSeed=101] [minimumPower=0|8]
// Exercise the real difficulty flags with synthetic waves, not stage scripts.
// A seed selects a wave sequence, shared by every pilot and mode for that
// difficulty and round. The next difficulty gets a different sequence.
int mixedMatrix(int argc,char** argv) {
    auto number=[](std::string_view arg,int& result) {
        const char* end=arg.data()+arg.size();
        const auto parsed=std::from_chars(arg.data(),end,result);
        return parsed.ec==std::errc{} && parsed.ptr==end;
    };
    int rounds=1,firstSeed=101;
    int minimumPower=0;
    if(argc>5 || (argc>4 && (!number(argv[4],minimumPower) || (minimumPower!=0 && minimumPower!=8))) ||
       (argc>2 && !number(argv[2],rounds)) || (argc>3 && !number(argv[3],firstSeed)) ||
       rounds<1 || rounds>1000 || firstSeed<0 || firstSeed>10000000) return 2;
    std::cout<<"seed,difficulty,pilot,fast,slow,radius,mode,score,rage,one_cc,humanizer,"
               "spawned,kills,hits,body_hits,bullet_hits,blue_drops,blue_collected,blue_high,"
               "power_drops,power_collected,power,full_power_frame,short_routes,skips\n";
    Times timings;
    for(int r=0;r<rounds;++r) for(int level=0;level<=4;++level) {
        const int seed=firstSeed+5*r+level;
        for(const auto& p:matrix::pilots) for(const auto& m:matrix::modes) {
            const WaveOptions options{p,level,m.human,m.oneCC,minimumPower};
            timings.clear();
            const auto t=run(seed,false,m.score,true,timings,m.rage,&options);
            std::cout<<seed<<','<<level<<','<<p.name<<','<<p.fast<<','<<p.slow<<','<<p.radius
                     <<','<<m.name<<','<<m.score<<','<<m.rage<<','<<m.oneCC<<','<<m.human
                     <<','<<t.spawned<<','<<t.kills<<','<<t.hits<<','<<t.body<<','<<t.bulletHits
                     <<','<<t.blueDrops<<','<<t.blueCollected<<','<<t.blueHigh<<','<<t.kills-t.blueDrops
                     <<','<<t.powerCollected<<','<<t.power<<','<<t.maxAt<<','<<t.shortRoute<<','<<t.skips<<std::endl;
        }
    }
    return std::cout ? 0:1;
}
}
struct BossResult { int frames=0,hits=0; bool killed=false; };
BossResult runBoss(int seed,bool score,bool rage,Times& timings) {
    std::mt19937 rng(seed*131u+77u);
    State s{};
    s.fast=seed%3 ? 4.f:5.f; s.slow=s.fast*.5f; s.radius=1.25f;
    s.player={192.f,365.f}; s.difficulty=3; s.power=128;
    s.active=true; s.dialogue=false;
    Enemy boss{{192.f,108.f},{1.4f,0},{56,56},1400,true,true,true,-2};
    s.enemies.push_back(boss);
    AutoPilot pilot;
    std::vector<Shot> fire;
    BossResult out;
    for(int f=0;f<450 && !s.enemies.empty();++f) {
        s.simulationFrame=f;
        auto& b=s.enemies[0];
        if(f%90==45) b.v.x=-b.v.x;
        b.p.x=std::clamp(b.p.x+b.v.x,56.f,328.f);
        if(f%14==0) {
            for(int k=-4;k<=4;++k) {
                float a=1.5707963f+k*.21f+0.05f*float(int(rng()%5)-2);
                s.bullets.push_back({b.p,{std::cos(a)*2.7f,std::sin(a)*2.7f},2.8f});
            }
        }
        auto start=std::chrono::steady_clock::now();
        auto decision=pilot.decide(s,obstacles(s.bullets,s.enemies),f/60.,score,false,false,false,rage);
        timings.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count());
        Vec key=velocity(decision.direction,decision.focus ? s.slow:s.fast);
        Vec before=s.player;
        s.player={std::clamp(before.x+key.x,8.f,376.f),std::clamp(before.y+key.y,16.f,432.f)};
        for(auto& bul:s.bullets) {
            Vec a=subtract(bul.p,before);
            bul.p.x+=bul.v.x; bul.p.y+=bul.v.y;
            if(pointSegmentDistance({},a,subtract(bul.p,s.player))<=s.radius+bul.radius) ++out.hits;
        }
        std::erase_if(s.bullets,[](auto& bul){return bul.p.y>468 || bul.p.x<-24 || bul.p.x>408;});
        if(f%2==0) {
            // Focus narrows spread for higher single-target DPS.
            fire.push_back({s.player,decision.focus ? 8.f:5.f,18.f,decision.focus ? 14.f:32.f});
        }
        for(auto& shot:fire) {
            float y=shot.p.y; shot.p.y-=shot.speed;
            if(b.life>0 && b.p.y+b.size.y*.5f>=shot.p.y && b.p.y-b.size.y*.5f<=y &&
               std::abs(b.p.x-shot.p.x)<=b.size.x*.5f+shot.width) {
                b.life-=int(shot.damage); shot.p.y=-50;
            }
        }
        std::erase_if(fire,[](auto& shot){return shot.p.y<-16;});
        if(b.life<=0) { out.killed=true; out.frames=f+1; s.enemies.clear(); }
    }
    if(!out.killed) out.frames=450;
    return out;
}
int main(int argc,char** argv) {
    if(argc>1 && std::string_view(argv[1])=="--matrix") return mixedMatrix(argc,argv);
    int n=argc>1 ? std::atoi(argv[1]):8, start=argc>2 ? std::atoi(argv[2]):101;
    if(n<1 || n>1000 || start<0 || start>10000000) return 2;
    Times timings;
    for(int group=0;group<6;++group) {
        if(argc>3 && std::atoi(argv[3])!=group) continue;
        if(group==5) {
            for(int mode=0;mode<2;++mode) {
                int killed=0,hits=0,totalFrames=0;
                for(int seed=start;seed<start+n;++seed) {
                    auto br=runBoss(seed,true,mode==1,timings);
                    killed+=br.killed; hits+=br.hits; totalFrames+=br.frames;
                }
                std::cout<<(mode==1 ? "boss+rage":"boss+score")<<" n "<<n<<" killed "<<killed<<'/'<<n
                    <<" avg-frames "<<double(totalFrames)/n<<" hits "<<hits<<std::endl;
            }
            continue;
        }
        const bool isRage=group==4;
        const bool isPressure=group==2;
        const bool isScore=group!=0;
        const bool isMixed=group==3 || group==4;
        int kills=0,spawned=0,hits=0,bodies=0,beams=0,clears=0,unhurt=0,maxed=0,power=0,shorts=0,skips=0;
        std::vector<int> maxAt;
        for(int seed=start;seed<start+n;++seed) {
            Result t=run(seed,isPressure,isScore,isMixed,timings,isRage);
            kills+=t.kills; spawned+=t.spawned; hits+=t.hits; bodies+=t.body; beams+=t.beam; power+=t.power;
            clears+=t.kills==t.spawned && t.spawned>0; unhurt+=t.hits==0; shorts+=t.shortRoute; skips+=t.skips;
            if(t.maxAt>=0) {++maxed;maxAt.push_back(t.maxAt);}
            if(argc>4) std::cout<<seed<<" kills "<<t.kills<<" hits "<<t.hits<<" power "<<t.power<<" maxAt "<<t.maxAt<<" short "<<t.shortRoute<<std::endl;
        }
        std::sort(maxAt.begin(),maxAt.end());
        std::cout<<(group==4 ? "mixed+rage":group==3 ? "mixed+score":group==2 ? "pressure":group==1 ? "opening+score":"opening")<<" n "<<n<<" kills "<<kills<<"/"<<spawned
            <<" all "<<clears<<" hits "<<hits<<" body "<<bodies<<" laser "<<beams<<" clean "<<unhurt
            <<" avg-power "<<double(power)/n<<" max "<<maxed<<" median-frame "<<(maxed ? maxAt[maxed/2]:-1)
            <<" short "<<shorts<<" skips "<<skips<<std::endl;
    }
    if(timings.empty()) return 2;
    std::sort(timings.begin(),timings.end());
    std::cout<<"timing us "<<timings.size()<<" decisions, p50 "<<timings[timings.size()/2]
        <<" p95 "<<timings[timings.size()*95/100]<<" p99 "<<timings[timings.size()*99/100]<<std::endl;
}
