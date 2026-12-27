// Offline EXTREME stress simulation of Touhou 6 Stage 5 (Sakuya) and Stage 6 (Remilia)
// boss fights on Lunatic. Models real bullet mechanics:
//   - accelerating curves (0x0020), linear acceleration (0x0010)
//   - stop-and-reaim knives targeting the LIVE player position (0x0080)
//   - wall-bouncing spears/knives (0x0400 / 0x0800)
//   - Private Square time-stop spawns near the player
//   - dense overlapping orbs (up to 520 concurrent bullets)
//   - rotating and aimed warning lasers
//   - occasional missed input polls (1-frame delayed reaction)
//   - dialogue/boss-entry traps and corner starts
// No bombs are ever used. Any bullet, laser, or boss-body contact counts as a hit.
#include "autoplay.hpp"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <random>

struct FightResult {
    int hits=0, bulletHits=0, laserHits=0, bodyHits=0;
    int reaimHits=0, bounceHits=0, curveHits=0, burstHits=0;
    int frames=0, peakBullets=0, bossEndHP=0;
    bool killed=false, cornered=false;
    int firstHitFrame=-1, firstHitPhase=-1;
    Vec firstHitPlayer{};
    int firstHitSafeFrames=-1, firstHitBullets=0;
};

static constexpr float kPi=3.141592654f;

