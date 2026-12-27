#pragma once
#include "extra.hpp"
#include <string>

struct State {
    Vec player;
    float speed{}, radius{}, fast{}, slow{};
    int power{}, bombs{}, grace{};
    int difficulty=-1;
    bool bombActive{}, dialogue=true;
    unsigned playerState{};
    int scene{};
    int spell=-1, spellState=0;
    std::string spellKey;
    bool active{};
    std::vector<Bullet> bullets;
    std::vector<Laser> lasers;
    uint32_t simulationFrame{};
    std::vector<Item> items;
    std::vector<Enemy> enemies;
    std::optional<Enemy> arrivingBoss;
};

// Dialogue, the boss becoming solid, and the simulation counter do not
// necessarily change on the same tick. Never cache an attack across that edge.
struct BossEntry {
    bool dialogue=false, guarding=false;
    uint32_t lastIntro=0;
    Vec lastPlayer{};
    double stillSince=0;
    bool changed(const State& s) const {
        return dialogue!=s.dialogue || (dialogue && (lastPlayer.x!=s.player.x || lastPlayer.y!=s.player.y));
    }
    static const Enemy* boss(const State& s) {
        for(const auto& e:s.enemies) if(e.boss && e.life>0) return &e;
        return s.arrivingBoss ? &*s.arrivingBoss:nullptr;
    }
    static bool clear(const State& s,bool oneCC=false) {
        auto b=boss(s);
        return s.player.y>=(oneCC ? 310.f:284.f) && (!b || std::hypot(s.player.x-b->p.x,s.player.y-b->p.y)>bodyRadius(*b)+(oneCC ? 84.f:64.f));
    }
    bool canFire(const State& s,double now,bool oneCC=false) const {
        // Z also confirms messages. Give the player time to move first.
        // Some scenes freeze movement until the text has been advanced.
        return !s.dialogue || clear(s,oneCC) || (dialogue && now-stillSince>=1.25);
    }
    bool update(const State& s,double now,bool oneCC=false) {
        if(!dialogue || changed(s)) stillSince=now;
        dialogue=s.dialogue;
        lastPlayer=s.player;
        auto b=boss(s);
        const bool entering=b && !b->damageable && !b->collidable && b->life>1 && s.spell<0 &&
            std::none_of(s.enemies.begin(),s.enemies.end(),[](auto& e){return e.damageable && e.life>0;});
        if(dialogue || entering) {
            guarding=true; lastIntro=s.simulationFrame;
        } else if(guarding) {
            const auto dt=s.simulationFrame-lastIntro;
            if(dt>100 || (clear(s,oneCC) && (dt>=20 || (b && b->damageable)))) guarding=false;
        }
        return guarding;
    }
    Vec retreat(const State& s,std::vector<Bullet>& hazards) const {
        const auto b=boss(s);
        if(!b) return {192,356};
        const float radius=bodyRadius(*b);
        const Vec d=subtract(s.player,b->p);
        // An arriving boss is often harmless now and solid shortly after
        // the dialogue. Keep its landing zone out of pickup routes. If the
        // sprite already overlaps, allow leaving it without inventing a hit.
        if(!b->collidable && std::hypot(d.x,d.y)>radius+s.radius+6)
            hazards.push_back({b->p,b->v,radius+4});
        float x=std::clamp(b->p.x,64.f,320.f);
        float y=std::clamp(b->p.y+130.f,356.f,402.f);
        if(d.y<radius+12 && std::abs(d.x)<radius+48) {
            const int side=b->p.x<80 ? 1:b->p.x>304 ? -1:d.x<0 ? -1:1;
            x=std::clamp(b->p.x+side*(radius+76),16.f,368.f);
            if(d.y<-4 && std::abs(d.x)<radius+24) y=std::clamp(s.player.y,16.f,410.f);
        }
        return {x,y};
    }
};

