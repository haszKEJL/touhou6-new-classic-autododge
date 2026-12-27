// Frozen Scarlet Assist 2.6.0 engine for local replay comparison.
#pragma once
#include "planner.hpp"
#include "scoring.hpp"
#include <optional>

struct Toggle {
    bool enabled=false, previous=false;
    bool update(bool down) {
        bool changed=down && !previous;
        if(changed) enabled=!enabled;
        previous=down;
        return changed;
    }
};
enum class Objective { Manual, Collect, Attack, Wait, Sweep, Survive, Extra, Retreat };
struct Intent { Direction direction; Objective objective=Objective::Manual; std::optional<Vec> target{}; };
inline const char* objectiveName(Objective objective) {
    switch(objective) {
    case Objective::Retreat:return "boss-entry";
    case Objective::Extra:return "extra-pattern";
    case Objective::Survive:return "survive-sweep";
    case Objective::Sweep:return "auto-collect";
    case Objective::Collect:return "collect";
    case Objective::Attack:return "attack";
    case Objective::Wait:return "position";
    default:return "manual";
    }
}
inline Direction toward(Vec player,Vec target,float speed,float deadzone=6) {
    float tolerance=std::max(deadzone,speed*1.1f);
    auto axis=[tolerance](float delta) { return delta>tolerance ? 1 : delta<-tolerance ? -1 : 0; };
    return {axis(target.x-player.x),axis(target.y-player.y)};
}
struct AttackPlan {
    const Enemy* enemy=nullptr;
    Vec aim{};
    bool urgent=false;
    int count=0;
    float spread=0;
};
inline AttackPlan planAttack(Vec player,float speed,const std::vector<Enemy>& enemies,int power=128,
                             const Enemy* locked=nullptr,bool rage=false) {
    AttackPlan plan;
    float best=1e9f,minX=384,maxX=0;
    speed=std::max(speed,1.f);
    const float dps=1.6f+float(power)/64.f;
    for(const auto& e:enemies) {
        if(!e.damageable || e.life<=0 || e.p.x<0 || e.p.x>384 || e.p.y<0 || e.p.y>404) continue;
        ++plan.count;
        if(!e.boss) { minX=std::min(minX,e.p.x); maxX=std::max(maxX,e.p.x); }
        float exit=1000;
        if(e.v.x<-.15f) exit=std::min(exit,e.p.x/-e.v.x);
        if(e.v.x>.15f) exit=std::min(exit,(384-e.p.x)/e.v.x);
        if(e.v.y<-.15f) exit=std::min(exit,e.p.y/-e.v.y);
        if(e.v.y>.15f) exit=std::min(exit,(404-e.p.y)/e.v.y);
        // Estimate the first possible hit. Include shot flight *and* the
        // time needed to move under an enemy still crossing the screen.
        float flight=std::clamp((player.y-e.p.y)/std::max(8.f,(e.boss ? 22.f:20.f)+e.v.y),1.f,24.f);
        float half=std::clamp(e.size.x*.5f+3.f,8.f,24.f);
        float dx=e.p.x+e.v.x*flight-player.x;
        float closing=speed-(dx<0 ? -e.v.x:e.v.x);
        float move=std::max(0.f,std::abs(dx)-half)/std::max(.25f,closing);
        move=std::max(move,(e.p.y+32-player.y)/std::max(.25f,speed-e.v.y));
        float aimX=std::clamp(e.p.x+e.v.x*(flight+std::min(move,18.f)),12.f,372.f);
        float ttk=rage && !e.boss ? std::max(1.f,float(e.life)/dps):0.f;
        float slack=exit-flight-move;
        float killSlack=slack-ttk;
        bool lined=std::abs(dx)<=half && player.y>e.p.y+16;
        // Score in approximate frames. Do not bounce between crossing lanes
        // or chase a departing enemy our shots cannot finish in time.
        float cost=move+(rage ? std::min(16.f,ttk*.85f):std::min(16.f,e.life*.24f));
        if(!e.boss && (rage ? killSlack<0.f:slack<0.f)) cost+=500;
        else if(!e.boss) cost-=rage
            ? std::clamp((148.f-exit)*1.75f,0.f,110.f)
            : std::clamp((145.f-exit)*1.7f,0.f,105.f);
        // Start on the outgoing flank. Waiting for a near-edge target to
        // become urgent leaves too little time to cross back through a wave.
        if(!e.boss && (rage ? killSlack>=0.f:slack>=0.f) && ((e.p.x<80 && e.v.x<-.2f) || (e.p.x>304 && e.v.x>.2f)))
            cost-=std::clamp((rage ? 72.f:69.f)-(rage ? .15f:.14f)*exit,0.f,rage ? 54.f:50.f);
        if(lined) cost-=e.boss ? (rage ? 10.f:6.f):(rage ? 24.f:22.f);
        if(&e==locked) cost-=e.boss ? 4.f:(rage ? 24.f:20.f);
        if(e.boss) cost+=rage ? 12.f:9.f;
        if(e.itemDrop==5) cost-=rage ? 50.f:38.f;
        if(rage && e.itemDrop==3) cost-=24.f;
        if(power<128 && redPower(e.itemDrop)) {
            cost-=rage
                ? (e.itemDrop==4 ? 36.f:e.itemDrop==2 ? 12.f:4.f)
                : (e.itemDrop==4 ? 24.f:e.itemDrop==2 ? 8.f:3.f);
        } else if(rage && e.itemDrop==1) {
            cost-=3.f;
        }
        if(cost<best) {
            best=cost; plan.enemy=&e; plan.aim={aimX,e.p.y};
            plan.urgent=!e.boss && (slack<100 || !lined);
        }
    }
    plan.spread=std::max(0.f,maxX-minX);
    return plan;
}
inline const Enemy* attackTarget(Vec player,const std::vector<Enemy>& enemies) {
    return planAttack(player,4.f,enemies).enemy;
}
inline bool valuable(int type) { return type==3 || type==5; }
inline std::optional<Vec> pickupTarget(Vec player,float speed,const std::vector<Item>& items,const Enemy* enemy,
                                       bool autoplay=false,int power=128,bool scoreMode=false,scoring::Rules rules={},bool rage=false) {
    if(autoplay && scoreMode) return scoring::pickup(player,speed,items,power,enemy,rules,rage);
    std::optional<Vec> best;
    float score=1e9f;
    for(const auto& item:items) {
        bool rare=valuable(item.type);
        if(item.homing || (!redPower(item.type) && !rare) || item.p.x<0 || item.p.x>384 || item.p.y>436) continue;
        if(!rare && item.p.y<16) continue;
        float distance=std::hypot(item.p.x-player.x,item.p.y-player.y);
        float frames=std::clamp(distance/std::max(speed,1.f),0.f,30.f);
        Vec target{std::clamp(item.p.x+item.v.x*frames,8.f,376.f),std::clamp(item.p.y+item.v.y*frames,24.f,424.f)};
        if(item.v.y>0 && (448-item.p.y)/item.v.y+4 < std::abs(item.p.x-player.x)/speed) continue;
        if(autoplay) {
            if(!rare && item.type!=4 && item.p.y<280) continue;
            target.y=std::max(330.f,target.y);
            if(!rare && enemy) {
                float lane=power<128 ? 64.f:32.f;
                if(std::abs(target.x-enemy->p.x)>lane || distance>140) continue;
            }
        } else if(enemy && !rare) {
            if(std::abs(target.x-enemy->p.x)>28 || distance>100) continue;
        }
        float cost=distance+(autoplay ? std::abs(target.y-365.f)*.4f:0.f);
        if(item.type==2) cost-=20;
        if(item.type==4) cost-=300;
        if(rare) cost-=item.type==5 ? 2000.f:1500.f;
        if(cost<score) { score=cost; best=target; }
    }
    return best;
}
inline Intent intention(Vec player,float speed,const std::vector<Item>& items,const std::vector<Enemy>& enemies,
                        Direction user,bool collect,bool autoplay,int power=128,bool scoreMode=false,scoring::Rules rules={},bool rage=false) {
    // F7 assists collection when the user is not explicitly steering.
    if(!autoplay && (!collect || user!=Direction{})) return {user,Objective::Manual};
    auto attack=autoplay ? planAttack(player,speed,enemies,power,nullptr,rage) : AttackPlan{};
    if(auto item=pickupTarget(player,speed,items,attack.enemy,autoplay,power,scoreMode,rules,rage)) return {toward(player,*item,speed),Objective::Collect,*item};
    if(attack.enemy) {
        Vec target{std::clamp(attack.aim.x,16.f,368.f),
                   std::clamp(attack.enemy->p.y+240.f,365.f,382.f)};
        return {toward(player,target,speed,14),Objective::Attack,target};
    }
    if(autoplay) {
        Vec target{std::clamp(player.x,64.f,320.f),365};
        return {toward(player,target,speed,16),Objective::Wait,target};
    }
    return {user,Objective::Manual};
}
inline float bodyRadius(const Enemy& enemy) {
    // Enclose the game's 2/3 AABB enemy collision box.
    return std::hypot(enemy.size.x,enemy.size.y)*(1.f/3.f)+3.f;
}
inline std::vector<Bullet> obstacles(const std::vector<Bullet>& bullets,const std::vector<Enemy>& enemies) {
    auto result=bullets;
    for(const auto& enemy:enemies) if(enemy.collidable && enemy.life>0) {
        result.push_back({enemy.p,enemy.v,bodyRadius(enemy)});
    }
    return result;
}