FightResult simulateBoss(int stage,int seed,bool scoreMode,bool rage,bool oneCC,
                         bool extreme,std::vector<double>& timings,int variant=-1) {
    std::mt19937 rng(uint32_t(seed*197+stage*1009+(variant+2)*31+(extreme ? 7777:0)));
    auto rand01=[&]() { return float(rng()%10000)/10000.f; };
    auto randRange=[&](float a,float b) { return a+(b-a)*rand01(); };

    State s{};
    s.fast=(seed%3==0) ? 5.f:4.f;
    s.slow=s.fast*.5f;
    s.radius=1.25f;
    s.player=(extreme && seed%4==1) ? Vec{30.f,410.f}:(extreme && seed%4==2) ? Vec{354.f,410.f}:Vec{192.f,365.f};
    s.difficulty=3; // Lunatic
    s.power=128;
    s.bombs=0;
    s.active=true;
    s.dialogue=false;
    Enemy boss{{192.f,108.f},{0.f,0.f},{56.f,56.f},stage==5 ? 1800:2200,true,true,true,-2};
    s.enemies.push_back(boss);

    AutoPilot pilot;
    std::vector<std::pair<Vec,float>> playerShots;
    std::vector<uint8_t> tags;
    auto pushBullet=[&](Bullet b,uint8_t tag) {
        if(s.bullets.size()>=(extreme ? 580u:640u)) return;
        s.bullets.push_back(b);
        tags.push_back(tag);
    };

    const int maxFrames=variant>=0 ? 660:1800;
    const int phaseLen=340;
    FightResult res;
    int invulnUntil=0;
    int timeStopFreeze=0;
    Direction lastDir{};
    bool lastFocus=false;
    int lastSafe=50;

    const bool startInDialogue=(variant<0 && seed%6==0);
    if(startInDialogue) {
        s.player={192.f,132.f};
        s.dialogue=true;
        s.enemies[0].collidable=false;
        s.enemies[0].damageable=false;
        s.arrivingBoss=s.enemies[0];
    }

    for(int f=0;f<maxFrames;++f) {
        s.simulationFrame=uint32_t(f);
        auto& b=s.enemies[0];

        if(startInDialogue && f==60) {
            s.dialogue=false;
            s.arrivingBoss.reset();
        }
        if(startInDialogue && f==62) {
            b.collidable=true;
            b.damageable=true;
        }
        const int activeFrame=startInDialogue ? std::max(0,f-62):f;
        const int phase=variant>=0 ? variant:(activeFrame/phaseLen)%5;
        const int pf=variant>=0 ? f:activeFrame%phaseLen;
        s.spell=(phase==0) ? -1:(stage*10+phase);
        s.spellState=(s.spell>=0) ? 1:0;

        if(!s.dialogue && b.collidable) {
            if(stage==5) {
                float tx=192.f+std::sin(activeFrame*0.025f+seed)*108.f;
                float ty=106.f+std::cos(activeFrame*0.031f)*22.f;
                if(phase==4 && pf%95==0) tx=randRange(64.f,320.f);
                b.v={std::clamp((tx-b.p.x)*0.13f,-4.0f,4.0f),std::clamp((ty-b.p.y)*0.13f,-2.2f,2.2f)};
            } else {
                float tx=192.f+std::sin(activeFrame*0.028f+seed)*120.f;
                float ty=102.f+std::sin(activeFrame*0.052f)*26.f;
                if(phase==3 && pf%85==0) tx=randRange(60.f,324.f);
                b.v={std::clamp((tx-b.p.x)*0.15f,-4.4f,4.4f),std::clamp((ty-b.p.y)*0.15f,-2.5f,2.5f)};
            }
            b.p.x=std::clamp(b.p.x+b.v.x,44.f,340.f);
            b.p.y=std::clamp(b.p.y+b.v.y,68.f,156.f);
        }

        if(!s.dialogue && b.collidable && timeStopFreeze==0) {
            if(stage==5) {
                if(phase==0) {
                    // Dense aimed knife fans + rotating rings.
                    if(pf%(extreme ? 11:16)==0) {
                        float aim=std::atan2(s.player.y-b.p.y,s.player.x-b.p.x);
                        int span=extreme ? 6:4;
                        for(int k=-span;k<=span;++k) {
                            float a=aim+k*(extreme ? 0.125f:0.145f)+randRange(-0.02f,0.02f);
                            float spd=3.3f+0.25f*std::abs(k);
                            pushBullet({b.p,{std::cos(a)*spd,std::sin(a)*spd},2.8f,0,2,0},0);
                        }
                    }
                    if(pf%(extreme ? 16:24)==8) {
                        float base=pf*0.05f+seed;
                        int cnt=extreme ? 32:22;
                        for(int k=0;k<cnt;++k) {
                            float a=base+k*(2*kPi/float(cnt));
                            pushBullet({b.p,{std::cos(a)*2.3f,std::sin(a)*2.3f},2.8f,0,2,0},0);
                        }
                    }
                } else if(phase==1) {
                    // Misdirection: heavy curved knife cross-streams.
                    if(pf%(extreme ? 10:18)==0) {
                        float aim=std::atan2(s.player.y-b.p.y,s.player.x-b.p.x);
                        for(int side:{-1,1}) for(int k=0;k<(extreme ? 8:5);++k) {
                            float a=aim+side*(0.16f+k*0.14f);
                            float spd=2.8f+k*0.22f;
                            Bullet bul{b.p,{std::cos(a)*spd,std::sin(a)*spd},2.8f,0,2,uint16_t(0x0020u)};
                            bul.speed=bul.curSpeed=spd; bul.angle=a;
                            bul.angVel=-side*0.019f; bul.speedAcc=0.022f; bul.exDuration=48;
                            pushBullet(bul,3);
                        }
                    }
                    if(extreme && pf%22==11) {
                        float base=pf*0.11f;
                        for(int k=0;k<24;++k) {
                            float a=base+k*(2*kPi/24.f);
                            pushBullet({b.p,{std::cos(a)*2.5f,std::sin(a)*2.5f},2.8f,0,2,0},0);
                        }
                    }
                } else if(phase==2) {
                    // Stop-and-reaim knife walls targeting the LIVE player position!
                    if(pf%(extreme ? 24:40)==0) {
                        float base=randRange(0.f,2*kPi);
                        int cnt=extreme ? 34:24;
                        for(int k=0;k<cnt;++k) {
                            float a=base+k*(2*kPi/float(cnt));
                            float spd=extreme ? 3.2f:2.9f;
                            Bullet bul{b.p,{std::cos(a)*spd,std::sin(a)*spd},2.8f,0,1,uint16_t(0x0080u)};
                            bul.speed=bul.curSpeed=spd; bul.angle=a;
                            bul.exInterval=extreme ? 28:34; bul.exLimit=1; bul.exAngle=0.f;
                            pushBullet(bul,1);
                        }
                    }
                    if(pf%(extreme ? 13:22)==7) {
                        float aim=std::atan2(s.player.y-b.p.y,s.player.x-b.p.x);
                        for(int k=-4;k<=4;++k) {
                            float a=aim+k*0.18f;
                            pushBullet({b.p,{std::cos(a)*3.4f,std::sin(a)*3.4f},2.8f,0,2,0},0);
                        }
                    }
                } else if(phase==3) {
                    // Private Square: time-stop box burst + reaim + bounce!
                    if(pf%(extreme ? 68:90)==15) {
                        timeStopFreeze=20;
                        float aim=std::atan2(s.player.y-b.p.y,s.player.x-b.p.x);
                        for(int ring=0;ring<2;++ring) for(int k=0;k<(extreme ? 28:18);++k) {
                            float a=aim+(ring*0.17f)+k*(2*kPi/float(extreme ? 28:18));
                            float dist=ring ? 78.f:56.f;
                            Vec spawn{std::clamp(b.p.x+std::cos(a)*dist,10.f,374.f),
                                      std::clamp(b.p.y+std::sin(a)*dist,20.f,300.f)};
                            if(std::hypot(spawn.x-s.player.x,spawn.y-s.player.y)<52.f) continue;
                            float spd=2.6f+ring*0.9f;
                            uint16_t fl=ring ? uint16_t(0x0400u):uint16_t(0x0080u);
                            Bullet bul{spawn,{std::cos(a)*spd,std::sin(a)*spd},2.8f,0,2,fl};
                            bul.speed=bul.curSpeed=spd; bul.angle=a;
                            if(ring) bul.exLimit=1;
                            else { bul.exInterval=30; bul.exLimit=1; }
                            pushBullet(bul,4);
                        }
                    }
                    if(pf%(extreme ? 12:18)==0) {
                        float base=pf*0.09f;
                        int cnt=extreme ? 22:14;
                        for(int k=0;k<cnt;++k) {
                            float a=base+k*(2*kPi/float(cnt));
                            pushBullet({b.p,{std::cos(a)*2.7f,std::sin(a)*2.7f},2.8f,0,2,0},0);
                        }
                    }
                } else {
                    // Killing Doll / Eternal Meek: fast dense wall-bouncing knives + aimed center stream.
                    if(pf%(extreme ? 16:26)==0) {
                        float base=pf*0.11f+seed;
                        int cnt=extreme ? 28:16;
                        for(int k=0;k<cnt;++k) {
                            float a=base+k*(2*kPi/float(cnt));
                            Bullet bul{b.p,{std::cos(a)*3.4f,std::sin(a)*3.4f},2.8f,0,2,uint16_t(0x0400u)};
                            bul.speed=bul.curSpeed=3.4f; bul.angle=a; bul.exLimit=1;
                            pushBullet(bul,2);
                        }
                    }
                    if(pf%(extreme ? 9:14)==0) {
                        float aim=std::atan2(s.player.y-b.p.y,s.player.x-b.p.x);
                        for(int k=-3;k<=3;++k) {
                            float a=aim+k*0.16f;
                            pushBullet({b.p,{std::cos(a)*4.2f,std::sin(a)*4.2f},2.8f,0,2,0},0);
                        }
                    }
                }
            } else {
                // Stage 6: Remilia Scarlet
                if(phase==0) {
                    // Non-spell: fast aimed large orbs + dense red rings.
                    if(pf%(extreme ? 13:20)==0) {
                        float aim=std::atan2(s.player.y-b.p.y,s.player.x-b.p.x);
                        int span=extreme ? 4:2;
                        for(int k=-span;k<=span;++k) {
                            float a=aim+k*(extreme ? 0.19f:0.24f);
                            pushBullet({b.p,{std::cos(a)*3.8f,std::sin(a)*3.8f},7.0f,0,2,0},0);
                        }
                    }
                    if(pf%(extreme ? 11:16)==6) {
                        float base=pf*0.07f+seed;
                        int cnt=extreme ? 34:24;
                        for(int k=0;k<cnt;++k) {
                            float a=base+k*(2*kPi/float(cnt));
                            pushBullet({b.p,{std::cos(a)*2.6f,std::sin(a)*2.6f},3.0f,0,2,0},0);
                        }
                    }
                } else if(phase==1) {
                    // Scarlet Shoot: bouncing big spears + dense kunai rings.
                    if(pf%(extreme ? 18:28)==0) {
                        float aim=std::atan2(s.player.y-b.p.y,s.player.x-b.p.x);
                        int span=extreme ? 6:4;
                        for(int k=-span;k<=span;++k) {
                            float a=aim+k*0.18f;
                            Bullet bul{b.p,{std::cos(a)*3.8f,std::sin(a)*3.8f},5.5f,0,2,uint16_t(0x0400u)};
                            bul.speed=bul.curSpeed=3.8f; bul.angle=a; bul.exLimit=1;
                            pushBullet(bul,2);
                        }
                    }
                    if(pf%(extreme ? 12:18)==6) {
                        float base=randRange(0.f,2*kPi);
                        int cnt=extreme ? 28:18;
                        for(int k=0;k<cnt;++k) {
                            float a=base+k*(2*kPi/float(cnt));
                            pushBullet({b.p,{std::cos(a)*2.5f,std::sin(a)*2.5f},2.8f,0,2,0},0);
                        }
                    }
                } else if(phase==2) {
                    // Demon King Cradle: accelerating spirals + dual warning lasers.
                    if(pf%(extreme ? 11:18)==0) {
                        float base=pf*0.13f+seed;
                        int cnt=extreme ? 26:16;
                        for(int k=0;k<cnt;++k) {
                            float a=base+k*(2*kPi/float(cnt));
                            Bullet bul{b.p,{std::cos(a)*2.2f,std::sin(a)*2.2f},4.2f,0,2,uint16_t(0x0010u)};
                            bul.accel={std::cos(a)*0.045f,std::sin(a)*0.045f};
                            bul.exDuration=48;
                            pushBullet(bul,3);
                        }
                    }
                    if(pf%(extreme ? 58:80)==10) {
                        float aim=std::atan2(s.player.y-b.p.y,s.player.x-b.p.x);
                        for(float off:(extreme ? std::vector<float>{-0.28f,0.28f}:std::vector<float>{0.f})) {
                            Laser l{};
                            l.origin=b.p; l.angle=aim+off; l.start=20; l.end=l.maxLength=520;
                            l.width=extreme ? 28:26; l.phase=0; l.timer=0; l.startTime=22; l.duration=34;
                            s.lasers.push_back(l);
                        }
                    }
                } else if(phase==3) {
                    // Young Demon Lord: dense overlapping large orbs + aimed re-aim kunai.
                    if(pf%(extreme ? 16:24)==0) {
                        float base=pf*0.09f+seed;
                        int cnt=extreme ? 28:20;
                        for(int k=0;k<cnt;++k) {
                            float a=base+k*(2*kPi/float(cnt));
                            pushBullet({b.p,{std::cos(a)*2.7f,std::sin(a)*2.7f},6.0f,0,2,0},0);
                        }
                    }
                    if(pf%(extreme ? 28:46)==16) {
                        float aim=std::atan2(s.player.y-b.p.y,s.player.x-b.p.x);
                        for(int k=-4;k<=4;++k) {
                            float a=aim+k*0.21f;
                            Bullet bul{b.p,{std::cos(a)*3.4f,std::sin(a)*3.4f},2.8f,0,1,uint16_t(0x0080u)};
                            bul.speed=bul.curSpeed=3.4f; bul.angle=a;
                            bul.exInterval=24; bul.exLimit=1;
                            pushBullet(bul,1);
                        }
                    }
                } else {
                    // Scarlet Gensokyo: dense curved petals + dual rotating lasers.
                    if(pf%(extreme ? 9:14)==0) {
                        float base=pf*0.17f+seed;
                        int cnt=extreme ? 26:18;
                        for(int k=0;k<cnt;++k) {
                            float a=base+k*(2*kPi/float(cnt));
                            Bullet bul{b.p,{std::cos(a)*2.4f,std::sin(a)*2.4f},3.4f,0,2,uint16_t(0x0020u)};
                            bul.speed=bul.curSpeed=2.4f; bul.angle=a;
                            bul.angVel=(pf%18==0 ? 0.015f:-0.015f); bul.speedAcc=0.018f; bul.exDuration=42;
                            pushBullet(bul,3);
                        }
                    }
                    if(pf%(extreme ? 78:110)==5) {
                        for(int sgn:{-1,1}) {
                            Laser l{};
                            l.origin=b.p; l.angle=1.5707963f-sgn*0.52f;
                            l.turn=sgn*0.016f;
                            l.start=20; l.end=l.maxLength=520;
                            l.width=24; l.phase=0; l.timer=0; l.startTime=22; l.duration=50;
                            s.lasers.push_back(l);
                            if(!extreme) break;
                        }
                    }
                }
            }
        }
        res.peakBullets=std::max(res.peakBullets,int(s.bullets.size()));

        if(timeStopFreeze>0) {
            --timeStopFreeze;
            pilot.suspend(false);
            lastDir={}; lastFocus=false;
            res.frames=f+1;
            continue;
        }
        const bool skipPoll=extreme && f>0 && ((f+seed)%17==0);
        if(!skipPoll) {
            auto start=std::chrono::steady_clock::now();
            auto obs=obstacles(s.bullets,s.enemies);
            auto decision=pilot.decide(s,obs,f/60.,scoreMode,false,false,false,rage,oneCC);
            timings.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count());
            lastDir=decision.direction;
            lastFocus=decision.focus;
            lastSafe=decision.safeFrames;
        }
        Vec before=s.player;
        Vec move=velocity(lastDir,lastFocus ? s.slow:s.fast);
        s.player={std::clamp(before.x+move.x,8.f,376.f),std::clamp(before.y+move.y,16.f,432.f)};
        if(s.player.x<24 || s.player.x>360 || s.player.y>416) res.cornered=true;


        bool laserHit=laserClearance(before,s.player,s.radius,s.lasers,0)<=0;
        for(auto& l:s.lasers) {
            l.angle+=l.turn;
            ++l.timer;
            if(l.phase==0 && l.timer>=l.startTime) { l.phase=1; l.timer=0; }
            else if(l.phase==1 && l.timer>l.duration) l.phase=2;
        }
        std::erase_if(s.lasers,[](const auto& l){ return l.phase==2; });

        bool bulletHit=false; uint8_t hitTag=0;
        size_t write=0;
        for(size_t i=0;i<s.bullets.size();++i) {
            Bullet prev=s.bullets[i];
            Bullet next=stepBullet(prev,s.player);
            if(prev.state==1 && pointSegmentDistance({},subtract(prev.p,before),subtract(next.p,s.player))<=s.radius+prev.radius) {
                bulletHit=true; hitTag=tags[i];
            }
            if(next.p.x>=-48 && next.p.x<=432 && next.p.y>=-64 && next.p.y<=480) {
                s.bullets[write]=next;
                tags[write]=tags[i];
                ++write;
            }
        }
        s.bullets.resize(write);
        tags.resize(write);

        bool bodyHit=b.collidable &&
            std::abs(b.p.x-s.player.x)<=b.size.x/3.f+s.radius &&
            std::abs(b.p.y-s.player.y)<=b.size.y/3.f+s.radius;

        if(f>=invulnUntil && (bulletHit || laserHit || bodyHit)) {
            ++res.hits;
            if(res.firstHitFrame<0) {
                res.firstHitFrame=f; res.firstHitPhase=phase;
                res.firstHitPlayer=s.player; res.firstHitSafeFrames=lastSafe;
                res.firstHitBullets=int(s.bullets.size());
            }
            if(bulletHit) {
                ++res.bulletHits;
                if(hitTag==1) ++res.reaimHits;
                else if(hitTag==2) ++res.bounceHits;
                else if(hitTag==3) ++res.curveHits;
                else if(hitTag==4) ++res.burstHits;
            }
            if(laserHit) ++res.laserHits;
            if(bodyHit) ++res.bodyHits;
            invulnUntil=f+90;
        }

        if(f%2==0 && (!s.dialogue || pilot.entry.canFire(s,f/60.,oneCC))) {
            playerShots.push_back({s.player,lastFocus ? 6.f:4.f});
        }
        for(auto& ps:playerShots) {
            float prevY=ps.first.y;
            ps.first.y-=18.f;
            if(b.damageable && b.p.y+b.size.y*.5f>=ps.first.y && b.p.y-b.size.y*.5f<=prevY &&
               std::abs(b.p.x-ps.first.x)<=b.size.x*.5f+(lastFocus ? 14.f:28.f)) {
                b.life-=int(ps.second);
                ps.first.y=-50;
            }
        }
        std::erase_if(playerShots,[](const auto& ps){ return ps.first.y<-16; });
        res.frames=f+1;
        res.bossEndHP=std::max(0,b.life);
        if(variant<0 && b.life<=0) { res.killed=true; break; }
    }
    return res;
}

