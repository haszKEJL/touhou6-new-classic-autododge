// Frozen Scarlet Assist 2.6.0 engine for local replay comparison.
#pragma once
#include "planner.hpp"
#include <array>
#include <optional>

namespace scoring {
inline int powerGain(int type) {
    return type==4 ? 128:type==2 ? 8:type==0 ? 1:0;
}

// New Classic reads the integer Y of the item, not the player. All five
// levels have a discontinuity at the auto-collect line.
inline int bluePoints(int level,float itemY) {
    const int y=int(std::clamp(itemY,0.f,464.f));
    switch(level) {
        case 0: case 1:return y<128 ? 100000:(728-y)*100;
        case 2:return y<128 ? 150000:123040-180*y;
        case 3:return y<128 ? 200000:184560-270*y;
        case 4:return y<128 ? 300000:(628-y)*400;
        default:return 0;
    }
}
inline int lunaticPoints(float itemY) { return bluePoints(3,itemY); }
struct Rules {
    bool lunatic=false, spell=false;
    static constexpr int lunaticLevel=3;
    int level=-1;
    static Rules forGame(bool enabled,int level,bool activeSpell) {
        return {enabled && level==lunaticLevel,activeSpell,enabled && level>=0 && level<=4 ? level:-1};
    }
    float holdY() const { return lunatic || level==4 ? 100.f:112.f; }
    // Include the known power component of the per-item stage bonus.
    // The full stage bonus also depends on starting lives, stage and graze.
    float value(int type,float y,int power) const {
        if(type==5) return 3000;
        if(type==3) return 1500;
        if(type==1) {
            constexpr float factor[]={.05f,.1f,.12f,.15f,.2f};
            int tier=lunatic ? lunaticLevel:level;
            if(tier>=0 && tier<=4) return bluePoints(tier,y)*.001f+factor[tier]*power;
            return 105+155*std::clamp((440-y)/312.f,0.f,1.f);
        }
        if(!redPower(type)) return 0;
        if(power>=128) return lunatic || level>=0 ? 51.2f:80.f;
        if(type==4) return 650;
        if(power+(type==2 ? 8:1)>=128) return 390;
        return type==2 ? 280.f:90.f;
    }
};
// A normal drop accelerates after each step. The 16-wide item intersects
// a 24-wide player pickup box. Leave two units of slack when intercepting.
inline constexpr float grab=8+12, gravity=.03f, terminal=3;
inline bool available(const Item& item) {
    return !item.homing && item.type>=0 && item.type<6 && item.p.x>=0 && item.p.x<=384 &&
           item.p.y>=-32 && item.p.y<432+grab;
}
inline Vec position(const Item& item,float t) {
    float v=std::clamp(item.v.y,-2.2f,terminal);
    float n=std::min(t,std::ceil((terminal-v)/gravity));
    return {item.p.x+item.v.x*t,item.p.y+n*(v+.5f*gravity*(n-1))+terminal*(t-n)};
}
inline float expires(const Item& item,float edge=432+grab) {
    float v=std::clamp(item.v.y,-2.2f,terminal);
    float n=std::ceil((terminal-v)/gravity);
    float distance=edge-item.p.y;
    float accelerated=n*(v+.5f*gravity*(n-1));
    if(distance>=accelerated) return n+(distance-accelerated)/terminal;
    float b=v-.5f*gravity;
    return (std::sqrt(std::max(0.f,b*b+2*gravity*distance))-b)/gravity;
}
inline float catchTime(Vec player,float speed,const Item& item,float limit=240) {
    constexpr float reach=grab-2;
    float t=1;
    // Skip only frames that cannot close the remaining distance even at
    // maximum relative speed. Keyboard motion combines axes and diagonals.
    while(t<limit) {
        Vec at=position(item,t);
        if(at.y>432+reach && item.v.y+gravity*t>=0) break;
        float dx=std::max(0.f,std::abs(at.x-player.x)-reach);
        float dy=std::max(0.f,std::abs(at.y-player.y)-reach);
        float gap=std::max(dx,dy)+.41421356f*std::min(dx,dy)-speed*t;
        if(gap<=0 && at.y>=16-reach && at.x>=8-reach && at.x<=376+reach && at.y<=432+reach) return t;
        t+=std::max(1.f,std::ceil(gap/(speed+3.1f+std::abs(item.v.x))));
    }
    return 10000;
}
inline std::optional<Vec> pickup(Vec player,float speed,const std::vector<Item>& items,int power,
                                 const Enemy* enemy=nullptr,Rules rules={},bool rage=false) {
    struct Catch { const Item* item; Vec target; float time,priority; };
    std::vector<Catch> candidates;
    speed=std::max(1.f,speed);
    for(const auto& item:items) {
        if(!available(item)) continue;
        float time=catchTime(player,speed,item);
        if(time>=10000 || time>=expires(item)) continue;
        Vec at=position(item,time);
        Vec target{std::clamp(at.x,8.f,376.f),std::clamp(at.y,16.f,432.f)};
        float val=rules.value(item.type,at.y,power);
        if(rage && power<128 && redPower(item.type)) {
            int gain=std::min(128-power,powerGain(item.type));
            val+=gain*18.f+(power+gain>=128 ? 420.f:0.f);
        }
        float priority=val-(rage ? 4.2f:3.f)*time;
        // A long detour must not make an item look more urgent each tick.
        if(item.type==1) priority+=(rage ? 150.f:100.f)*std::clamp(1-expires(item)/32,0.f,1.f);
        if(rage && power<128 && redPower(item.type)) priority+=120.f*std::clamp(1-expires(item)/32,0.f,1.f);
        if(enemy) {
            float hitHalf=std::max(24.f,enemy->size.x*.5f+12.f);
            float offLane=std::max(0.f,std::abs(enemy->p.x-target.x)-hitHalf);
            bool urgentRare=(item.type==5 || item.type==3 || (item.type==4 && power<128));
            if(!urgentRare && offLane>0) continue;
            if((rules.lunatic || rage) && rules.spell && enemy->boss && !urgentRare && target.y<player.y-28) continue;
            if(rage && enemy->boss && !urgentRare && item.type==1 && offLane>0) continue;
            priority-=offLane*(enemy->boss ? (rage ? 1.4f:.65f):.45f);
            if(redPower(item.type) && priority<0) continue;
        }
        candidates.push_back({&item,target,time,priority});
    }
    if(candidates.empty()) return std::nullopt;
    // Compare short chains of interceptions, not just current drop density.
    // Bound the lookahead even when hundreds of items appear at once.
    const auto limit=std::min<size_t>(rage ? 24:16,candidates.size());
    std::partial_sort(candidates.begin(),candidates.begin()+limit,candidates.end(),
        [](const Catch& a,const Catch& b){return a.priority>b.priority;});
    std::optional<Vec> best;
    float score=-std::numeric_limits<float>::infinity();
    auto stepValue=[&](const Item& item,Vec pos,float t,int curPower) {
        float v=rules.value(item.type,pos.y,curPower);
        if(rage && curPower<128 && redPower(item.type)) {
            int gain=std::min(128-curPower,powerGain(item.type));
            v+=gain*18.f+(curPower+gain>=128 ? 420.f:0.f);
        }
        return std::min(rage ? 600.f:260.f,v)*(1.f-t/(rage ? 42.f:28.f));
    };
    if(!rage) {
        for(size_t i=0;i<limit;++i) {
            const auto& first=candidates[i];
            float chain=0;
            for(size_t j=0;j<limit;++j) {
                const auto& next=candidates[j];
                if(first.item==next.item || expires(*next.item)<=first.time) continue;
                Item later=*next.item;
                later.p=position(later,first.time);
                later.v.y=std::min(terminal,later.v.y+gravity*first.time);
                float dt=catchTime(first.target,speed,later,28);
                if(dt>=28 || dt>=expires(later)) continue;
                chain=std::max(chain,stepValue(later,position(later,dt),dt,power));
            }
            float rank=first.priority+.65f*chain;
            if(rank>score) {score=rank;best=first.target;}
        }
        return best;
    }
    // RAGE: optimize up to 3 sequential pickups (beam of depth 3) using exact
    // falling kinematics and live power projection along each chain.
    const size_t firstLimit=std::min<size_t>(16,limit);
    for(size_t i=0;i<firstLimit;++i) {
        const auto& first=candidates[i];
        int p1=std::min(128,power+powerGain(first.item->type));
        float chainBest=0;
        for(size_t j=0;j<limit;++j) {
            const auto& second=candidates[j];
            if(first.item==second.item || expires(*second.item)<=first.time) continue;
            Item later2=*second.item;
            later2.p=position(later2,first.time);
            later2.v.y=std::min(terminal,later2.v.y+gravity*first.time);
            float dt2=catchTime(first.target,speed,later2,42);
            if(dt2>=42 || dt2>=expires(later2)) continue;
            Vec at2=position(later2,dt2);
            Vec clamped2{std::clamp(at2.x,8.f,376.f),std::clamp(at2.y,16.f,432.f)};
            float v2=stepValue(later2,at2,dt2,p1);
            int p2=std::min(128,p1+powerGain(second.item->type));
            float t2=first.time+dt2;
            float v3Best=0;
            for(size_t k=0;k<limit;++k) {
                if(k==i || k==j) continue;
                const auto& third=candidates[k];
                if(expires(*third.item)<=t2) continue;
                Item later3=*third.item;
                later3.p=position(later3,t2);
                later3.v.y=std::min(terminal,later3.v.y+gravity*t2);
                float dt3=catchTime(clamped2,speed,later3,32);
                if(dt3>=32 || dt3>=expires(later3)) continue;
                v3Best=std::max(v3Best,stepValue(later3,position(later3,dt3),dt3,p2));
            }
            chainBest=std::max(chainBest,v2+.55f*v3Best);
        }
        float rank=first.priority+.78f*chainBest;
        if(rank>score) {score=rank;best=first.target;}
    }
    return best;
}

// Arrow keys combine diagonal and straight segments. Euclidean distance
// underestimates travel time on a slanted ascent.
inline float travelTime(Vec a,Vec b,float speed) {
    float x=std::abs(a.x-b.x),y=std::abs(a.y-b.y);
    return (std::max(x,y)+.41421356f*std::min(x,y))/std::max(speed,1.f);
}

// A nominal diagonal ascent is checked for relative bullet motion
// and warning-beam activation. It is rechecked during play;
// the shared movement planner still checks the actual route it sends.
inline bool pathClear(Vec player,Vec goal,float speed,float radius,
                      const std::vector<Bullet>& threats,const std::vector<Laser>& lasers,int hold=0) {
    int travel=int(std::ceil(travelTime(player,goal,speed)));
    if(travel>120) return false;
    // Linear relative motion needs just one segment per leg, even when
    // hundreds of bullets block the path. Lasers still rotate frame by frame.
    for(const auto& b:threats) {
        auto relative=[&](int f,Vec at){return Vec{b.p.x+b.v.x*f-at.x,b.p.y+b.v.y*f-at.y};};
        Vec end=relative(travel,goal);
        float gap=b.radius+radius+8;
        if(pointSegmentDistance({},relative(0,player),end)<=gap ||
           (hold && pointSegmentDistance({},end,relative(travel+hold,goal))<=gap)) return false;
    }
    if(lasers.empty()) return true;
    Vec at=player;
    for(int frame=0;frame<travel+hold;++frame) {
        float fraction=travel ? std::min(1.f,float(frame+1)/travel):1.f;
        Vec next{player.x+(goal.x-player.x)*fraction,player.y+(goal.y-player.y)*fraction};
        if(laserClearance(at,next,radius+8,lasers,float(frame))<=0) return false;
        at=next;
    }
    return true;
}
// Estimate the batch that will still be on screen at the collection line.
// Crossing blue drops too early sacrifices their height bonus, so a modest
// sidestep can be worth more than a perfectly vertical climb.
inline float batchValue(Vec p,Vec goal,float speed,int power,const std::vector<Item>& items,Rules rules) {
    float time=travelTime(p,goal,speed);
    float crossing=time*std::clamp((p.y-126)/std::max(1.f,p.y-goal.y),0.f,1.f);
    // A small lateral offset still starts with straight up on eight-way controls.
    bool straight=std::abs(p.x-goal.x)<.4142f*(p.y-goal.y);
    float total=0;
    for(const auto& item:items) {
        if(!available(item) || expires(item,464)<=crossing+1) continue;
        float height=rules.holdY();
        if(item.type==1) {
            Vec start=subtract(item.p,p),delta=subtract(subtract(position(item,time),goal),start);
            float t=std::clamp(-dot(start,delta)/std::max(.01f,dot(delta,delta)),0.f,1.f);
            if((std::abs(start.x+t*delta.x)<=grab+3 && std::abs(start.y+t*delta.y)<=grab+3) ||
               (straight && std::abs(start.x+item.v.x*time*t)<=grab && start.y<0))
                height=position(item,t*time).y;
        }
        total+=rules.value(item.type,height,power);
    }
    return total;
}
struct Sweep {
    enum class Phase { Idle, Ascend, Gather };
    Phase phase=Phase::Idle;
    Vec goal{};
    std::optional<Vec> rescue;
    double ready=0,gatheredAt=0;
    float bestY=0;
    double progressAt=0;
    void cancel() {phase=Phase::Idle;rescue.reset();}
    bool update(double now,Vec p,float speed,float radius,const std::vector<Item>& items,
                const std::vector<Enemy>& enemies,const std::vector<Bullet>& threats,const std::vector<Laser>& lasers,
                int power=128,Rules rules={},bool rage=false) {
        int count=0,points=0,powerValue=0;
        rescue.reset();
        bool homingPoints=false,homingPower=false,rareInBatch=false;
        speed=std::max(1.f,speed);
        float ascent=std::max(0.f,p.y-126)/speed;
        float rescueValue=0,afterRescue=0;
        Vec lowTarget{};
        float itemCentroidX=0, itemWeight=0;
        float batchPts=0;
        for(const auto& item:items) {
            if(item.type==1 && item.homing) homingPoints=true;
            if(redPower(item.type) && item.homing) homingPower=true;
            if(!available(item)) continue;
            bool rare=item.type==3 || item.type==5;
            float lifetime=expires(item,464);
            if(lifetime<=ascent+1 && item.p.y>=p.y-grab) {
                float t=catchTime(p,speed,item);
                if(t<lifetime) {
                    Vec at=position(item,t);
                    float worth=rules.value(item.type,at.y,power);
                    float arrival=t+std::max(0.f,at.y-126)/speed+2;
                    if(worth>rescueValue || (worth==rescueValue && arrival<afterRescue)) {
                        rescueValue=worth;
                        lowTarget={std::clamp(at.x,8.f,376.f),std::clamp(at.y,16.f,432.f)};
                        afterRescue=arrival;
                    }
                }
            }
            if(lifetime<=ascent+1) continue;
            ++count;
            if(item.type==1) ++points;
            if(redPower(item.type)) powerValue+=item.type==4 ? 128:item.type==2 ? 8:1;
            float w=rules.value(item.type,rules.holdY(),power);
            batchPts+=w;
            itemCentroidX+=item.p.x*w;
            itemWeight+=w;
            rareInBatch=rareInBatch || rare;
        }
        if(rules.lunatic && rules.spell && !rareInBatch) {cancel();return false;}
        if(rage && rules.spell && !rareInBatch && !(power<128 && powerValue>=8)) {cancel();return false;}
        auto holdClear=[&](Vec& hold) {
            if(pathClear(p,hold,speed,radius,threats,lasers,rage ? 18:24)) return true;
            if(!(rules.lunatic || rage) || (!homingPoints && !homingPower)) return false;
            // Sidestep above the collection line while the batch is flying
            // in. A short hold is fine when the lane is changing every tick.
            for(int wait:{24,8}) for(float dx:{0.f,-32.f,32.f,-64.f,64.f}) {
                Vec side{p.x+dx,rules.holdY()};
                if(side.x<24 || side.x>360 || !pathClear(p,side,speed,radius,threats,lasers,wait)) continue;
                hold=side;return true;
            }
            return false;
        };
        if(phase==Phase::Gather) {
            // In RAGE, stop lingering above POC as soon as nothing needs high height bonus.
            const bool needHold=rage && power<128 && !points && !homingPoints
                ? false
                : (homingPoints || points || now-gatheredAt<=.15);
            if(!needHold) {
                cancel();return false;
            }
            if(now-gatheredAt>(rage ? 2.0:3.0) || !holdClear(goal)) {
                cancel();ready=now+(rage ? .15:.25);return false;
            }
            return true;
        }
        if(p.y<128 && (count || homingPoints) && now>=ready) {
            if(rage && !homingPoints && !points && power<128) { cancel(); return false; }
            Vec hold{p.x,std::min(p.y,rules.holdY())};
            if(!holdClear(hold)) {
                cancel();ready=now+(rage ? .15:.25);return false;
            }
            phase=Phase::Gather;goal=hold;gatheredAt=now;return true;
        }
        if(!count) {cancel();return false;}
        if(rescueValue>0) {
            float lost=0;
            for(const auto& item:items) if(available(item) && expires(item,464)>ascent+1 && expires(item,464)<=afterRescue+2)
                lost+=rules.value(item.type,rules.holdY(),power);
            if(rescueValue>=lost && pathClear(p,lowTarget,speed,radius,threats,lasers)) {
                cancel();rescue=lowTarget;return false;
            }
        }
        if(phase!=Phase::Ascend || p.y<=bestY-12 || now<progressAt) {bestY=p.y;progressAt=now;}
        else if((rules.lunatic || rage) && now-progressAt>(rage ? .35:.45)) {
            // A gap never opened. Spend the remaining time on reachable drops.
            cancel();ready=now+(rage ? .45:.65);return false;
        }
        if(phase==Phase::Ascend && batchValue(p,goal,speed,power,items,rules)>0 &&
           pathClear(p,goal,speed,radius,threats,lasers,rage ? 8:12)) return true;
        // If a committed column closes, check the other lanes this tick.
        cancel();
        const Enemy* enemy=nullptr;
        float minSlack=1e9f;
        for(const auto& e:enemies) if(e.damageable && e.life>0 && e.p.x>=0 && e.p.x<=384 && e.p.y>=0 && e.p.y<=404) {
            if(!enemy || std::abs(e.p.x-p.x)<std::abs(enemy->p.x-p.x)) enemy=&e;
            if(!e.boss) {
                float exit=1000.f;
                if(e.v.x<-.15f) exit=std::min(exit,e.p.x/-e.v.x);
                if(e.v.x>.15f) exit=std::min(exit,(384-e.p.x)/e.v.x);
                if(e.v.y<-.15f) exit=std::min(exit,e.p.y/-e.v.y);
                if(e.v.y>.15f) exit=std::min(exit,(404-e.p.y)/e.v.y);
                minSlack=std::min(minSlack,exit);
            }
        }
        bool rageOpportunistic=false;
        if(rage && enemy && !rareInBatch && !rules.spell && !enemy->boss && lasEmptyOrSafe(lasers)) {
            const float roundTrip=2.f*ascent+16.f;
            const bool urgentPower=power<128 && (powerValue>=8 || power+powerValue>=128);
            const bool hugePoints=points>=4 && batchPts>=450.f;
            if((urgentPower || hugePoints) && p.y<260 && minSlack>roundTrip+28.f)
                rageOpportunistic=true;
        }
        if(enemy && !rareInBatch && !rageOpportunistic) { cancel(); return false; }
        bool worthwhile=rareInBatch || points>0 || count>=3 || powerValue>=8 || (rage && power<128 && powerValue>=2);
        if(now<ready || !worthwhile) return false;
        const float centroid=itemWeight>0 ? std::clamp(itemCentroidX/itemWeight,24.f,360.f):p.x;
        std::array<float,13> columns{{p.x,centroid,p.x-36,p.x+36,p.x-72,p.x+72,p.x-112,p.x+112,p.x-168,p.x+168,enemy ? enemy->p.x:p.x,88.f,296.f}};
        const size_t colCount=rage ? columns.size():8;
        if(!rage) columns={p.x,p.x-48,p.x+48,p.x-112,p.x+112,p.x-168,p.x+168,enemy ? enemy->p.x:p.x,p.x,p.x,p.x,p.x,p.x};
        float best=std::numeric_limits<float>::infinity();
        for(size_t ci=0;ci<colCount;++ci) {
            float column=columns[ci];
            Vec candidate{std::clamp(column,24.f,360.f),rules.holdY()};
            float batch=batchValue(p,candidate,speed,power,items,rules);
            if(batch<=0) continue;
            float travel=travelTime(p,candidate,speed);
            float cost=(rage ? 1.8f:2.f)*travel-batch;
            if(rage && power<128) cost-=float(std::min(128-power,powerValue))*6.f;
            if(enemy && enemy->p.y<112) cost+=(rage ? .55f:.35f)*std::abs(candidate.x-enemy->p.x);
            if(cost<best && pathClear(p,candidate,speed,radius,threats,lasers,rage ? 8:12)) {best=cost;goal=candidate;}
        }
        if(!std::isfinite(best) && (rules.lunatic || rage) && !rules.spell && (points>=2 || (rage && power<128 && powerValue>=8)) && threats.size()>=24) {
            // Straight columns often all fail in a moving curtain. Look for
            // an open landing and let the 50-frame search weave towards it.
            // Never route through a laser or a predicted enemy spawn lane.
            for(size_t ci=0;ci<colCount;++ci) {
                float column=columns[ci];
                Vec landing{std::clamp(column,36.f,348.f),rules.holdY()};
                float travel=travelTime(p,landing,speed);
                if(travel>120 || !pathClear(p,landing,speed,radius,{},lasers,rage ? 8:12)) continue;
                bool open=true;
                for(const auto& e:enemies) if(e.life>0 && std::abs(e.p.x-landing.x)<48 &&
                    e.p.y<landing.y+48 && e.p.y>landing.y-80) {open=false;break;}
                if(!open) continue;
                for(const auto& b:threats) {
                    Vec rel{b.p.x+b.v.x*travel-landing.x,b.p.y+b.v.y*travel-landing.y};
                    float gap=b.radius+radius+6;
                    if(dot(rel,rel)<gap*gap) {open=false;break;}
                }
                if(!open) continue;
                float batch=batchValue(p,landing,speed,power,items,rules);
                float cost=2*travel-batch;
                if(batch>0 && cost<best) {best=cost;goal=landing;}
            }
        }
        if(!std::isfinite(best)) return false;
        phase=Phase::Ascend;return true;
    }
    static bool lasEmptyOrSafe(const std::vector<Laser>& lasers) {
        for(const auto& l:lasers) if(l.phase!=2) return false;
        return true;
    }
};
} // namespace scoring
