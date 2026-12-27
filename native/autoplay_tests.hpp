#pragma once
#include "autoplay.hpp"

template<class Require> void autoplayTests(Require require) {
    auto opening=[] {
        State s{};
        s.player={192,345}; s.radius=1.25f; s.fast=4; s.slow=2;
        s.difficulty=3; s.active=true; s.dialogue=false;
        return s;
    };
    require(scoring::powerGain(0)==1 && scoring::powerGain(2)==8 && scoring::powerGain(4)==128 &&
            !scoring::powerGain(1) && !scoring::powerGain(5),"Read small, large and full power separately from points and lives");
    auto s=opening();
    s.items={{{48,80},{0,-1},2},{{218,80},{0,1},4,true},{{192,344},{},1}};
    auto power=PowerPlan(s,s.fast);
    require(power.batch==8 && power.count==1,"Already homing items never trigger a second climb");
    s.power=127;
    require(PowerPlan(s,s.fast).batch==1,"Cap the power increase at the missing amount");
    s.power=0; s.items={{{12,450},{0,3},2}};
    require(!PowerPlan(s,s.fast).intercept && !PowerPlan(s,s.fast).count,"Ignore expired power beyond reach");

    std::vector<Enemy> twins{{{127,100},{},{20,20},14,false,true,true,1},
                             {{257,100},{},{20,20},14,false,true,true,2}};
    require(planAttack(s.player,4,twins,0).enemy==&twins[1],"Prefer a large power carrier over a blue drop at equal travel time");
    require(planAttack(s.player,4,twins,128).enemy==&twins[0],"Stop biasing fire toward power carriers at maximum");
    require(planAttack(s.player,4,twins,0,&twins[0]).enemy==&twins[0],"Finish a committed target instead of switching on a small advantage");
    twins[1].damageable=false;
    require(planAttack(s.player,4,twins,0).enemy==&twins[0],"A non-damageable enemy never attracts fire");
    require(obstacles({},twins).size()==2,"Invulnerable contact hazards still block the route");

    for(bool score:{false,true}) for(bool human:{false,true}) {
        s=opening();
        AutoPilot bot;
        auto tick=[&](bool forced=false) {
            ++s.simulationFrame;
            return bot.decide(s,obstacles(s.bullets,s.enemies),s.simulationFrame/60.,score,human,forced,true);
        };
        s.items={{{340,72},{0,-1},2},{{36,100},{},0},{{110,140},{},1}};
        auto climb=tick();
        require(bot.intent.objective==Objective::Sweep && bot.intent.target->y<128 && climb.direction.y<0,
                "F5 takes a clear collection line below full power in both scoring modes");
        s.enemies={{{192,74},{},{24,24},12,false,true,true,2}};
        s.items.push_back({{192,48},{0,1},1});
        tick();
        require(bot.intent.objective==Objective::Attack && bot.intent.target->y>s.enemies[0].p.y &&
                std::abs(bot.intent.target->x-192)<2,"An aligned enemy interrupts a climb even with a point item directly above");
        s.enemies[0].p={320,85}; s.player={88,178};
        tick();
        require(bot.intent.objective==Objective::Sweep && bot.intent.target->x>s.player.x,
                "Cross the collection line toward the next lane when a power batch is close");
        s.player={100,310}; s.items={{{150,302},{0,0},2}};
        tick();
        require(bot.intent.objective==Objective::Collect && bot.intent.target->x>100,
                "Intercept a power item on the way to a distant target");
        s.items={{{28,298},{0,0},2}};
        tick();
        require(bot.intent.objective==Objective::Attack && bot.intent.target->x>300,
                "Do not reverse away from a target for an off-route pickup");
        s.player={192,325}; s.enemies[0].p={192,90};
        s.items={{{192,250},{0,1},2}};
        tick();
        require(bot.intent.objective==Objective::Attack && bot.intent.target->y>230 && bot.intent.target->y<290,
                "Meet power inside the firing lane without giving up the target");
        s.power=128; s.items={{{192,50},{},1},{{204,58},{},2}};
        tick();
        require(bot.intent.objective==Objective::Attack && bot.intent.target->y>=325,
                "A full-powered shot stays below the target, including with Score priority");
        s.power=112; s.enemies.clear(); s.items={{{305,82},{},2},{{85,98},{},2}};
        require(tick(true).focus && bot.intent.objective==Objective::Sweep,
                "Rebuild after a miss while honoring manual focus");
        s.enemies={{{265,95},{},{50,50},600,true,true,true,-1}};
        s.spell=1;
        s.items={{{283,75},{},4}};
        tick();
        require(bot.intent.objective==Objective::Attack && bot.intent.target->y>=365,
                "No power chase above a spell boss");
        bot.suspend(true);
        require(!bot.expected && !bot.sweep.ascending && bot.previousMove==Direction{},"Suspend discards the previous wave and movement");
    }

    navigation::PointRoute pickups({{{192,350},{},2},{{98,100},{},1},{{192,350},{},0,true}},
                                    {192,350},4,Objective::Attack,true);
    navigation::Node node{};
    pickups.visit(node,{192,350},0);
    float gain=node.pickupGain;
    pickups.visit(node,{192,350},1);
    require(pickups.count==1 && gain>0 && node.pickupGain==gain,"Count each available P only once per candidate route");

    Laser warning{};
    warning.origin={0,220}; warning.end=warning.maxLength=384; warning.width=24;
    warning.startTime=16; warning.duration=40;
    Bullet turning{{170,105},{3,0},2,0,1,0x0020};
    turning.angVel=.25f; turning.speed=turning.curSpeed=3; turning.exDuration=2;
    navigation::Forecast many(std::vector<Bullet>(90,turning),{warning},true);
    require(many.telegraphs.size()==1 && navigation::Forecast({},{warning}).telegraphs.size()==1,
            "The same warning is counted once with zero or many special bullets");
    auto b2=many.frames[2].bullets[0], b3=many.frames[3].bullets[0];
    require(b2.p.y>106 && std::abs(b3.p.y-b2.p.y-b2.v.y)<.001f,
            "The trajectory stays continuous after a turn in trail forecasts");
    for(uint16_t mode:{0x0040,0x0100}) {
        Bullet turn{{100,100},{0,2},2,12,1,mode};
        turn.speed=turn.curSpeed=2; turn.exLimit=1; turn.exInterval=12;
        turn.angle=1.570796327f; turn.exAngle=1.570796327f;
        turn=stepBullet(turn,{240,100});
        require(!turn.exFlags && (mode==0x0040 ? turn.v.x<-1.99f:turn.v.y>1.99f),
                "Final relative or absolute turn does not turn into a re-aim");
    }
    const Vec p{192,350};
    navigation::Forecast narrow({{{196.75f,350},{},3}},{});
    auto exit=navigation::choose(p,4,2,1.25f,narrow,{340,350},{1,0},false,false,{},.22f,{},true,
                                 nullptr,nullptr,nullptr,false,true,true);
    require(exit.safeFrames==16 && exit.path.count==17 && exit.direction.x<0,
            "Recover a real escape when the safety padding alone overlaps a bullet");
    bool valid=true;
    for(int f=0;f<exit.safeFrames;++f)
        if(narrow.clearance(exit.path.points[f],exit.path.points[f+1],f,1.25f)<=0) valid=false;
    require(valid,"Every reported recovery segment fits the actual player radius");
    {
        // One stationary shot alone leaves a real gap. A whole frozen field
        // puts that gap inside the relaunch reserve, but not the hitbox.
        std::vector<Bullet> ice(11,{{44,90},{},2});
        ice.front().p={198,350};
        auto distance=[&](bool oneCC,bool usePad,bool trails=false) {
            return navigation::Forecast(ice,{},trails,p,oneCC).clearance(p,p,0,1.25f,usePad);
        };
        require(distance(true,true)==2.75f,"Eleven idle bullets are below the frozen curtain threshold");
        ice.push_back({{64,90},{},15});
        require(distance(true,true)==2.75f,"A virtual enemy body does not complete a frozen curtain");
        ice.back().radius=2;
        require(distance(true,true)==-1.25f && distance(true,false)==2.75f &&
                distance(false,true)==2.75f && distance(true,true,true)==2.75f,
                "Only the padded 1CC search reserves relaunch space for twelve frozen bullets outside Laevateinn");
        navigation::Forecast frozen(ice,{},false,p,true);
        auto escape=navigation::choose(p,4,2,1.25f,frozen,{340,350},{1,0},false,false,{},.22f,{},true,
                                       nullptr,nullptr,nullptr,false,true,true,nullptr,false,false,true);
        const auto& path=escape.path;
        bool fits=escape.safeFrames==20 && path.safeFrames==20 && path.count==21 &&
                  path.points[0].x==p.x && path.points[0].y==p.y;
        for(int f=0;fits && f<20;++f)
            fits=frozen.clearance(path.points[f],path.points[f+1],f,1.25f)>0;
        require(fits,"1CC recovers a full 20-frame path at exact radius through all ten search layers");
        ice.resize(1);
        require(distance(true,true)==2.75f,"A single stationary bullet keeps its original reach");
    }
    navigation::Forecast late({{{202,350},{},3}},{});
    auto tap=navigation::choose(p,4,2,1.25f,late,{354,350},{1,0},false,false,{},.22f,{},true);
    auto v=velocity(tap.direction,tap.focus ? 2:4);
    require(late.clearance(tap.path.points[1],{p.x+2*v.x,p.y+2*v.y},1,1.25f)>0,
            "First action tolerates a one-frame delay if another safe route exists");

    // Stage 5-style boss dialogue and entry safety tests.
    {
        AutoPilot bot;
        State d=opening();
        d.player={192,128}; d.dialogue=true; d.power=128;
        d.arrivingBoss=Enemy{{192,128},{0,0},{56,56},15000,true,false,false,-2};
        auto move=bot.decide(d,{},0.0,true,false,false,false,true);
        require(bot.intent.objective==Objective::Retreat && move.direction.x!=0 && move.direction.y>0,
                "Retreat away from arriving boss spawn spot even during dialogue");
        require(!bot.entry.canFire(d,0.0) && !bot.entry.canFire(d,0.5),
                "Hold off Z while player is still retreating inside boss dialogue");
        // Moving each frame keeps resetting the frozen-player fallback timer.
        d.player={196,132}; d.simulationFrame=1;
        bot.decide(d,{},1.0,true,false,false,false,true);
        require(!bot.entry.canFire(d,1.4),"Do not skip dialogue while player is still moving to safety");
        // If a scene genuinely freezes player movement, allow Z after 1.25s.
        require(bot.entry.canFire(d,2.3),"Advance dialogue if movement stays frozen for 1.25s");
        // Player standing above boss escapes sideways first without clipping back inside.
        d.player={192,110}; d.simulationFrame=2;
        bot.decide(d,{},2.4,true,false,false,false,true);
        require(bot.intent.target->x>260.f && bot.intent.target->y==110.f,
                "Escape sideways first when caught above arriving boss");
        d.player={250,110}; d.simulationFrame=3;
        bot.decide(d,{},2.5,true,false,false,false,true);
        require(bot.intent.target->x>260.f && bot.intent.target->y>=356.f,
                "Dive outside the boss column instead of cutting back across it");
        // Once clear below boss, Z may advance dialogue and post-dialogue guard eventually clears.
        d.player={192,356}; d.dialogue=false; d.arrivingBoss.reset();
        d.enemies={{{192,128},{0,0},{56,56},15000,true,true,true,-2}};
        d.simulationFrame=25;
        bot.decide(d,{},3.0,true,false,false,false,true);
        require(bot.entry.canFire(d,3.0) && bot.intent.objective==Objective::Attack,
                "Release dialogue guard once clear below the active boss");
        // Dying boss (life==1, collidable==0) must not trigger a fake boss-entry retreat.
        AutoPilot postBoss;
        State dead=opening();
        dead.player={192,320}; dead.dialogue=false; dead.power=128;
        dead.enemies={{{192,128},{0,0},{56,56},1,true,false,false,-2}};
        dead.items={{{192,110},{0,-1},1},{{220,120},{0,-1},1}};
        postBoss.decide(dead,{},0.0,true,false,false,false,true);
        require(postBoss.intent.objective!=Objective::Retreat,
                "Dying boss does not suppress drop collection with boss-entry retreat");
        // Empty field after frame 70 waits low rather than camping near boss spawn height.
        AutoPilot waiter;
        State empty=opening();
        empty.power=0; empty.simulationFrame=120;
        waiter.decide(empty,{},0.0,true,false,false,false,true);
        require(waiter.intent.objective==Objective::Wait && waiter.intent.target->y>=300.f,
                "Idle wait after stage opening stays well below the boss landing zone");
    }

    // RAGE mode behavior tests (optimal points, power rush, EDF clears, boss DPS, gating).
    {
        // RAGE must stay inactive whenever Score priority is false.
        AutoPilot gated;
        State gs=opening(); gs.power=128; gs.difficulty=0;
        gs.enemies={{{192,100},{0,0},{56,56},8000,true,true,true,-2}};
        gated.decide(gs,{},0.0,false,false,false,false,true);
        require(gated.intent.target->y>=365.f,"RAGE never activates while Score priority is disabled");
        // With Score priority + RAGE on a light boss curtain, close safely for faster DPS.
        gated.decide(gs,{},0.1,true,false,false,false,true);
        require(gated.intent.objective==Objective::Attack && gated.intent.target->y<=330.f,
                "RAGE closes safely under a light boss pattern for faster kills");
        // Under a dense curtain, RAGE drops back to safe reading distance.
        gs.bullets.assign(130,{{192,160},{0,2},2.5f});
        gated.decide(gs,{},0.2,true,false,false,false,true);
        require(gated.intent.target->y>=350.f,"RAGE falls back to safe distance on dense boss curtains");
        // RAGE skips mathematically unkillable mobs (not enough time for TTK).
        std::vector<Enemy> edf{
            {{350,120},{1.2f,0},{24,24},100,false,true,true,1},
            {{192,120},{0,0},{24,24},12,false,true,true,1}
        };
        require(planAttack({192,350},4.f,edf,0,nullptr,true).enemy==&edf[1],
                "RAGE skips an enemy whose remaining exit time is shorter than TTK");
        // RAGE enables PointRoute on non-Lunatic difficulties too.
        auto normalRules=scoring::Rules::forGame(true,1,false);
        require(!navigation::PointRoute::enabled(normalRules,false,Objective::Collect,false) &&
                 navigation::PointRoute::enabled(normalRules,false,Objective::Collect,true) &&
                 navigation::PointRoute::enabled(normalRules,false,Objective::Attack,true),
                "RAGE enables PointRoute across difficulties while staying disabled on bombs");
        require(!navigation::PointRoute::enabled(normalRules,true,Objective::Attack,true),
                "RAGE keeps PointRoute disabled during an active bomb");
        // RAGE 3-step pickup chain prefers the denser high-value cluster.
        std::vector<Item> cluster{
            {{150,350},{0,0},1},
            {{232,350},{0,0},1},{{244,344},{0,0},1},{{256,338},{0,0},1}
        };
        auto pick=scoring::pickup({192,350},4.f,cluster,128,nullptr,scoring::Rules::forGame(true,3,false),true);
        require(pick && pick->x>220.f,"RAGE chains into the denser multi-item cluster");
        // RAGE prioritizes power carriers when below 128 power.
        std::vector<Enemy> powerPair{
            {{130,110},{0,0},{24,24},16,false,true,true,1},
            {{254,110},{0,0},{24,24},16,false,true,true,4}
        };
        require(planAttack({192,350},4.f,powerPair,0,nullptr,true).enemy==&powerPair[1],
                "RAGE prioritizes full-power carriers while building power");
        // RAGE focuses when aligned on a boss and unfocuses to snap back when displaced.
        Enemy boss{{192,110},{0,0},{56,56},8000,true,true,true,-2};
        Intent aligned{{0,0},Objective::Attack,Vec{192,260}};
        Intent shifted{{1,0},Objective::Attack,Vec{250,260}};
        require(preferFocus({192,300},{},aligned,{},0.f,true,&boss),
                "RAGE holds focus when aligned on the boss");
        require(!preferFocus({150,300},{},shifted,{},0.f,true,&boss),
                "RAGE releases focus to snap back onto a moving boss");
    }

    {
        auto decide=[](const State& s,bool score,bool human,bool rage,bool oneCC) {
            AutoPilot pilot;
            return pilot.decide(s,obstacles(s.bullets,s.enemies),0.,score,human,false,true,rage,oneCC);
        };
        auto sameRoute=[](const navigation::Decision& a,const navigation::Decision& b) {
            if(a.direction!=b.direction || a.focus!=b.focus || a.safeFrames!=b.safeFrames ||
               !a.path.target || !b.path.target || a.path.target->x!=b.path.target->x ||
               a.path.target->y!=b.path.target->y || a.path.count!=b.path.count || a.path.count<2) return false;
            for(int i=0;i<a.path.count;++i)
                if(a.path.points[i].x!=b.path.points[i].x || a.path.points[i].y!=b.path.points[i].y) return false;
            return true;
        };
        State fight=opening();
        fight.power=128;
        fight.enemies={{{192,100},{},{56,56},8000,true,true,true,-2}};
        const auto base=decide(fight,true,false,true,true);
        const auto rage=decide(fight,true,false,true,false);
        // The near drop can pull the firing target. The pair just outside the
        // firing lane can bias the route search even if the target stays put.
        fight.items={{{209,368},{},1},{{216,315},{},1},{{218,315},{},1}};
        require(sameRoute(base,decide(fight,true,false,true,true)) &&
                !sameRoute(rage,decide(fight,true,false,true,false)),
                "1CC protects both the boss target and the route from tempting RAGE blue drops");
        require(sameRoute(decide(fight,false,false,true,false),decide(fight,false,false,false,false)),
                "RAGE without Score priority follows the plain route");
        auto skipsHumanizer=[&](bool useRage,bool oneCC) {
            AutoPilot pilot;
            auto movement=pilot.decide(fight,obstacles(fight.bullets,fight.enemies),0.,true,true,false,true,useRage,oneCC);
            return pilot.style.objective==Objective::Manual && sameRoute(movement,decide(fight,true,false,useRage,oneCC));
        };
        require(skipsHumanizer(true,false) && skipsHumanizer(false,true) && skipsHumanizer(true,true),
                "RAGE, 1CC and their combination each bypass Humanizer for the entire route");
    }

    // Both rays fire at frame 18 and cross at frame 30.
    {
        constexpr float down=1.570796327f;
        Laser a{};
        a.origin={262,108}; a.angle=down-.36f; a.turn=.012f;
        a.end=a.maxLength=500; a.width=24; a.startTime=18; a.duration=46;
        Laser b=a; b.angle=down+.36f; b.turn=-a.turn; b.slot=1;
        navigation::Forecast pair({}, {b,a});
        const Vec middle{262,341},left{170,341},right{354,341};
        auto penalty=[&](Vec at,int frame) {return pair.telegraphPenalty(at,at,frame,1.25f,true);};
        require(pair.pairs.size()==1 && pair.telegraphs.empty() && penalty(middle,0)>0 &&
                penalty(left,0)==0 && penalty(right,0)==0 && penalty(middle,18)==0,
                "A closing laser pair discourages its interior once while leaving both exits open");
        require(pair.clearance(middle,middle,17,1.25f)>0 && pair.clearance(middle,middle,30,1.25f)<=0,
                "Pair warnings are passable until the actual rotating rays reach the player");
        auto unpaired=[](Laser first,Laser second) {
            navigation::Forecast rays({}, {first,second});
            SweepSurvival flank;
            auto goal=flank.update({252,341},{first,second},1);
            return goal && goal->x>252 && rays.pairs.empty() && rays.telegraphs.size()==
                navigation::Forecast({}, {first}).telegraphs.size()+navigation::Forecast({}, {second}).telegraphs.size();
        };
        Laser other=b; other.startTime++;
        require(unpaired(a,other),"Staggered warning times keep both individual laser forecasts");
        other=b; other.turn=-.004f;
        require(unpaired(a,other),"A slowly turning neighbor cannot consume the fast beam's warning");
        other=b; other.duration=5;
        require(unpaired(a,other),"A ray that expires before crossing cannot close a pair");
        Laser outward=a; outward.turn=-a.turn; other=b; other.turn=-b.turn;
        require(unpaired(outward,other),"Diverging lasers keep separate warnings and nearest-flank steering");
        a.startTime=b.startTime=32;
        require(unpaired(a,b),"Lasers that cross before firing no longer trap the gap");
        a.startTime=b.startTime=18;
        // Use exact binary fractions so the crossing lands on the boundary.
        Laser first=a,second=b;
        first.angle=1.25f; second.angle=1.8125f;
        first.turn=.015625f; second.turn=-first.turn;
        require(unpaired(first,second),"Meeting at activation leaves no closing interval after the warning");
        // Near the right wall the shorter clamped destination is across the
        // cone, so the pair must override the normal single-beam choice.
        SweepSurvival paired,single;
        const auto outer=paired.update({252,341},{a,b},1);
        const auto nearest=single.update({252,341},{a},1);
        require(outer && nearest && outer->x<252 && nearest->x>252,
                "SweepSurvival exits on the player's side of the closing cone");
    }
    {
        constexpr float down=1.570796327f;
        Laser a{};
        a.origin={100,103}; a.angle=down-.52f; a.turn=.016f; a.start=20;
        a.end=a.maxLength=520; a.width=24; a.startTime=22; a.duration=50;
        Laser b=a; b.angle=down+.52f; b.turn=-a.turn; b.slot=1;
        const Vec leftWall{34,350}, climb{34,220}, wideExit{230,350};
        auto penalty=[](const navigation::Forecast& fc,Vec p,int frame=0) {
            return fc.telegraphPenalty(p,p,frame,1.25f);
        };
        navigation::Forecast pinch({}, {a,b});
        require(pinch.walls.size()==1 && penalty(pinch,leftWall)>penalty(pinch,climb) &&
                penalty(pinch,wideExit)==0 && penalty(pinch,leftWall,73)==0,
                "A closing pair reserves climbing time only on the wall that will be pinched");
        a.phase=b.phase=1; a.timer=b.timer=20;
        a.angle+=42*a.turn; b.angle+=42*b.turn;
        navigation::Forecast reopened({}, {a,b});
        require(!navigation::closingBeams(a,b) && penalty(reopened,leftWall)>0,
                "The wall remains threatened after the two active rays cross");
        a.end=b.end=a.maxLength=b.maxLength=240; a.origin.x=b.origin.x=192;
        require(navigation::Forecast({}, {a,b}).walls.empty(),
                "Short rays that end before the wall do not force a climb");
        a.phase=0; a.timer=0; a.end=a.maxLength=520; a.angle=down-a.startTime*a.turn;
        b.phase=2;
        navigation::Forecast single({}, {a,b});
        const Vec behind{216,320}, ahead{168,320};
        require(penalty(single,behind)<penalty(single,ahead) && single.clearance(ahead,behind,0,1.25f)>0,
                "A lone beam favors crossing the warning to the trailing side even with an expired neighbor");
        a.turn=-a.turn; a.angle=down-a.startTime*a.turn;
        navigation::Forecast reverse({}, {a});
        require(penalty(reverse,behind)>penalty(reverse,ahead) && penalty(reverse,behind,22)==0,
                "Reversing the rotation mirrors the escape preference until activation");
    }

    // 1CC survival tests (safe boss distance, bounce guard, warning arc, thin laser routing).
    {
        AutoPilot one;
        State s=opening(); s.power=128;
        s.enemies={{{192,100},{0,0},{56,56},12000,true,true,true,-2}};
        s.bullets.assign(70,{{192,150},{0,2.5f},3.f});
        one.decide(s,{},0.0,true,false,false,false,true,true);
        require(one.intent.objective==Objective::Attack && one.intent.target->y>=345.f,
                "1CC holds generous reading distance below Stage 5/6 bosses even with RAGE");
        // Wall-bounce bullet already moving away from the left wall does not double-bounce offscreen.
        Bullet away{{-1.5f,200},{2.f,0},3.f,0,1,0x0400u};
        away.speed=away.curSpeed=2.f; away.angle=0.f; away.exLimit=1;
        Bullet next=stepBullet(away,{192,350});
        require(next.v.x>0 && next.exCounter==0,
                "Wall-bouncing bullet moving inward does not double-bounce off the same wall");
        // Thin rotating boss laser with high tip sweep speed activates flank escape; slow ones do not.
        SweepSurvival surv;
        Laser slowRot{};
        slowRot.origin={192,100}; slowRot.angle=1.2f; slowRot.turn=0.005f;
        slowRot.end=slowRot.maxLength=500; slowRot.width=24; slowRot.phase=1; slowRot.duration=60;
        require(!surv.update({192,350},{slowRot},1),
                "Slow thin rotating lasers stay in the 50-frame route planner instead of forcing corners");
        Laser fastRot=slowRot; fastRot.turn=0.015f;
        require(surv.update({192,350},{fastRot},2).has_value(),
                "Fast-sweeping rotating lasers trigger flank escape before outrunning the player");
        // Rotating warning laser reserves swept-arc telegraph slices ahead of activation.
        fastRot.phase=0; fastRot.startTime=22; fastRot.timer=0;
        navigation::Forecast arc({}, {fastRot}, false, {192,350}, true);
        require(arc.telegraphs.size()>1,
                "Rotating warning laser reserves multiple swept-arc telegraph slices");
        // 1CC clears warning beam cleanly across the full 50-frame horizon.
        fastRot.startTime=12;
        navigation::Forecast arcNear({}, {fastRot}, false, {192,350}, true);
        auto dodge=navigation::choose({192,350},4,2,1.25f,arcNear,{192,350},{},true,false,{},.22f,{},true,
                                      nullptr,nullptr,nullptr,false,true,true,&s.enemies[0],false,true,true);
        require(dodge.safeFrames==navigation::horizon && std::abs(dodge.path.points[dodge.path.count-1].x-192.f)>8.f,
                "1CC leaves rotating warning beam path before activation");
        // 1CC BossEntry requires wider clearance from the arriving boss.
        State d=opening(); d.player={192,295}; d.dialogue=true;
        d.arrivingBoss=Enemy{{192,128},{0,0},{56,56},15000,true,false,false,-2};
        require(!BossEntry::clear(d,true),"1CC demands wider clearance from arriving boss during dialogue");
        // Verified th06nc.exe bounce flags: 0x0400 bounces off all 4 walls (including bottom y>=448),
        // while 0x0800 bounces off left/right/top only and continues past the bottom edge.
        Bullet b4{{192,449},{0,3},3.f,0,1,0x0400u};
        b4.speed=b4.curSpeed=3.f; b4.angle=1.5707963f; b4.exLimit=1;
        b4=stepBullet(b4,{192,350});
        require(b4.v.y<0 && b4.exCounter==1,"0x0400 bullet bounces upward off the bottom wall");
        Bullet b3{{192,449},{0,3},3.f,0,1,0x0800u};
        b3.speed=b3.curSpeed=3.f; b3.angle=1.5707963f; b3.exLimit=1;
        b3=stepBullet(b3,{192,350});
        require(b3.v.y>0 && b3.exCounter==0,"0x0800 bullet does not bounce off the bottom wall");
        // 0x0001 initial burst uses curSpeed when present.
        Bullet burst{{192,100},{0,2},3.f,0,1,0x0001u};
        burst.speed=1.f; burst.curSpeed=4.f; burst.angle=1.5707963f;
        burst=stepBullet(burst,{192,350});
        require(std::abs(burst.v.y-9.f)<.01f,"0x0001 speed burst uses curSpeed matching th06nc.exe");
        // 1CC treats spawn-animation bullets as collidable from frame 1 (ANM may finish early).
        Bullet wake{{192,350},{0,0},4.f,0,2,0};
        navigation::Forecast wakeFc({wake},{},false,{192,350},true);
        require(wakeFc.frames[0].bullets[0].state==2 && wakeFc.frames[1].bullets[0].state==1,
                "1CC activates spawn-animation bullets conservatively at frame 1");
        // Thin fast rotating boss laser picks the nearer safe flank and stays below the top wall.
        SweepSurvival thinSurv;
        Laser thinRot{};
        thinRot.origin={262,108}; thinRot.angle=1.35f; thinRot.turn=.012f;
        thinRot.end=thinRot.maxLength=500; thinRot.width=24; thinRot.phase=1; thinRot.duration=46;
        auto flankGoal=thinSurv.update({252,341},{thinRot},1);
        require(flankGoal && flankGoal->x>300.f && flankGoal->y>=180.f && flankGoal->y<=260.f,
                "Thin rotating laser picks nearer flank without driving into y=72 top-wall rings");
        // Royal Flare yields to SweepSurvival when fast rotating beams threaten the center.
        AutoPilot flareBot;
        State fs=opening(); fs.power=128; fs.spellKey="ST_ECLDATA7_SUB23_0";
        fs.enemies={{{192,104},{0,0},{56,56},2400,true,true,true,-2}};
        Laser flareL=thinRot; flareL.origin={192,104}; flareL.width=40;
        fs.lasers={flareL};
        flareBot.decide(fs,{},0.0,true,false,false,false,true,true);
        require(flareBot.intent.objective==Objective::Survive,
                "Royal Flare yields to flank escape during fast sweeping lasers");
        // Zero-survival fallback rejects stepping straight into a frame-0 bullet.
        navigation::Forecast zeroFc({{{195,350},{0,-4},3.f}},{},false,{192,350},true);
        auto zeroDec=navigation::choose({192,350},4.f,2.f,1.25f,zeroFc,{240,350},{1,0},false,false);
        require(zeroDec.direction.x<=0,"Zero-survival fallback avoids walking into a frame-0 bullet");
    }
}
