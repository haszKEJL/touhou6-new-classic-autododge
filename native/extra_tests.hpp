#pragma once
#include "extra.hpp"
template<class Require> void extraTests(Require require) {
    const std::vector<Enemy> boss{{{192,96},{},{56,56},5000,true,true,true}};
    Vec p{192,365};
    for(const auto& profile:extraProfiles) {
        ExtraStrategy strategy;
        auto goal=strategy.update(profile.key,100,p,{},{},boss);
        require(goal && strategy.card==profile.card,"Each known Extra key selects its own strategy");
        require(goal->x>=(profile.card==ExtraCard::Laevateinn ? 8:16) && goal->x<=368 && goal->y>=(profile.card==ExtraCard::Laevateinn ? 16:20) && goal->y<=420,"Every card waypoint stays inside playfield");
    }
    require(!extraProfile("ST_ECLDATA6_SUB36_0"),"Other stages cannot accidentally select Extra strategies");
    require(!extraProfile("ST_ECLDATA7_SUB99_0"),"Unknown card uses general planner rather than guessed script");
    {
        ExtraStrategy end;
        constexpr auto wing="ST_ECLDATA7_EXEX1_0";
        auto g=end.update(wing,300,p,{{{192,300},{0,3},3}}, {},boss,true,true);
        require(g && end.finale() && end.evadeSide && g->x!=192,"Wing moves away from an incoming aimed stream");
        int side=end.evadeSide;
        end.update(wing,305,p,{}, {},boss,true,true);
        require(side==end.evadeSide,"Wing holds the chosen flank between samples");
        g=end.update(wing,318,p,{}, {},boss,true,true);
        require(!end.evadeSide && g->x==192,"Wing returns to the boss lane in a gap");
        g=end.update("ST_ECLDATA7_EXEX2_0",319,p,{{{165,354},{},3}}, {},boss,true,true);
        require(g && g->x>192,"Bloodstain avoids nearby stationary trails before they move");
        g=end.update("ST_ECLDATA7_EXEX3_0",330,p,std::vector<Bullet>(3,{{192,390},{0,1},2}),{},boss,true,true);
        require(g && !end.evadeSide && g->x==192 && g->y<320,"Heart clears stale side and ascends above bottom crystals");
    }
    ExtraStrategy laev;
    auto goal=laev.update("ST_ECLDATA7_SUB36_0",100,p,{},{},boss);
    require(goal && goal->x==192 && goal->y>96,"Laevateinn opens below boss instead of entering first swing");
    goal=laev.update("ST_ECLDATA7_SUB36_0",110,{36,200},{},{},boss);
    require(goal->y>96,"No premature upper escape before the opening swing");
    Laser sword; sword.origin={192,96}; sword.angle=1; sword.end=sword.maxLength=600;
    sword.width=80; sword.turn=.0392699f; sword.phase=1; sword.duration=500;
    goal=laev.update("ST_ECLDATA7_SUB36_0",120,{36,24},{},{sword},boss);
    require(goal->y==24 && goal->x==348,"After opening swing use upper route to the right");
    goal=laev.update("ST_ECLDATA7_SUB36_0",170,{82,24},{},{},boss);
    require(goal->x==348 && goal->y==24,"Do not descend just because a beam disappears");
    goal=laev.update("ST_ECLDATA7_SUB36_0",171,{82,150},{},{sword},boss);
    require(goal->x==348,"A child beam does not reset the strategic route");
    goal=laev.update("ST_ECLDATA7_SUB44_0",172,p,{},{},boss);
    require(goal->y==335 && laev.phase==0,"Changing cards resets previous route state");
    ExtraStrategy four;
    auto clones=boss; clones.push_back({{64,110},{},{32,32},400,false,true,true});
    goal=four.update("ST_ECLDATA7_SUB39_0",1,p,{},{},clones);
    require(goal->x==64,"Four of a Kind targets left damageable clone before central boss");
    ExtraStrategy maze;
    goal=maze.update("ST_ECLDATA7_SUB48_0",1,{192,216},{},{},boss);
    require(goal->x==192 && goal->y==330,"Maze waits below while boss enters from the top");
    ExtraStrategy clock;
    clock.update("ST_ECLDATA7_SUB57_0",1,p,{},{},boss);
    goal=clock.update("ST_ECLDATA7_SUB57_0",150,{192,240},{},{},boss);
    require(goal->x==192 && goal->y>240,"Clock retreats vertically before horizontal transition");
    sword.drift={2,0};
    goal=clock.update("ST_ECLDATA7_SUB57_0",151,{192,260},{},{sword},boss);
    require(goal->x==310,"Clock shifts right when laser formation moves right");
    ExtraStrategy none;
    goal=none.update("ST_ECLDATA7_SUB60_0",1,p,{},{},boss);
    require(goal->x==64 && goal->y==384,"Survival card starts from lower left");
    goal=none.update("ST_ECLDATA7_SUB60_0",2,{64,384},{},{},boss);
    require(goal->x==320 && goal->y==384,"Survival route moves across bottom first");
    goal=none.update("ST_ECLDATA7_SUB60_0",3,{320,384},{},{},boss);
    require(goal->x==320 && goal->y==72,"Survival route continues up right side");
    std::vector<Bullet> close{{{192,360},{0,1},3}};
    for(auto key:{"ST_ECLDATA7_SUB22_0","ST_ECLDATA7_SUB24_0","ST_ECLDATA7_SUB68_0"}) {
        ExtraStrategy strategy;
        goal=strategy.update(key,1,p,close,{},boss);
        require(goal->y>p.y,"Pressure triggers retreat in Selene, Stone and QED");
    }
    // Deterministic closed-loop regression: a wide warning activates after 18
    // frames. Replan each step and verify the selected speed and path remain safe.
    Vec current{192,350}; bool safe=true;
    Laser warning; warning.origin={192,0}; warning.angle=1.570796327f;
    warning.end=warning.maxLength=448; warning.width=80; warning.startTime=18; warning.duration=300;
    Direction last{};
    for(int frame=0;frame<30;++frame) {
        Laser now=warning;
        now.phase=frame<18 ? 0:1; now.timer=frame<18 ? frame:frame-18;
        navigation::Forecast forecast({},{now});
        auto move=navigation::choose(current,4,2,1.25,forecast,{192,350},{},true,false,last);
        Vec v=velocity(move.direction,move.focus ? 2.f:4.f);
        Vec next{current.x+v.x,current.y+v.y};
        if(laserClearance(current,next,1.25,{now},0)<=0) safe=false;
        current=next; last=move.direction;
    }
    require(safe,"Closed-loop route avoids activating beam without oscillating back into it");
    auto recovery=navigation::choose({192,350},4,2,1.25,navigation::Forecast({{{196,350},{},4}},{}),{192,350},{},true,false);
    require(recovery.safeFrames==0 && recovery.direction.x<0,"Overlapping threat does not freeze invulnerable player in place");
    const std::vector<Enemy> centered{{{192,220},{},{56,56},5000,true,true,true}};
    ExtraStrategy circling;
    current={192,310}; last={};
    float travelled=0; float before=std::atan2(current.y-220,current.x-192);
    bool stayedInside=true;
    for(int frame=1;frame<=400;++frame) {
        std::vector<Bullet> ring;
        float gap=1.570796327f-frame*.02f;
        for(int i=0;i<120;++i) {
            float theta=i*6.283185307f/120;
            if(std::abs(std::remainder(theta-gap,6.283185307f))>.7f)
                ring.push_back({{192+90*std::cos(theta),220+90*std::sin(theta)},{},2});
        }
        auto destination=circling.update("ST_ECLDATA7_SUB48_0",frame,current,ring,{},centered);
        auto move=navigation::choose(current,4,2,1.25,navigation::Forecast(ring,{}),*destination,{},true,false,last,.8f,circling.orbitLane());
        Vec v=velocity(move.direction,move.focus ? 2.f:4.f);
        current={current.x+v.x,current.y+v.y}; last=move.direction;
        stayedInside=stayedInside && std::hypot(current.x-192,current.y-220)<125;
        float angle=std::atan2(current.y-220,current.x-192);
        travelled-=std::remainder(angle-before,6.283185307f); before=angle;
    }
    require(travelled>6 && stayedInside,"Maze follows a rotating gap for a full INNER orbit");
    ExtraStrategy fighting; current={40,24}; last={};
    for(int frame=1;frame<=140;++frame) {
        auto destination=fighting.update("ST_ECLDATA7_SUB50_0",frame,current,{},{},boss);
        auto move=navigation::choose(current,4,2,1.25,navigation::Forecast({{{192,96},{},30}},{}),*destination,{},true,false,last);
        Vec v=velocity(move.direction,move.focus ? 2.f:4.f);
        current={current.x+v.x,current.y+v.y}; last=move.direction;
    }
    require(current.y>330 && std::abs(current.x-192)<35,"Starbow closed-loop escapes upper corner into firing lane");
    ExtraStrategy unknown;
    goal=unknown.update("ST_ECLDATA7_SUB48_0",1,{40,24},{},{},{});
    require(goal->y==365 && !unknown.haveAngle,"Missing boss cannot start orbit around guessed upper pivot");
    ExtraStrategy returnRoute;
    Laser returningSword=sword; returningSword.angle=-1.4f; returningSword.turn=-.0392699f;
    returnRoute.update("ST_ECLDATA7_SUB36_0",1,{36,24},{},{returningSword},boss);
    returnRoute.phase=3;
    returnRoute.update("ST_ECLDATA7_SUB36_0",2,{348,24},{},{returningSword},boss);
    current={348,24}; last={}; bool bodySafe=true;
    for(int frame=60;frame<200;++frame) {
        auto destination=returnRoute.update("ST_ECLDATA7_SUB36_0",frame,current,{},{},boss);
        navigation::Forecast obstacles({{{192,96},{},30}},{});
        auto move=navigation::choose(current,4,2,1.25,obstacles,*destination,{},true,false,last);
        Vec v=velocity(move.direction,move.focus ? 2.f:4.f);
        Vec next{current.x+v.x,current.y+v.y};
        bodySafe=bodySafe && obstacles.clearance(current,next,0,1.25)>0;
        current=next; last=move.direction;
    }
    require(bodySafe && current.y>165 && std::abs(current.x-192)<30,"Laevateinn closed-loop returns below boss without body collision");
    ExtraStrategy jitter;
    for(int frame=1;frame<=100;++frame)
        jitter.update("ST_ECLDATA7_SUB48_0",frame,{192.f+(frame%2 ? 4.f:-4.f),340},{},{},centered);
    require(jitter.phase==0 && jitter.orbit<.2f,"Maze oscillation does not count as completed revolutions");
    ExtraStrategy wide;
    goal=wide.update("ST_ECLDATA7_SUB48_0",1,{192,390},{},{},centered);
    require(std::hypot(goal->x-192,goal->y-220)<91,"Maze returns to inner ring after displacement");
    Laser parent; parent.origin={192,96}; parent.angle=-1; parent.turn=-.0392699f;
    parent.end=parent.maxLength=600; parent.width=24; parent.phase=0; parent.startTime=60; parent.timer=20; parent.duration=80;
    Laser child=parent; child.angle=-.96f; child.width=12; child.phase=1; child.timer=1; child.duration=6; child.turn=0;
    auto futureRay=laserSegment(parent,12);
    Vec exposed{parent.origin.x+(futureRay.second.x-parent.origin.x)*.2f,parent.origin.y+(futureRay.second.y-parent.origin.y)*.2f};
    require(navigation::Forecast({},{parent,child},true).clearance(exposed,exposed,12,1.25)<0,
        "Observed short rays are forecast while the parent sword still warns");
    require(navigation::Forecast({},{parent},true).clearance(exposed,exposed,12,1.25)>0,
        "A warning without observed damaging children remains non-colliding");
    // Geometry measured in th6_01 around the first fatal returning swing.
    ExtraStrategy recordedSwing;
    auto movingBoss=boss; movingBoss[0].p={104.882f,59.4351f};
    Laser observed=parent; observed.origin=movingBoss[0].p;
    observed.angle=-1.06029f; observed.turn=-.0392699f; observed.timer=23;
    recordedSwing.update("ST_ECLDATA7_SUB36_0",1,{36,24},{},{},movingBoss);
    recordedSwing.phase=3;
    goal=recordedSwing.update("ST_ECLDATA7_SUB36_0",2,{348,24},{},{observed},movingBoss);
    require(goal->y>movingBoss[0].p.y && recordedSwing.phase==4,
        "Recorded returning sword triggers descent while still warning");
    // NC card 122, frame 1376. Position and geometry from the saved game
    // state, movement estimated from the boss and consecutive trail origins.
    Laser vertical{{123.955f,47.3877f},{-3.95459f,.112347f},1.5708f,0,32,400,368,0,24,1,45,60,800};
    Laser ray{{127.996f,47.2728f},{},1.5708f,0,32,420,388,0,12,1,1,1,6};
    auto sweepBoss=boss; sweepBoss[0].p=vertical.origin;
    ExtraStrategy missedCorner;
    goal=missedCorner.update("ST_ECLDATA7_SUB36_0",1376,{315,24},{},{vertical,ray},sweepBoss);
    require(missedCorner.phase==3 && goal->y<=24 && goal->y>=16,"Recover missed corner from a left-moving vertical blade");
    goal=missedCorner.update("ST_ECLDATA7_SUB36_0",1410,{315,24},{},{observed},movingBoss);
    require(missedCorner.phase==4 && goal->y>100,"Descend after recovering the return leg");
    ExtraStrategy late;
    goal=late.update("ST_ECLDATA7_SUB36_0",1410,{315,24},{},{observed},movingBoss);
    require(late.phase==4 && goal->y>100,"Joining during a returning turn does not require the rightmost boss sample");
    goal=late.update("ST_ECLDATA7_SUB36_0",100,{192,365},{},{},boss);
    require(late.phase==0 && !late.swordOpeningDone,"Retry clears the previous sword cycle");
    // Tilt the same sword so that the last 20 units fall on the playfield.
    vertical.angle=ray.angle=1.f;
    vertical.drift={-2,0};
    Vec tip{vertical.origin.x-24+416*std::cos(1.f),vertical.origin.y+416*std::sin(1.f)};
    require(navigation::Forecast({},{vertical,ray},true).clearance(tip,tip,12,1.25f)<0 &&
            navigation::Forecast({},{vertical,ray},false).clearance(tip,tip,12,1.25f)>0,
            "Laevateinn uses the longer child ray for predicted hits beyond the sword tip");
    ray.phase=0; ray.timer=0;
    require(navigation::Forecast({},{vertical,ray},true).clearance(tip,tip,12,1.25f)<0,
            "A newly spawned short warning forecasts its upcoming trail");
    Bullet row{{363.78f,40},{-.9f,0},2,30};
    Vec crossing{327.78f,40};
    require(navigation::Forecast({row},{},true).clearance(crossing,crossing,30,1.25f)<0 &&
            navigation::Forecast({row},{},false).clearance(crossing,crossing,30,1.25f)>0,
            "Accelerating horizontal rows arrive before the constant-speed forecast");
    require(std::abs(navigation::predictRow({{10,40},{2.1f,0},2,90},20).v.x-2.22f)<.001f &&
            navigation::predictRow({{10,40},{-.3f,0},2,10},20).v.x==-.3f,
            "Respect top speed and avoid accelerating the slow initial drift");
    ExtraStrategy travel;
    travel.update("ST_ECLDATA7_SUB36_0",1,{36,24},{},{},boss);
    Laser opening=parent; opening.turn=.0392699f; opening.angle=.5f;
    travel.update("ST_ECLDATA7_SUB36_0",2,{36,24},{},{opening},boss);
    goal=travel.update("ST_ECLDATA7_SUB36_0",100,{100,24},{},{},boss);
    require(goal->x==348 && goal->y==24,"Gap after opening sword is used to cross right, not descend");
    ExtraStrategy reversal;
    std::vector<Bullet> emitted{{{192,240},{0,1},2}};
    reversal.update("ST_ECLDATA7_SUB48_0",1,{192,310},emitted,{},centered);
    for(unsigned frame=2;frame<30;++frame) reversal.update("ST_ECLDATA7_SUB48_0",frame,{192,310},{},{},centered);
    require(reversal.phase==0,"Maze does not reverse in the pause before new emission");
    reversal.update("ST_ECLDATA7_SUB48_0",30,{192,310},emitted,{},centered);
    require(reversal.phase==1,"Maze reverses when emission resumes after a genuine pause");
    reversal.update("ST_ECLDATA7_SUB48_0",30,{192,310},emitted,{},centered);
    require(reversal.phase==1,"Repeated memory polls cannot reverse Maze twice");
    // Maze of Love in Score priority + RAGE disables orbiting and fights below the boss.
    ExtraStrategy mazeRage;
    goal=mazeRage.update("ST_ECLDATA7_SUB48_0",1,{192,310},emitted,{},centered,true,true);
    require(goal && goal->x==192 && goal->y>=360 && goal->y<=385 && !mazeRage.orbitLane(),
        "Maze of Love in RAGE shoots straight from below without orbiting");
    // Turning RAGE off restores orbit mode on the same card.
    goal=mazeRage.update("ST_ECLDATA7_SUB48_0",2,{192,310},emitted,{},centered,false,false);
    require(mazeRage.orbitLane().has_value(),"Maze of Love keeps orbiting when RAGE is off");
    // Laevateinn recovers from mid-cycle vertical sweep at boss.y<70 (th6_08.rpy regression).
    ExtraStrategy laevMid;
    auto lowBoss=boss; lowBoss[0].p={315.f,47.f};
    Laser vertLow=vertical; vertLow.origin={315.f,47.f}; vertLow.drift={-3.6f,0}; vertLow.angle=1.5707963f; vertLow.phase=1;
    goal=laevMid.update("ST_ECLDATA7_SUB36_0",1,{192,400},{},{vertLow},lowBoss,true,true);
    require(laevMid.phase==1 && goal->x==20 && goal->y==24,"Laevateinn escapes mid-cycle vertical blade to y=24 instead of camping at boss.y+100");
    // While already safely above (y=24) during the left-moving return, ride ahead/left of boss.
    ExtraStrategy laevTop;
    goal=laevTop.update("ST_ECLDATA7_SUB36_0",1,{348,24},{},{vertLow},lowBoss,true,true);
    require(laevTop.phase==3 && goal->x<lowBoss[0].p.x && goal->y<=24 && goal->y>=16,"Laevateinn crosses above the left-moving vertical blade before CCW return");
    // 1CC relaxes edge penalty when an Extra route intentionally targets y=24.
    auto topRoute=navigation::choose({192,36},4,2,1.25f,navigation::Forecast({},{},false,{192,36},true),
        {192,24},{0,-1},false,false,{},.22f,std::nullopt,false,nullptr,nullptr,nullptr,true,false,false,nullptr,false,true,true);
    require(topRoute.direction.y<0,"1CC climbs to Laevateinn safe upper lane y=24 when target is near top edge");
    // Extra bottom-DPS cards align/focus under RAGE while survival cards do not.
    AutoPilot extraBot;
    State xs{}; xs.player={192,375}; xs.fast=4; xs.slow=2; xs.radius=1.25f; xs.difficulty=4;
    xs.power=128; xs.active=true; xs.dialogue=false; xs.scene=2; xs.spell=120; xs.spellState=1;
    xs.spellKey="ST_ECLDATA7_SUB48_0";
    xs.enemies=centered;
    auto mazeDec=extraBot.decide(xs,{},0.0,true,false,false,false,true,true);
    require(extraBot.intent.objective==Objective::Extra && !extraBot.extra.orbitLane() && mazeDec.focus,
        "Autoplay focuses below Flandre on Maze of Love in Score priority + RAGE");
    xs.spellKey="ST_ECLDATA7_SUB36_0"; xs.enemies=lowBoss; xs.lasers={vertLow};
    extraBot.decide(xs,{},0.1,true,false,false,false,true,true);
    require(extraBot.intent.objective==Objective::Extra && extraBot.extra.phase==1 && extraBot.intent.target->y==24,
        "Autoplay executes Laevateinn upper-lane recovery in RAGE + 1CC");
    // Phase 4 CCW return emits a guideOnly 50-frame drop/right curve so the beam sees y=202 clearance.
    ExtraStrategy laevDrop;
    auto ccwBoss=boss; ccwBoss[0].p={140.f,68.f}; ccwBoss[0].v={1.3f,.3f};
    Laser ccwSword=parent; ccwSword.origin=ccwBoss[0].p; ccwSword.angle=-1.8f; ccwSword.turn=-.0392699f; ccwSword.phase=0; ccwSword.timer=35;
    laevDrop.update("ST_ECLDATA7_SUB36_0",739,{26,90},{},{ccwSword},ccwBoss,true,true);
    laevDrop.phase=4;
    goal=laevDrop.update("ST_ECLDATA7_SUB36_0",740,{26,90},{},{ccwSword},ccwBoss,true,true);
    auto laevLane=laevDrop.orbitLane();
    require(laevDrop.phase==4 && laevLane && laevLane->timed && laevLane->guideOnly &&
            laevLane->waypoints[0].y>180.f && laevLane->waypoints.back().x>100.f,
        "Laevateinn phase 4 guides straight down the left flank before turning right at y=202");
    // Phase 4 CCW return commits cleanly to a 32-frame clear left-flank drop for Reimu.
    AutoPilot dropBot;
    State ds{}; ds.player={20,108}; ds.fast=4; ds.slow=2; ds.radius=1.25f; ds.difficulty=4;
    ds.power=128; ds.active=true; ds.dialogue=false; ds.scene=2; ds.spell=122; ds.spellState=1;
    ds.spellKey="ST_ECLDATA7_SUB36_0"; ds.enemies=ccwBoss; ds.lasers={ccwSword};
    dropBot.extra.update(ds.spellKey,739,ds.player,{},ds.lasers,ds.enemies,true,true);
    dropBot.extra.phase=4;
    auto dropDec=dropBot.decide(ds,{},0.0,true,false,false,true,true,true);
    require(dropDec.direction.y>0 && !dropDec.focus && dropDec.safeFrames>=32 && dropDec.path.count>=33,
        "Autoplay commits fast straight drop in Laevateinn phase 4 when 32 frames stay clear");
    auto forcedDrop=dropBot.decide(ds,{},0.1,true,false,true,false,true,true);
    require(forcedDrop.focus,"Physical Shift still overrides Laevateinn fast drop commitment");
    // Phase 3 keeps y=16 when Flandre flies at y<60 (above her ContactBox top ~21.3).
    ExtraStrategy laevHigh;
    auto highBoss=boss; highBoss[0].p={384.f,40.f};
    laevHigh.update("ST_ECLDATA7_SUB36_0",599,{348,24},{},{},highBoss,true,true);
    laevHigh.phase=3;
    goal=laevHigh.update("ST_ECLDATA7_SUB36_0",600,{348,24},{},{},highBoss,true,true);
    require(goal && goal->y==16,"Laevateinn targets y=16 above Flandre's real ContactBox during phase 2/3");
    // Re-aiming knife scales uncertaintyPad upward with frame count in 1CC.
    Bullet reaim{{192,200},{0,4},4,0,1,0x0080u};
    reaim.speed=4; reaim.curSpeed=4; reaim.angle=1.5707963f; reaim.exInterval=5; reaim.exLimit=2;
    navigation::Forecast reaimFC({reaim},{},false,{260,365},true);
    require(reaimFC.frames[10].bullets[0].uncertaintyPad>0.f &&
            reaimFC.frames[30].bullets[0].uncertaintyPad>reaimFC.frames[10].bullets[0].uncertaintyPad &&
            reaimFC.frames[59].bullets[0].uncertaintyPad<=5.f,
        "1CC scales uncertaintyPad on re-aiming bullets over time up to 5px");
    // Shift focus hysteresis prefers retaining previousFocus on near-ties.
    navigation::Forecast openFC({},{},false,{192,350},false);
    auto keepFocus=navigation::choose({192,350},4,2,1.25f,openFC,{192,350},{},false,false,{},.22f,std::nullopt,false,nullptr,nullptr,nullptr,false,false,false,nullptr,false,false,false,true,false);
    require(keepFocus.focus,"Focus hysteresis keeps Shift on a stationary tie");
    // Phase 1 stays on the left wall when boss.x<40 and does not hijack into phase 3 while escaping on the left.
    ExtraStrategy laevLeft;
    auto leftBoss=boss; leftBoss[0].p={18.f,40.f};
    Laser leftVert=vertical; leftVert.origin={18.f,40.f}; leftVert.drift={-1.f,0}; leftVert.phase=1;
    laevLeft.update("ST_ECLDATA7_SUB36_0",159,{8,90},{},{leftVert},leftBoss,true,true);
    laevLeft.phase=1;
    goal=laevLeft.update("ST_ECLDATA7_SUB36_0",160,{8,90},{},{leftVert},leftBoss,true,true);
    require(laevLeft.phase==1 && goal && goal->x==8.f,"Laevateinn phase 1 stays safely at x=8 instead of crossing x=18 blade");
}