// Test short paths with a possible turn after 1..4 frames. Bomb only when
// none avoids contact, with either speed.
inline bool escapeAvailable(Vec p,float radius,const std::vector<Bullet>& threats,float fast,float slow,const std::vector<Laser>& lasers={}) {
    std::array<std::array<Bullet,8>,128> stepped{};
    std::vector<Bullet> base;
    base.reserve(threats.size());
    bool anyDynamic=false;
    for(const auto& b:threats) {
        if(std::hypot(b.p.x-p.x,b.p.y-p.y)>b.radius+radius+100.f) continue;
        base.push_back(b);
        if(b.hasPhysics()) anyDynamic=true;
    }
    constexpr int horizon=8;
    if(anyDynamic && base.size()<=stepped.size()) {
        for(size_t i=0;i<base.size();++i) {
            Bullet cur=base[i];
            if(cur.state!=1 && cur.age<0) cur.age=0;
            for(int f=0;f<horizon;++f) { stepped[i][f]=cur; cur=stepBullet(cur,p); }
        }
    }
    for(int split:{2,4}) for(float speed:{fast,slow}) for(int ax=-1;ax<=1;++ax) for(int ay=-1;ay<=1;++ay)
    for(int bx=-1;bx<=1;++bx) for(int by=-1;by<=1;++by) {
        Vec at=p; bool safe=true;
        for(int frame=0;frame<horizon && safe;++frame) {
            Vec v=velocity(frame<split ? Direction{ax,ay}:Direction{bx,by},speed);
            Vec next{std::clamp(at.x+v.x,8.f,376.f),std::clamp(at.y+v.y,16.f,432.f)};
            for(size_t i=0;i<base.size();++i) {
                const auto& b=base[i];
                Vec bp=b.p, bv=b.v; uint16_t st=b.state;
                if(anyDynamic && base.size()<=stepped.size()) {
                    bp=stepped[i][frame].p;
                    st=(stepped[i][frame].state==1 || frame>=2) ? uint16_t(1) : stepped[i][frame].state;
                    if(frame+1<horizon) bv={stepped[i][frame+1].p.x-bp.x,stepped[i][frame+1].p.y-bp.y};
                } else {
                    bp={b.p.x+b.v.x*frame,b.p.y+b.v.y*frame};
                }
                if(st!=1) continue;
                Vec r{bp.x-at.x,bp.y-at.y};
                Vec u{bv.x-next.x+at.x,bv.y-next.y+at.y};
                float q=u.x*u.x+u.y*u.y;
                float t=q>0 ? std::clamp(-(r.x*u.x+r.y*u.y)/q,0.f,1.f):0;
                if(std::hypot(r.x+u.x*t,r.y+u.y*t)<=radius+b.radius+.35f) { safe=false; break; }
            }
            if(safe && laserClearance(at,next,radius+.35f,lasers,float(frame))<=0) safe=false;
            at=next;
        }
        if(safe) return true;
    }
    return false;
}
struct BombControl {
    double until=-1, ready=0;
    bool update(double now,bool eligible,bool trapped) {
        if(!eligible) { until=-1; return false; }
        if(now<until) return true;
        if(trapped && now>=ready) { until=now+.065; ready=now+.8; return true; }
        return false;
    }
};
inline bool bombEligible(bool playing,bool featureEnabled,unsigned playerState,
                         bool bombActive,bool dialogue,int grace) {
    // The game decides whether stock is available when it receives X.
    return playing && featureEnabled && playerState==0 && !bombActive && !dialogue && grace>0;
}
// Ascend only through a conservatively clear corridor. Re-evaluate each tick
// so newly spawned threats immediately cancel the sweep.
inline bool collectionCorridor(Vec p,const std::vector<Bullet>& threats,const std::vector<Laser>& lasers={}) {
    // A warning beam can become active during the long ascent. Do not sweep
    // through its current or predicted corridor, even if it is harmless now.
    for(const auto& laser:lasers) if(laser.phase!=2) {
        for(float t=0;t<=80;t+=4) {
            auto [a,b]=laserSegment(laser,t);
            float reach=std::max(std::abs(laser.start),std::abs(laser.end))+std::abs(laser.speed)*t;
            float margin=28+laser.width*.25f+2*(std::hypot(laser.drift.x,laser.drift.y)+std::abs(laser.speed)+std::abs(laser.turn)*reach);
            if(segmentDistance(p,{p.x,112},a,b)<margin) return false;
        }
    }
    for(const auto& b:threats) {
        float margin=b.radius+28+std::hypot(b.v.x,b.v.y)*80;
        float y=std::clamp(b.p.y,std::min(p.y,112.f),std::max(p.y,112.f));
        if(std::hypot(b.p.x-p.x,b.p.y-y)<margin) return false;
    }
    return true;
}
struct SweepControl {
    bool ascending=false;
    double ready=0;
    Vec goal{};
    scoring::Sweep score;
    void cancel() {ascending=false;score.cancel();}
    bool update(double now,Vec p,int power,const std::vector<Item>& items,
                const std::vector<Enemy>& enemies,const std::vector<Bullet>& threats,const std::vector<Laser>& lasers={},
                bool scoreMode=false,float speed=4,float radius=1.25f,scoring::Rules rules={},bool rage=false) {
        if(scoreMode) {
            ascending=score.update(now,p,speed,radius,items,enemies,threats,lasers,power,rules,rage);
            goal=score.goal;return ascending;
        }
        score.cancel();goal={p.x,112};
        int count=0,powerValue=0;
        bool rareHigh=false, rareLow=false;
        for(const auto& i:items) if(!i.homing && i.type!=6 && i.p.y<436) {
            ++count;
            if(redPower(i.type)) powerValue+=i.type==4 ? 128:i.type==2 ? 8:1;
            if(valuable(i.type)) { rareHigh=rareHigh || i.p.y<260; rareLow=rareLow || i.p.y>=260; }
        }
        if(p.y<128) { ascending=false; ready=now+3; return false; }
        if(!count || rareLow || !collectionCorridor(p,threats,lasers)) { ascending=false; return false; }
        bool fighting=attackTarget(p,enemies)!=nullptr;
        // Leave the bottom only for a valuable batch or a high rare drop.
        // Finish a committed ascent unless danger appears or an urgent drop is below.
        bool worthwhile=rareHigh || (!fighting && (count>=6 || (power<128 && powerValue>=12)));
        if(!ascending && now>=ready && worthwhile) ascending=true;
        return ascending;
    }
};
inline bool preferFocus(Vec p,const std::vector<Bullet>& threats,Intent intent,const std::vector<Laser>& lasers={},float spread=0.f,
                        bool rage=false,const Enemy* target=nullptr) {
    const bool fastReposition=intent.objective==Objective::Sweep ||
        (intent.target && std::abs(intent.target->x-p.x)>(rage ? 18.f:26.f)) ||
        (intent.objective==Objective::Attack && spread>55.f && intent.direction.x!=0);
    for(const auto& laser:lasers) if(laser.phase!=2) {
        auto [a,b]=laserSegment(laser,6);
        if(pointSegmentDistance(p,a,b)<(fastReposition ? 32.f:60.f)+laser.width*.25f) return true;
    }
    for(const auto& b:threats) {
        float reach=(fastReposition ? 34.f:56.f)+b.radius+std::hypot(b.v.x,b.v.y)*(fastReposition ? 3.f:5.f);
        if(std::hypot(b.p.x-p.x,b.p.y-p.y)<reach) return true;
    }
    if(rage && target && target->boss && (intent.objective==Objective::Attack || intent.objective==Objective::Extra))
        return std::abs(target->p.x-p.x)<=18.f;
    return intent.objective==Objective::Attack && intent.direction.x==0;
}