// Compare intercepting a falling P directly with crossing the collection
// line before it expires. Already attracted drops need no further detour.
struct PowerPlan {
    std::optional<Vec> intercept;
    float best=-1e9f;
    int batch=0, count=0;
    bool urgent=false;
    PowerPlan(const State& s,float speed) {
        const float cross=std::max(0.f,s.player.y-126)/speed+2;
        for(const auto& item:s.items) {
            if(!redPower(item.type) || !scoring::available(item)) continue;
            const int gain=std::min(128-s.power,scoring::powerGain(item.type));
            if(scoring::expires(item,464)>cross) { batch+=gain; ++count; }
            float t=scoring::catchTime(s.player,speed,item);
            if(t>=10000 || t>=scoring::expires(item)) continue;
            Vec at=scoring::position(item,t);
            bool late=scoring::expires(item,464)<=cross;
            float priority=std::min(gain,10)*8.f-t+(late ? 35.f:0.f);
            if(s.power+gain>=128) priority+=80;
            if(priority>best) {
                best=priority;
                intercept=Vec{std::clamp(at.x,12.f,372.f),std::clamp(at.y,120.f,426.f)};
                urgent=late;
            }
        }
    }
};

inline Intent firingPosition(const State& s,const AttackPlan& attack,float speed,bool rage=false,bool oneCC=false) {
    auto& e=*attack.enemy;
    float x=attack.aim.x;
    float y=std::clamp(e.p.y+240.f,365.f,382.f);
    if(e.boss && oneCC) {
        // In 1CC keep generous reading room below Stage 5/6 bosses while preserving steady DPS.
        if(s.bullets.size()<60 && s.lasers.empty()) y=std::clamp(e.p.y+210.f,315.f,365.f);
        else y=std::clamp(e.p.y+235.f,345.f,378.f);
    } else if(rage && e.boss) {
        // Close safely when the curtain is light to shorten shot flight and tighten spread.
        if(s.bullets.size()<40 && s.lasers.empty()) y=std::clamp(e.p.y+150.f,235.f,330.f);
        else if(s.bullets.size()<120 && s.lasers.empty()) y=std::clamp(e.p.y+195.f,290.f,355.f);
        else y=std::clamp(e.p.y+230.f,350.f,380.f);
    }
    // Shorten the shot flight at low power and leave room for the next
    // wave. Keep clear of the spawn area and retreat under descending mobs.
    if(!e.boss && s.spell<0) {
        float home=s.power<128 ? 149.f:(rage && s.bullets.size()<60 && s.lasers.empty() ? 295.f:325.f);
        y=std::clamp(e.p.y+48.f,home,405.f);
        if(s.bullets.size()>160 || !s.lasers.empty()) y=std::max(y,335.f);
    }
    const float floor=std::min(416.f,e.p.y+75.f);
    float best=-1e9f;
    for(const auto& i:s.items) {
        if(e.boss && oneCC && !valuable(i.type)) continue;
        if(!scoring::available(i) || (!valuable(i.type) && !(rage && s.power==128 && i.type==1) && !(s.power<128 && redPower(i.type)))) continue;
        float t=scoring::catchTime(s.player,speed,i,36);
        if(t>=36 || t>=scoring::expires(i)) continue;
        Vec at=scoring::position(i,t);
        // Meet the drop at the edge of the pickup box, without giving up
        // an aimed shot or crossing above the target.
        if(std::abs(at.x-attack.aim.x)>(rage && e.boss && i.type==1 ? 18.f:24.f) || at.y+16<floor ||
           (s.spell>=0 && std::abs(at.y-s.player.y)>32)) continue;
        float value=(i.type==5 ? 40.f:i.type==3 ? 28.f:i.type==1 ? (rage ? (at.y<128 ? 16.f:8.f):0.f):float(scoring::powerGain(i.type)))-t;
        if(value<=best) continue;
        best=value;
        x=std::clamp(attack.aim.x,at.x-16,at.x+16);
        y=std::clamp(at.y,floor,420.f);
    }
    Vec goal{std::clamp(x,12.f,372.f),y};
    return {toward(s.player,goal,speed,rage ? 5.f:7.f),Objective::Attack,goal};
}