int main(int argc,char** argv) {
    int n=argc>1 ? std::atoi(argv[1]):18;
    bool rage=argc>2 && std::atoi(argv[2])!=0;
    bool oneCC=argc>3 && std::atoi(argv[3])!=0;
    bool extreme=argc>4 && std::atoi(argv[4])!=0;
    int variant=argc>5 ? std::atoi(argv[5]):-1;
    std::vector<double> timings;
    for(int stage:{5,6}) {
        int totalHits=0,bHits=0,lHits=0,bodyHits=0,reaim=0,bounce=0,curve=0,burst=0,kills=0,clean=0,corner=0;
        int totalFrames=0,peakB=0;
        for(int seed=1;seed<=n;++seed) {
            auto r=simulateBoss(stage,seed,true,rage,oneCC,extreme,timings,variant);
            totalHits+=r.hits; bHits+=r.bulletHits; lHits+=r.laserHits; bodyHits+=r.bodyHits;
            reaim+=r.reaimHits; bounce+=r.bounceHits; curve+=r.curveHits; burst+=r.burstHits;
            kills+=r.killed; clean+=(r.hits==0); corner+=r.cornered;
            totalFrames+=r.frames; peakB=std::max(peakB,r.peakBullets);
            if(r.hits>0) {
                std::cout<<"  HIT stage="<<stage<<" seed="<<seed<<" phase="<<r.firstHitPhase
                    <<" f="<<r.firstHitFrame<<" b="<<r.firstHitBullets
                    <<" p=("<<r.firstHitPlayer.x<<','<<r.firstHitPlayer.y<<")"
                    <<" safe="<<r.firstHitSafeFrames<<" hits="<<r.hits
                    <<" (b="<<r.bulletHits<<" l="<<r.laserHits<<" body="<<r.bodyHits
                    <<" reaim="<<r.reaimHits<<" bounce="<<r.bounceHits<<" curve="<<r.curveHits<<" burst="<<r.burstHits<<")\n";
            }
        }
        std::cout<<"Stage "<<stage<<" ("<<(rage ? "RAGE":"SCORE")<<(oneCC ? "+1CC":"")<<(extreme ? " EXTREME":"")
            <<") n="<<n<<" clean="<<clean<<'/'<<n<<" killed="<<kills<<'/'<<n
            <<" hits="<<totalHits<<" (bullet="<<bHits<<" laser="<<lHits<<" body="<<bodyHits
            <<" reaim="<<reaim<<" bounce="<<bounce<<" curve="<<curve<<" burst="<<burst<<")"
            <<" corner="<<corner<<" peakB="<<peakB<<" avgFrames="<<double(totalFrames)/n<<'\n';
    }
    if(!timings.empty()) {
        std::sort(timings.begin(),timings.end());
        std::cout<<"timing us "<<timings.size()<<" decisions p50="<<timings[timings.size()/2]
            <<" p95="<<timings[timings.size()*95/100]<<" p99="<<timings[timings.size()*99/100]<<'\n';
    }
}
