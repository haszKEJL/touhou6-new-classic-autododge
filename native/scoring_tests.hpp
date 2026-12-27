#pragma once
#include "navigation.hpp"

template<class Require> void scoringTests(Require require) {
    Vec p{192,350};
    std::vector<Item> blue{{{280,240},{0,1},1}};
    auto normal=intention(p,4,blue,{},{},false,true);
    auto scoring=intention(p,4,blue,{},{},false,true,128,true);
    require(normal.objective==Objective::Wait && scoring.objective==Objective::Collect && scoring.target->y<330,
        "Score priority collects blue points above the normal lower collection lane");
    require(intention(p,4,blue,{}, {1,0},true,false,128,true).objective==Objective::Manual,
        "Score priority never overrides manual F7 steering");
    require(!scoring::pickup(p,4,{{{192,240},{0,4},1,true},{{192,230},{0,4},6,true}},128),
        "Already homing point and cancel-star items need no chase");
    auto rare=scoring::pickup(p,4,{{{192,340},{0,1},1},{{64,200},{0,1},5}},128);
    require(rare && rare->x==64,"Score priority preserves extra-life pickup priority");
    auto power=scoring::pickup(p,4,{{{192,340},{0,1},1},{{216,320},{0,1},2}},32);
    require(power && power->x==216,"Score priority still builds power from large power drops");
    require(!scoring::pickup(p,4,{{{192,420},{0,2},1}},128),
        "Do not chase a falling point that will leave before it can be caught");
    require(scoring::pickup({192,400},4,{{{192,420},{0,2},1}},128).has_value(),
        "Rescue a reachable falling point near the bottom");
    require(scoring::pickup({192,400},4,{{{192,420},{0,3},1}},128).has_value(),
        "The player's pickup box overlaps a fast falling point before the lower edge");
    require(!scoring::pickup({192,400},4,{{{192,432},{0,3},1}},128),
        "Respect the pickup box and lower playfield edge when a point falls too fast");
    SweepControl sweep;
    std::vector<Item> batch{{{160,180},{0,1},1},{{240,160},{0,1},0}};
    std::vector<Enemy> enemies{{{320,160},{},{24,24},20,false,true,true}};
    require(!sweep.update(0,p,0,batch,enemies,{}),"Normal autoplay keeps its small-batch combat behavior");
    require(!sweep.update(.1,p,0,batch,enemies,{}, {},true),
        "Finish active enemies before ascending for ordinary drops");
    require(sweep.update(.1,p,0,batch,{},{}, {},true),
        "New Classic score collection crosses POC without requiring full power once enemies clear");
    require(sweep.goal.y==112,"Score collection aims above the New Classic point-value threshold");
    std::vector<Item> coming{{{160,180},{0,-8},1,true},{{240,160},{0,-8},0,true}};
    require(sweep.update(1,{192,112},0,coming,enemies,{}, {},true),
        "Crossing POC begins a high collection hold instead of an immediate retreat");
    require(sweep.update(1.5,{192,112},0,coming,enemies,{}, {},true),
        "Hold above POC while attracted point items still need to arrive");
    require(!sweep.update(1.7,{192,112},0,{},enemies,{}, {},true),
        "Resume combat when the point batch has finished arriving");
    SweepControl danger;
    danger.update(0,{192,112},128,coming,{}, {},{},true);
    require(!danger.update(.1,{192,112},128,coming,{},{{{205,112},{-1,0},4}}, {},true),
        "New danger cancels the high score hold before contact");
    SweepControl urgent;
    require(!urgent.update(0,{192,400},128,{{{192,420},{0,2},1},{{160,100},{0,1},1}}, {},{}, {},true),
        "Rescue reachable bottom drops before committing to top collection");
    require(urgent.score.rescue && urgent.score.rescue->y>420,
        "Aim at the predicted interception instead of switching to the high drop");
    urgent.cancel();
    require(!urgent.score.rescue,"Cancel discards any pending score interception");
    std::vector<Item> wave{{{192,383},{0,1.5f},0},{{40,308},{0,2},1},{{320,308},{0,2},1}};
    require(urgent.update(0,p,128,wave,{}, {},{},true) && !urgent.score.rescue,
        "Do not give up a blue wave for one low power item");
    require(!urgent.update(.1,p,128,wave,{}, {},{},true,2),
        "Forced slow movement rules out a climb that would miss the whole wave");
    auto chain=scoring::pickup(p,4,{{{160,350},{},1},{{230,350},{},1},{{240,350},{},1}},128);
    require(chain && chain->x==230,"Two consecutive interceptions outweigh a slightly closer single point");
    auto lastPower=scoring::pickup(p,4,{{{192,340},{},1},{{212,340},{},0}},127);
    require(lastPower && lastPower->x==212,"A small power item can complete MAX power");
    Enemy boss{{192,60},{},{24,24},500,true,true,true};
    require(intention(p,4,{{{340,300},{0,1},0}},{boss},{},false,true,128,true).objective==Objective::Attack,
        "Stay on the boss instead of crossing the screen for a single small power item");
    require(!scoring::pickup(p,4,{{{192,350},{},6}},128),"Skip stars even before the homing flag appears");
    SweepControl flank;
    require(flank.update(0,p,128,{{{80,160},{0,1},1}}, {},{{{192,250},{},20}}, {},true) && flank.goal.x!=192,
        "Score collection finds a clear ascent column around a blocking enemy body");
    require(flank.update(.1,p,128,blue,{},{{flank.goal,{},12}}, {},true) && flank.goal.x==192,
        "Replan the ascent immediately when a new obstacle blocks the chosen lane");
    Laser across;across.origin={0,240};across.angle=0;across.end=across.maxLength=384;
    across.width=16;across.phase=1;across.duration=300;
    SweepControl blocked;
    require(!blocked.update(0,p,128,batch,{}, {},{across},true),
        "A laser covering the ascent cancels the score sweep");
    across.phase=0;across.startTime=18;
    require(!blocked.update(.1,p,128,batch,{}, {},{across},true),
        "Score ascent accounts for a warning laser becoming active during travel");
    SweepControl stars;
    require(!stars.update(0,p,128,{{{180,200},{0,-5},6,true},{{200,200},{0,-5},6,true}}, {},{}, {},true),
        "Homing cancel stars alone never trigger an unnecessary ascent");
    require(!stars.update(.1,p,128,{{{0,430},{0,3},1}}, {},{}, {},true),
        "A point expiring before POC arrival cannot justify an empty score ascent");
    require(sweep.update(3,p,128,batch,{}, {},{},true),"Score collection can begin a later batch after cooldown");
    sweep.cancel();
    require(!sweep.ascending && sweep.score.phase==scoring::Sweep::Phase::Idle,
        "Pause, disable and card strategies cancel both score ascent and collection hold");

    const auto luna=scoring::Rules::forGame(true,3,false),card=scoring::Rules::forGame(true,3,true);
    for(int level:{-1,0,1,2,3,4}) {
        require(scoring::Rules::forGame(true,level,false).lunatic==(level==3) &&
            !scoring::Rules::forGame(false,level,false).lunatic,"Only Score priority on Lunatic sets the Lunatic flag");
    }
    // Expected awards at the last full-value height, the first lower
    // height, and well below the collection line. Power bonus in thousands.
    struct Payout { int maximum,at128,at350; float bonus128; };
    constexpr Payout payouts[]={{100000,60000,37800,6.4f},{100000,60000,37800,12.8f},
                                {150000,100000,60040,15.36f},{200000,150000,90060,19.2f},
                                {300000,200000,111200,25.6f}};
    for(int level=0;level<5;++level) {
        const auto rules=scoring::Rules::forGame(true,level,false);
        const auto& expected=payouts[level];
        require(scoring::bluePoints(level,127.99f)==expected.maximum &&
                scoring::bluePoints(level,128.f)==expected.at128 &&
                scoring::bluePoints(level,350.9f)==expected.at350,
                "Each difficulty uses the correct integer item height, cutoff and decline");
        require(std::abs(rules.value(1,128.f,0)-expected.at128*.001f)<.001f &&
                std::abs(rules.value(1,128.f,128)-expected.at128*.001f-expected.bonus128)<.001f &&
                rules.value(0,128.f,128)==51.2f && rules.holdY()==(level>=3 ? 100.f:112.f),
                "Each difficulty applies its own stage power multiplier and collection height");
    }
    require(scoring::bluePoints(-1,100)==0 && scoring::bluePoints(5,100)==0 &&
            scoring::Rules::forGame(true,-1,false).value(1,150,128)==scoring::Rules{}.value(1,150,128) &&
            scoring::Rules::forGame(false,4,false).value(1,150,128)==scoring::Rules{}.value(1,150,128),
            "Unknown and disabled difficulties preserve the generic pickup fallback");
    require(navigation::PointRoute::enabled(luna,false,Objective::Sweep) &&
        !navigation::PointRoute::enabled(luna,true,Objective::Sweep) &&
        !navigation::PointRoute::enabled(card,false,Objective::Collect) &&
        !navigation::PointRoute::enabled(luna,false,Objective::Survive),
        "No collection rewards during spells, bombs or dedicated survival maneuvers");
    require(scoring::lunaticPoints(127.99f)==200000 && scoring::lunaticPoints(128)==150000 &&
            scoring::lunaticPoints(350.9f)==90060,"Lunatic awards the item's integer contact height, including the 50k step");
    require(luna.value(1,127,128)>luna.value(1,128,128) && luna.value(1,250,128)>luna.value(1,250,0),
        "Include the power component of the Lunatic stage bonus");
    Item falling{{150,250},{.25f,2.94f},1};
    auto advanced=scoring::position(falling,10);
    require(advanced.x==152.5f && std::abs(advanced.y-279.91f)<.001f &&
        std::abs(scoring::position(falling,scoring::expires(falling)).y-452)<.001f,
        "Project the acceleration, terminal speed and last reachable height of a drop");
    SweepControl lunaHold;
    require(lunaHold.update(0,{192,122},128,coming,{}, {},{},true,4,1.25f,luna) && lunaHold.goal.y==100,
        "Keep enough height for the item itself to cross before contact");
    std::vector<Bullet> closing{{{192,50},{0,3},3}};
    require(lunaHold.update(.1,{192,100},128,coming,{},closing,{},true,4,1.25f,luna) &&
        lunaHold.goal.x!=192 && lunaHold.goal.y==100,"Move aside while waiting for homing points in a closing lane");
    require(!lunaHold.update(.2,{192,100},128,coming,{boss}, {},{},true,4,1.25f,card) &&
        !lunaHold.update(.3,p,128,batch,{boss},{},{},true,4,1.25f,card),
        "Stop a high hold or ascent when a Lunatic spell begins");
    require(intention(p,4,{{{340,300},{},1},{{192,140},{},1}},{boss},{},false,true,128,true,card).objective==Objective::Attack &&
        intention(p,4,{{{260,320},{},5}},{boss},{},false,true,128,true,card).objective==Objective::Collect,
        "Protect the boss firing lane on a spell while allowing an extra life");
    std::vector<Bullet> curtain;
    for(int x=0;x<=384;x+=8) curtain.push_back({{float(x),240},{0,1},3});
    std::vector<Item> pair{{{120,120},{0,1},1},{{300,130},{0,1},1}};
    SweepControl weave;
    require(!weave.update(0,p,128,pair,{},curtain,{across},true,4,1.25f,luna) &&
             weave.update(.1,p,128,pair,{},curtain,{},true,4,1.25f,luna),
        "A warning laser blocks the alternate Lunatic ascent even with an open landing");
    require(!weave.update(.6,p,128,pair,{},curtain,{},true,4,1.25f,luna) &&
            !weave.update(.7,p,128,pair,{}, {},{},true,4,1.25f,luna),
        "Back off after a stalled climb and allow time for local interceptions");
    navigation::PointRoute points({{p,{},1},{p,{},1,true},{p,{},0}},p,4,Objective::Collect);
    navigation::Node branch;
    points.visit(branch,p,0);
    float earned=branch.pickupGain;
    points.visit(branch,p,1);
    require(points.count==1 && earned>0 && branch.pickupGain==earned,"Count a free blue once and exclude homing and power drops");
    std::vector<Item> crowded(50,{{290,350},{},1});
    crowded.push_back({p,{},1});
    navigation::PointRoute nearby(crowded,p,4,Objective::Collect);
    navigation::Node immediate;
    nearby.visit(immediate,p,0);
    require(nearby.count==navigation::PointRoute::limit && immediate.pickupGain>0,
        "Late pool slots can still displace distant drops when the pickup budget is full");
    navigation::PointRoute rising({{p,{},1}},p,4,Objective::Sweep);
    navigation::Node earlyGrab,above;
    rising.visit(earlyGrab,p,0);
    rising.visit(above,{192,120},0);
    rising.visit(above,p,1);
    require(earlyGrab.pickupGain<0 && above.pickupGain==0,"Avoid premature collection and stop free-fall estimates at auto-collect");
    // Compare the accelerated search to a full scan, including off-screen
    // crossings, fast shots, large bodies, and queries outside grid limits.
    for(int i=1;i<=180;++i) curtain.push_back({{float(i*47%512-64),float(i*43%600-100)},
        {float(i*17%47-23),float(i*71%63-31)},i%41==0 ? 44.f:float(1+i%6)});
    navigation::Forecast indexed(curtain,{across}),reference=indexed;
    reference.grids.clear();
    bool sameClearance=!indexed.grids.empty();
    for(int f=0;f<navigation::horizon;++f) for(int i=0;i<32;++i) {
        Vec from{float((i*48+f)%385),float((f*48+i*27)%481)},to{from.x-10,from.y+float(i%12)};
        float r=i%7==0 ? 12.f:i%3 ? 2.05f:11.f;
        sameClearance=sameClearance && indexed.clearance(from,to,f,r)==reference.clearance(from,to,f,r);
    }
    navigation::Forecast trailIndexed(curtain,{},true),trailRef=trailIndexed;
    trailRef.grids.clear();
    bool sameTrail=!trailIndexed.grids.empty();
    for(int f=0;f<navigation::horizon;++f) for(int i=0;i<16;++i) {
        Vec from{float((i*48+f)%385),float((f*48+i*27)%481)},to{from.x-6,from.y+float(i%8)};
        sameTrail=sameTrail && trailIndexed.clearance(from,to,f,2.05f)==trailRef.clearance(from,to,f,2.05f);
    }
    require(sameClearance && sameTrail,
        "The dense bullet index preserves full-scan clearance including accelerating Laevateinn rows");

    // Let the movement planner actually fly around falling items. A straight
    // climb here would collect them all below the point-value line.
    for(bool lunatic:{false,true}) for(bool smooth:{false,true}) {
        std::vector<Item> row;
        for(int i=0;i<4;++i) row.push_back({{198,290.f-32*i},{0,1.5f},1});
        Vec at=p;
        SweepControl climb;
        Humanizer style;
        Direction previous{};
        bool early=false;
        navigation::Forecast clear({},{});
        for(unsigned f=0;f<90 && at.y>=128;++f) {
            if(!climb.update(f/60.,at,128,row,{}, {},{},true,4,1.25f,{lunatic,false})) break;
            style.begin(f,Objective::Sweep);
            navigation::PointRoute route(row,at,4,Objective::Sweep);
            auto d=navigation::choose(at,4,2,1.25f,clear,climb.goal,toward(at,climb.goal,4),
                false,false,previous,.22f,{},false,smooth ? &style:nullptr,nullptr,lunatic ? &route:nullptr);
            style.remember(d.direction,d.focus);
            previous=d.direction;
            Vec v=velocity(d.direction,d.focus ? 2:4);
            at={at.x+v.x,at.y+v.y};
            for(auto& drop:row) {
                drop.p.y+=drop.v.y;
                drop.v.y=std::min(drop.v.y+.03f,3.f);
                if(at.y>=128 && std::abs(drop.p.x-at.x)<=20 && std::abs(drop.p.y-at.y)<=20) early=true;
            }
        }
        require(at.y<128 && !early && row.front().p.y<464,"Reach high collection before touching the blue column");
    }

    auto checkGraze=[&](const std::vector<Bullet>& bullets,bool enabled) {
        return navigation::choose(p,4,2,1.25f,navigation::Forecast(bullets,{}),{192,365},{0,1},
            true,false,{},.22f,{},false,nullptr,enabled ? &bullets:nullptr);
    };
    std::vector<Bullet> pass{{{200,328},{0,5},3}};
    auto base=checkGraze(pass,false),graze=checkGraze(pass,true);
    auto bonus=[&](const auto& action) {
        return navigation::grazeBonus(pass,p,velocity(action.direction,action.focus ? 2:4),1.25f);
    };
    require(graze.safeFrames==navigation::horizon && graze.margin>=8 && bonus(graze)>bonus(base),
        "Prefer a near pass when a comparable full route has ample clearance");
    std::vector<Bullet> tight{{{201,350},{},3}};
    auto escape=checkGraze(tight,false),same=checkGraze(tight,true);
    require(escape.margin<8 && same.direction==escape.direction && same.focus==escape.focus,
        "Graze preference is inactive in tight gaps");
    require(navigation::grazeBonus({{{200,350},{0,5},3},{{192,320},{0,-5},3}},p,{},1.25f)==0,
        "Do not count bullets already nearby or moving away");
}