struct AutoPilot {
    std::optional<Vec> preferredPoint;
    float turnWeight=1.f;
    bool bossPriority=false,steady=false;
    BossEntry entry;
    Humanizer style;
    SweepControl sweep;
    SweepSurvival survival;
    ExtraStrategy extra;
    Direction previousMove{};
    std::optional<bool> previousFocus{};
    Intent intent{};
    std::optional<Vec> expected;
    uint32_t lastFrame=0;

    void suspend(bool resetCard) {
        style={}; sweep.cancel(); survival={}; previousMove={}; previousFocus.reset(); expected.reset();
        if(resetCard) { extra.reset(); entry={}; }
    }
    Intent stage(const State& s,const AttackPlan& attack,float speed,double now,bool scoreMode,
                 scoring::Rules rules,const std::vector<Bullet>& threats,bool rage=false,bool oneCC=false) {
        if(attack.enemy) {
            // New enemies interrupt even an already committed score ascent,
            // except when RAGE (outside 1CC) finds a highly profitable safe POC tap.
            if(rage && !oneCC && !attack.enemy->boss && s.spell<0 && s.power==128 &&
               sweep.update(now,s.player,s.power,s.items,s.enemies,threats,s.lasers,scoreMode,speed,s.radius,rules,true))
                return {toward(s.player,sweep.goal,speed),Objective::Sweep,sweep.goal};
            sweep.cancel();
            if(s.power<128 && s.spell<0 && !attack.enemy->boss && !s.items.empty()) {
                PowerPlan power(s,speed);
                // Keep firing when aligned. During a lane change, take the
                // collection line only if it is close relative to the crossing.
                const float across=std::abs(attack.aim.x-s.player.x);
                const bool climbOk=(power.batch>=8 || power.count>=3 || power.batch+s.power>=128) && s.player.y>=128 &&
                    s.lasers.empty() && s.bullets.size()<(oneCC ? 40u:150u) && across>28 &&
                    (attack.enemy->p.y<133 || power.batch>=16 || (rage && power.batch+s.power>=128)) &&
                    s.player.y<246 && across>(s.player.y-120)*(rage ? .72f:.8f);
                if(climbOk) {
                    Vec goal{std::clamp(s.player.x+std::clamp(attack.aim.x-s.player.x,-50.f,50.f),24.f,360.f),116.f};
                    if((!rage && !oneCC) || scoring::pathClear(s.player,goal,speed,s.radius,threats,s.lasers,6))
                        return {toward(s.player,goal,speed),Objective::Sweep,goal};
                }
                if(power.intercept && across>28) {
                    const Vec item=*power.intercept;
                    float cost=scoring::travelTime(s.player,item,speed) +
                        (std::abs(item.x-attack.aim.x)-across)/speed;
                    if(cost<(rage ? 8.f:7.f) || (power.urgent && cost<(rage ? 18.f:16.f)))
                        return {toward(s.player,item,speed),Objective::Collect,item};
                }
            }
            return firingPosition(s,attack,speed,rage,oneCC);
        }
        if(s.power<128 && s.spell<0) {
            PowerPlan power(s,speed);
            if(power.intercept || power.batch>0) {
                sweep.cancel();
                if(!power.urgent && s.player.y>=128 &&
                   (power.count>=2 || power.batch>=8 || s.power+power.batch>=128)) {
                    for(float dx:{0.f,-40.f,40.f}) {
                        Vec goal{std::clamp(s.player.x+dx,26.f,358.f),120.f};
                        if(scoring::pathClear(s.player,goal,speed,s.radius,threats,s.lasers,6))
                            return {toward(s.player,goal,speed),Objective::Sweep,goal};
                    }
                }
                if(power.intercept) return {toward(s.player,*power.intercept,speed),Objective::Collect,*power.intercept};
            }
        }
        if(s.power<128 && s.spell<0 && s.enemies.empty() && s.lasers.empty() && s.bullets.size()<120 &&
           std::none_of(s.items.begin(),s.items.end(),[&](const Item& i){
               return scoring::available(i) && (valuable(i.type) || (scoreMode && i.type==1 && i.p.y<150));
           })) {
            // Start the next wave near the middle, unless a useful item
            // can still be collected while the field is empty.
            Vec goal{192,s.simulationFrame>70 && s.items.empty() ? 305.f:177.f};
            return {toward(s.player,goal,speed),Objective::Wait,goal};
        }
        if(sweep.update(now,s.player,s.power,s.items,s.enemies,threats,s.lasers,scoreMode,speed,s.radius,rules,rage))
            return {toward(s.player,sweep.goal,speed),Objective::Sweep,sweep.goal};
        if(scoreMode && sweep.score.rescue)
            return {toward(s.player,*sweep.score.rescue,speed),Objective::Collect,sweep.score.rescue};
        return intention(s.player,speed,s.items,s.enemies,{},false,true,s.power,scoreMode,rules,rage);
    }
    navigation::Decision decide(const State& s,const std::vector<Bullet>& threats,double now,
                                bool scoreMode,bool humanize,bool forced,bool showPrediction,bool rage=false,bool oneCC=false) {
        const bool effectiveRage=scoreMode && rage;
        float availableSpeed=forced ? s.slow:s.fast;
        const auto rules=scoring::Rules::forGame(scoreMode,s.difficulty,s.spell>=0);
        const bool guarding=entry.update(s,now,oneCC);
        const auto* matchedExtra=extraProfile(s.spellKey);
        std::optional<Vec> escapeGoal;
        if(!matchedExtra || matchedExtra->card==ExtraCard::Flare)
            escapeGoal=survival.update(s.player,s.lasers,s.simulationFrame);
        if(guarding && (s.dialogue || !escapeGoal)) {
            expected.reset(); sweep.cancel(); survival={}; extra.reset(); style={};
            auto hazards=threats;
            Vec goal=entry.retreat(s,hazards);
            intent={toward(s.player,goal,availableSpeed),Objective::Retreat,goal};
            navigation::Forecast forecast(hazards,s.lasers,false,s.player,oneCC);
            auto route=navigation::choose(s.player,s.fast,s.slow,s.radius,forecast,goal,intent.direction,
                forced,forced,previousMove,.12f,{},showPrediction,nullptr,nullptr,nullptr,false,true,
                s.difficulty==scoring::Rules::lunaticLevel,nullptr,false,false,oneCC);
            previousMove=route.direction;
            return route;
        }
        // Match by predicted position, never retain a pointer into an old snapshot.
        const Enemy* locked=nullptr;
        float nearest=12;
        if(expected && s.simulationFrame-lastFrame==1) for(const auto& e:s.enemies) {
            float d=std::hypot(e.p.x-expected->x,e.p.y-expected->y);
            if(e.damageable && d<nearest) {nearest=d; locked=&e;}
        }
        lastFrame=s.simulationFrame;
        auto attack=planAttack(s.player,availableSpeed,s.enemies,s.power,locked,effectiveRage);
        expected.reset();
        if(attack.enemy) {
            const auto& e=*attack.enemy;
            expected=Vec{e.p.x+e.v.x,e.p.y+e.v.y};
        }
        auto cardGoal=extra.update(s.spellKey,s.simulationFrame,s.player,s.bullets,s.lasers,s.enemies,effectiveRage,oneCC);
        // A waypoint changes the goal, never the collision checks or emergency retreat.
        if(preferredPoint && matchedExtra && !escapeGoal) cardGoal=preferredPoint;
        if(cardGoal && (extra.card!=ExtraCard::Flare || !escapeGoal)) {
            sweep.cancel();
            intent={toward(s.player,*cardGoal,s.fast),Objective::Extra,*cardGoal};
        } else if(escapeGoal) {
            sweep.cancel();
            intent={toward(s.player,*escapeGoal,s.fast),Objective::Survive,*escapeGoal};
        } else intent=stage(s,attack,availableSpeed,now,scoreMode,rules,threats,effectiveRage,oneCC);
        // Keep custom routes and escape objectives authoritative. Only change the
        // scoring target before the ordinary swept collision search.
        bool pressBoss=false;
        if(bossPriority && !s.dialogue && !escapeGoal && !cardGoal && intent.objective!=Objective::Survive) {
            for(const auto& e:s.enemies) if(e.boss && e.damageable && e.life>0 && e.p.y<s.player.y) {
                float x=std::clamp(e.p.x+e.v.x*5.f,20.f,364.f);
                Vec lane{x,std::clamp(s.player.y,265.f,397.f)};
                if(steady && std::abs(lane.x-s.player.x)<5) lane.x=s.player.x;
                intent={toward(s.player,lane,availableSpeed),Objective::Attack,lane};
                attack.enemy=&e;
                pressBoss=true;
                break;
            }
        }
        const bool mazeBottomRage=extra.card==ExtraCard::Maze && extra.mazeRageBottom;
        const bool extraBossAlign=intent.objective==Objective::Extra && effectiveRage && attack.enemy && attack.enemy->boss &&
            (mazeBottomRage || extra.card==ExtraCard::Selene || extra.card==ExtraCard::Stone ||
             extra.card==ExtraCard::Cranberry || extra.card==ExtraCard::Starbow || extra.card==ExtraCard::Qed ||
             (extra.finale() && !extra.evadeSide));
        const bool extraBossFocus=extraBossAlign || (intent.objective==Objective::Extra && effectiveRage &&
            (extra.card==ExtraCard::Kagome || extra.card==ExtraCard::Catadioptric));
        const Enemy* dpsTarget=(intent.objective==Objective::Attack || extraBossAlign) ? attack.enemy:nullptr;
        const Enemy* focusTarget=(intent.objective==Objective::Attack || extraBossFocus) ? attack.enemy:nullptr;
        bool focused=forced || (preferFocus(s.player,threats,intent,s.lasers,attack.spread,effectiveRage,focusTarget));
        Vec goal=intent.target.value_or(Vec{s.player.x+intent.direction.x*80.f,s.player.y+intent.direction.y*80.f});
        const bool sword=extra.card==ExtraCard::Laevateinn;
        navigation::Forecast forecast(sword ? s.bullets:threats,s.lasers,sword,s.player,oneCC);
        if(sword) forecast.addContactBoxes(s.enemies);
        const bool useStyle=humanize && !effectiveRage && !oneCC && extra.card!=ExtraCard::Laevateinn &&
            extra.card!=ExtraCard::Maze && intent.objective!=Objective::Survive;
        if(useStyle) style.begin(s.simulationFrame,intent.objective);
        else style={};
        const bool extraGrazeCard=extraBossFocus && !mazeBottomRage && !extra.finale();
        bool graze=!pressBoss && !oneCC && scoreMode && s.power==128 && (effectiveRage || s.spell<0) && !s.bombActive && s.lasers.empty() && !s.bullets.empty() &&
            (intent.objective==Objective::Attack || intent.objective==Objective::Wait || extraGrazeCard);
        std::optional<navigation::PointRoute> points;
        const bool protectBossLane=pressBoss || (oneCC && attack.enemy && attack.enemy->boss);
        if(!protectBossLane && s.power<128 && s.spell<0 && !s.items.empty() && intent.objective==Objective::Attack) {
            points.emplace(s.items,s.player,availableSpeed,intent.objective,true,effectiveRage,rules);
            if(!points->count) points.reset();
        }
        if(!protectBossLane && s.power==128 && navigation::PointRoute::enabled(rules,s.bombActive,intent.objective,effectiveRage)) {
            points.emplace(s.items,s.player,availableSpeed,intent.objective,false,effectiveRage,rules);
            if(!points->count) points.reset();
        }
        const bool allowEdgeTarget=intent.objective==Objective::Extra || intent.objective==Objective::Survive ||
            (!oneCC && scoreMode && bool(sweep.score.rescue));
        const bool urgentTarget=pressBoss || intent.objective==Objective::Survive ||
            (intent.objective==Objective::Attack && (attack.urgent || (effectiveRage && attack.enemy && attack.enemy->boss))) ||
            extraBossAlign || (sword && (extra.phase==1 || extra.phase==3 || extra.phase==4)) ||
            (s.power<128 && s.spell<0 && (intent.objective==Objective::Sweep || intent.objective==Objective::Collect));
        const bool lunaticMode=s.difficulty==scoring::Rules::lunaticLevel;
        const float turnCost=(extra.card==ExtraCard::Maze && !mazeBottomRage) ? .8f:
            (effectiveRage && s.power==128 && (intent.objective==Objective::Sweep || intent.objective==Objective::Collect) ? .10f:.22f);
        const bool swordEscape=sword && extra.phase==4 && s.player.y<extra.boss.y+95.f;
        auto route=navigation::choose(s.player,s.fast,s.slow,s.radius,forecast,goal,intent.direction,focused,forced,previousMove,
            (turnCost+(steady && !escapeGoal && !cardGoal ? .75f:0.f))*turnWeight,extra.orbitLane(),showPrediction,
            useStyle ? &style:nullptr,graze ? &s.bullets:nullptr,points ? &*points:nullptr,
            allowEdgeTarget,urgentTarget,lunaticMode,dpsTarget,false,effectiveRage,oneCC,previousFocus,swordEscape);
        if(sword && !forced && extra.phase==4 && s.player.x<extra.boss.x+40.f) {
            const Laser* blade=nullptr;
            for(const auto& l:s.lasers)
                if(l.phase!=2 && l.duration>8 && l.end-l.start>220 && (!blade || l.width>blade->width)) blade=&l;
            if(blade && blade->turn<-.005f) {
                const float a0=std::remainder(blade->angle,6.283185307f);
                if(a0<-.4f || a0>1.65f) {
                    const float dX=extra.boss.x<56.f ? 8.f:20.f;
                    const float pad=s.radius+(oneCC ? (lunaticMode ? 1.4f:1.25f):(lunaticMode ? 1.f:.8f));
                    constexpr int need=32;
                    Vec sim=s.player;
                    bool ok=true;
                    Direction firstD{};
                    prediction::Path committed;
                    if(showPrediction) { committed.points[0]=sim; committed.count=1; }
                    for(int k=0;k<need;++k) {
                        const float a=std::remainder(blade->angle+blade->turn*k,6.283185307f);
                        Direction dk{0,0};
                        if(sim.y<194.f && a>-2.95f && a<.05f) {
                            dk.y=1;
                            if(sim.x>dX+2.f) dk.x=-1;
                            else if(sim.x<dX-2.f) dk.x=1;
                        } else dk.x=1;
                        if(k==0) firstD=dk;
                        const Vec vk=velocity(dk,s.fast);
                        const Vec nk{std::clamp(sim.x+vk.x,8.f,376.f),std::clamp(sim.y+vk.y,16.f,432.f)};
                        if(forecast.clearance(sim,nk,k,pad,oneCC)<=0.f) { ok=false; break; }
                        sim=nk;
                        if(showPrediction) committed.points[committed.count++]=sim;
                    }
                    if(ok) {
                        route.direction=firstD;
                        route.focus=false;
                        route.safeFrames=std::max(route.safeFrames,need);
                        if(showPrediction) {
                            committed.safeFrames=need;
                            committed.focus=false;
                            committed.searched=true;
                            committed.target=goal;
                            route.path=committed;
                        }
                    }
                }
            }
        }
        if(useStyle) style.remember(route.direction,route.focus);
        previousMove=route.direction;
        previousFocus=route.focus;
        return route;
    }
};
