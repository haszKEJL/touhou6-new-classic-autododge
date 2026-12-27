#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <bcrypt.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include "offsets.hpp"
#include "planner.hpp"
#include "behavior.hpp"
#include "navigation.hpp"
#include "autoplay.hpp"
#include "autoplay_tests.hpp"
#include "extra_tests.hpp"
#include "humanizer_tests.hpp"
#include "maze_tests.hpp"
#include "maze_corridor_tests.hpp"
#include "scoring_tests.hpp"
#include "hitbox_tests.hpp"
#include "blackbox_tests.hpp"
#include "blackbox_player.hpp"
#include "blackbox_player_tests.hpp"
#include "replay.hpp"
#include "replay_tests.hpp"
#include "controls.hpp"
#include "session_stats.hpp"
#include "version.hpp"

using Clock = std::chrono::steady_clock;
std::atomic_bool stopping{false};
BOOL WINAPI control(DWORD) { stopping = true; return TRUE; }
#include "game_reader.hpp"
#ifdef TH_ASSIST_DLL
#include "live3.hpp"
#endif
#include "build_guard_tests.hpp"

// Track physical arrows and Z separately from injected input. Own only the
// controls being automated, and restore physical input when automation stops.
class Keyboard {
    static inline Keyboard* instance = nullptr;
    HHOOK hook{};
    bool local=false;
    std::array<bool,8> physical{}, output{};
    bool correcting = false;
    bool firing = false;
    bool focusing=false, bombing=false;
    void pushVirtual() const {
        uint32_t pressed=0, owned=0;
        for(size_t i=0;i<output.size();++i) {
            const uint32_t bit=1u<<i;
            if(output[i]) pressed|=bit;
            if((i<4 && correcting) || (i==4 && firing) || (i==5 && focusing) || (i==6 && bombing)) owned|=bit;
        }
        controls::setVirtualKeys(pressed,owned);
    }
    static constexpr std::array<int,8> keys{VK_LEFT,VK_UP,VK_RIGHT,VK_DOWN,'Z',VK_LSHIFT,'X',VK_RSHIFT};
    static LRESULT CALLBACK callback(int code, WPARAM msg, LPARAM arg) {
        if (code == HC_ACTION && instance) {
            const auto& event = *reinterpret_cast<KBDLLHOOKSTRUCT*>(arg);
            if (!(event.flags & LLKHF_INJECTED)) {
#ifdef TH_ASSIST_DLL
                if(!controls::foreground()) return CallNextHookEx(nullptr,code,msg,arg);
                controls::event(int(event.vkCode),msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN);
#endif
                for (size_t i=0;i<keys.size();++i) if (event.vkCode == unsigned(keys[i])) {
                    if(instance->local) return CallNextHookEx(nullptr,code,msg,arg);
                    instance->physical[i] = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN);
                    if ((i<4 && instance->correcting) || (i==4 && instance->firing) || (i==5 && instance->focusing) || (i==6 && instance->bombing)) return 1;
                    instance->output[i] = instance->physical[i];
                }
            }
        }
        return CallNextHookEx(nullptr,code,msg,arg);
    }
    void apply(const std::array<bool,8>& desired,size_t begin=0,size_t end=4) {
        if(local) {
            for(size_t i=begin;i<end;++i) output[i]=desired[i];
            // Publish all lanes once after movement, fire, focus and bomb are settled.
            return;
        }
        // Send direction changes together so a diagonal turn does not need
        // multiple calls. On a partial write, release only keys we actually own.
        std::array<INPUT,8> inputs{};
        std::array<size_t,8> indices{};
        UINT count=0;
        for (size_t i=begin;i<end;++i) if (desired[i] != output[i]) {
            indices[count]=i;
            auto& input=inputs[count++];
            input.type = INPUT_KEYBOARD;
            input.ki.wScan = WORD(MapVirtualKeyW(keys[i], MAPVK_VK_TO_VSC));
            input.ki.dwFlags = KEYEVENTF_SCANCODE | (i<4 ? KEYEVENTF_EXTENDEDKEY : 0) | (desired[i] ? 0 : KEYEVENTF_KEYUP);
        }
        if(!count) return;
        const UINT sent=SendInput(count,inputs.data(),sizeof(INPUT));
        for(UINT n=0;n<sent;++n) output[indices[n]]=desired[indices[n]];
        if(sent!=count) throw std::runtime_error("SendInput failed.");
    }
public:
    void publish() const { if(local) pushVirtual(); }
    void routeTo(bool useVirtual) {
        if(useVirtual==local) return;
        release(false);shoot(false,false);focus(false,false);bomb(false,false);
        local=useVirtual;output={};physical={};
        controls::clearVirtualKeys();
    }
    Keyboard() {
        for(size_t i=0;i<keys.size();++i) physical[i] = output[i] = (GetAsyncKeyState(keys[i]) & 0x8000) != 0;
        #ifdef TH_ASSIST_DLL
        { std::lock_guard lock(controls::state.mutex);
          for(int key=1;key<256;++key) controls::state.physical[key]=(GetAsyncKeyState(key)&0x8000)!=0;
          for(auto& b:controls::state.bindings) b.blocked=controls::state.held(b.key);
        }
#endif
        instance = this;
        HMODULE owner=nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&callback),&owner);
        hook = SetWindowsHookExW(WH_KEYBOARD_LL, callback, owner,0);
        if (!hook) { instance=nullptr; throw std::runtime_error("Keyboard hook failed."); }
    }
    ~Keyboard() { controls::promptFrame=0;controls::skipFrame=0;controls::backgroundArmed=false;controls::clearVirtualKeys();try { release(false); } catch (...) {} try { shoot(false,false); } catch (...) {} try { focus(false,false); bomb(false,false); } catch (...) {} if(hook) UnhookWindowsHookEx(hook); instance=nullptr; }
    void pump() { MSG msg; while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    bool shooting() const { return output[4] || physical[4]; }
    Direction user() const { return {int(physical[2])-int(physical[0]),int(physical[3])-int(physical[1])}; }
    void correct(Direction d,bool autoMove,bool focused) {
        correcting = true;
        std::array<bool,8> desired{d.x<0,d.y<0,d.x>0,d.y>0};
        if(!autoMove) { apply(desired); return; }
        // Shift changes the travel distance on this same simulation tick.
        desired[4]=output[4];
        desired[5]=focused || physical[5];
        focusing=true;
        apply(desired,0,6);
        focusing=focused;
    }
    void repulse(Direction d,bool focused) {
        if(!correcting || local) return;
        std::array<bool,8> wanted{d.x<0,d.y<0,d.x>0,d.y>0,output[4],focused || physical[5]};
        std::array<INPUT,8> inputs{};
        UINT count=0;
        // Release and re-press only active arrow keys so a dropped DirectInput
        // transition recovers without touching Z or X.
        for(size_t i=0;i<4;++i) if(wanted[i]) {
            auto& up=inputs[count++];
            up.type=INPUT_KEYBOARD;
            up.ki.wScan=WORD(MapVirtualKeyW(keys[i],MAPVK_VK_TO_VSC));
            up.ki.dwFlags=KEYEVENTF_SCANCODE | KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP;
            auto& dn=inputs[count++];
            dn.type=INPUT_KEYBOARD;
            dn.ki.wScan=up.ki.wScan;
            dn.ki.dwFlags=KEYEVENTF_SCANCODE | KEYEVENTF_EXTENDEDKEY;
        }
        if(!count) return;
        const UINT sent=SendInput(count,inputs.data(),sizeof(INPUT));
        if(sent!=count) throw std::runtime_error("SendInput failed.");
        for(size_t i=0;i<4;++i) output[i]=wanted[i];
    }
    void release(bool restore) {
        if (correcting) { apply(restore ? physical : std::array<bool,8>{}); correcting=false; }
    }
    bool physicalFocus() const { return physical[5] || physical[7]; }
    void auxiliary(size_t index,bool enabled,bool restore,bool& owned) {
        if(enabled || owned) {
            auto desired=output; desired[index]=enabled || (restore && physical[index]);
            owned=true; apply(desired,index,index+1); owned=enabled;
        }
    }
    void focus(bool enabled,bool restore) { auxiliary(5,enabled,restore,focusing); }
    void bomb(bool enabled,bool restore) { auxiliary(6,enabled,restore,bombing); }
    void shoot(bool enabled,bool restore) {
        if(enabled || firing) {
            auto desired=output;
            desired[4]=enabled || (restore && physical[4]);
            firing=true; // Own Z until any pending synthetic transition is applied.
            apply(desired,4,5);
            firing=enabled;

        }
    }
};
bool down(int key) { return (GetAsyncKeyState(key)&0x8000) != 0; }

int selfTest() {
    int tests=0;
    auto require=[&](bool condition,const char* name) { ++tests; if(!condition) throw std::runtime_error(name); };
    layoutPrimitiveTests(require);
    Vec p{192,350};
    require(plan(p,2,1.25,{}, {1,0}) == Direction{1,0},"Preserve player input on empty field");
    std::vector<Bullet> incoming{{{192,320},{0,3},4}};
    auto dodge = plan(p,2,1.25,incoming,{});
    require(dodge != Direction{},"Dodge incoming bullet");
    require(clearance(p,velocity(dodge,2),1.25,incoming)>clearance(p,{},1.25,incoming),"Dodge improves predicted clearance");
    require(plan({9,350},2,1.25,{{{9,320},{0,3},4}},{}).x>=0,"Do not cross left wall");
    require(plan(p,2,1.25,{{{192,320},{0,-3},4}}, {})==Direction{},"Ignore departing threat");
    require(plan(p,2,1.25,{{{220,350},{0,0},4}}, {1,0})!=Direction{1,0},"Correct unsafe user movement");
    require(redPower(0) && redPower(2) && !redPower(1) && !redPower(6),"Select red power items only");
    std::vector<Item> red{{{260,350},{0,1},0}};
    auto collecting=intention(p,4,red,{}, {},true,false);
    require(collecting.objective==Objective::Collect && collecting.direction.x==1,"Collect red item on a clear field");
    require(intention(p,4,red,{}, {-1,0},true,false).direction==Direction{-1,0},"Manual arrows override F7 collection");
    require(intention(p,4,{{{260,350},{0,1},1}}, {},{},true,false).objective==Objective::Manual,"Do not chase blue items");
    require(intention(p,4,{}, {},{},true,false).direction==Direction{},"F7 without items stays still");
    std::vector<Enemy> enemies{{{192,100},{0,0},{24,24},20,false,true,true},
                               {{300,120},{0,0},{48,48},2000,true,true,true}};
    require(attackTarget(p,enemies)==&enemies[0],"Finish nearby enemy instead of crossing entire field for boss");
    auto fighting=intention(p,4,{{{60,320},{0,1},2}},enemies,{},false,true);
    require(fighting.objective==Objective::Attack && fighting.direction.x==0,"Stay in firing lane instead of chasing distant P");
    auto opportunistic=intention({300,350},4,{{{310,335},{0,1},0}},enemies,{},false,true);
    require(opportunistic.objective==Objective::Collect,"Collect nearby red item in attack lane");
    enemies[1].damageable=false;
    require(attackTarget(p,enemies)==&enemies[0],"Ignore invulnerable target for attack selection");
    require(intention(p,4,red,{}, {},false,true).objective==Objective::Collect,"Autoplay collects between enemy waves");
    require(intention(p,4,{}, {},{},false,true).objective==Objective::Wait,"Autoplay holds a useful position between waves");
    auto bodies=obstacles({},{{{216,350},{0,0},{28,28},20,false,true,true}});
    require(plan(p,4,1.25,bodies,{1,0})!=Direction{1,0},"Avoid enemy body while collecting");
    require(plan({375,350},4,1.25,{}, {1,0}).x<=0,"Do not drive out of field without bullets");
    Toggle toggle;
    require(toggle.update(true) && toggle.enabled,"Toggle turns on at press");
    require(!toggle.update(true) && toggle.enabled,"Held toggle does not repeat");
    require(!toggle.update(false) && toggle.enabled,"Release retains toggle state");
    require(toggle.update(true) && !toggle.enabled,"Second press turns toggle off");
    require(intention(p,4,{{{60,120},{0,1},2}},enemies,{},false,true,0).objective==Objective::Attack,"Low power does not cause upward chase during combat");
    require(intention(p,4,{},enemies,{},false,true,0).objective==Objective::Attack,"Attack to generate power drops");
    require(redPower(4),"Full power pickup contributes power");
    require(intention(p,4,{{{260,350},{0,1},0,true}},{},{},true,false).objective==Objective::Manual,"Do not chase items already homing");
    require(escapeAvailable(p,1.25,{},4,2),"Empty field needs no bomb");
    require(escapeAvailable(p,1.25,incoming,4,2),"Escapable bullet needs no bomb");
    require(!escapeAvailable(p,1.25,{{p,{},12}},4,2),"Overlapping threat has no predicted escape");
    std::vector<Bullet> ring;
    for(int i=0;i<32;++i) { float a=float(i)*6.2831853f/32; ring.push_back({{p.x+20*std::cos(a),p.y+20*std::sin(a)},{-4*std::cos(a),-4*std::sin(a)},4}); }
    require(!escapeAvailable(p,1.25,ring,4,2),"Closing ring triggers last resort");
    BombControl bomb;
    require(bombEligible(true,true,0,false,false,8),"Autobomb eligibility does not depend on inventory");
    require(!bombEligible(true,true,1,false,false,8),"Autobomb waits for respawn to finish");
    require(!bombEligible(true,true,2,false,false,8),"Autobomb never triggers while dead");
    require(!bombEligible(true,true,3,false,false,8),"Invulnerable player does not need an emergency bomb");
    require(!bombEligible(true,true,0,true,false,8),"An active bomb suppresses further bomb input");
    require(!bombEligible(true,true,0,false,true,8),"Autobomb is disabled during dialogue");
    require(!bombEligible(true,true,0,false,false,0),"Respect the game's bomb input gate");
    require(!bomb.update(0,false,true),"Inactive bomb gate blocks input");
    require(!bomb.update(0,true,false),"Safe route preserves bombs");
    require(bomb.update(0,true,true),"Trapped eligible player starts bomb pulse");
    require(bomb.update(.03,true,false),"Pulse spans multiple game frames");
    require(!bomb.update(.07,true,true),"Bomb pulse releases X");
    require(!bomb.update(.5,true,true),"Cooldown avoids repeated bombs");
    require(bomb.update(.9,true,true),"Cooldown eventually rearms");
    require(!bomb.update(.91,false,true),"Pause interrupts bomb pulse");
    SweepControl sweep;
    std::vector<Item> drops{{{100,150},{},0},{{200,150},{},2},{{300,150},{},0}};
    require(!sweep.update(0,p,0,drops,enemies,{}),"Keep attacking instead of sweeping a small batch");
    require(!sweep.update(.1,p,0,drops,enemies,{{{192,240},{},8}}),"Threat aborts upward collection");
    drops.push_back({{160,150},{},2});
    require(sweep.update(.2,p,0,drops,{},{}),"Collect valuable power batch in clear post-boss window");
    require(!sweep.update(.3,{192,120},128,drops,{},{}),"Stop ascending after crossing collection line");
    require(!sweep.update(.4,p,128,drops,{},{}),"Collection cooldown prevents oscillation");
    require(preferFocus(p,incoming,{{},Objective::Collect}),"Focus for nearby threats");
    require(!preferFocus(p,{},{{0,-1},Objective::Sweep}),"Fast travel on clear collection route");
    require(preferFocus(p,{},{{},Objective::Attack}),"Focused fire when aligned with enemy");
    Laser vertical;
    vertical.origin={192,0}; vertical.angle=1.570796327f; vertical.end=448;
    vertical.maxLength=448; vertical.width=16; vertical.phase=1; vertical.duration=300;
    require(laserClearance(p,p,1.25,{vertical},0)<0,"Detect middle of long beam far from its origin");
    require(laserClearance({205,350},{205,350},1.25,{vertical},0)>0,"Respect beam width rather than full sprite rectangle");
    require(laserClearance({180,350},{204,350},1.25,{vertical},0)<0,"Swept path cannot tunnel across thin laser");
    require(plan({180,350},4,1.25,{}, {1,0},{vertical})!=Direction{1,0},"Avoid walking into laser with empty bullet table");
    Laser diagonal=vertical; diagonal.origin={20,20}; diagonal.angle=.785398163f;
    require(laserClearance({200,200},{200,200},1.25,{diagonal},0)<0,"Rotated diagonal beam collides along its length");
    require(laserClearance({200,230},{200,230},1.25,{diagonal},0)>0,"Diagonal beam leaves safe adjacent lane");
    Laser shortBeam=vertical; shortBeam.start=100; shortBeam.end=200; shortBeam.maxLength=100;
    require(laserClearance(p,p,1.25,{shortBeam},0)>0,"Do not extend beam beyond actual endpoint");
    require(laserClearance({192,50},{192,50},1.25,{shortBeam},0)>0,"Respect clipped beam origin");
    Laser warning=vertical; warning.phase=0; warning.startTime=30; warning.timer=0;
    require(clearance(p,{},1.25,{}, {warning})>0,"Distant warning does not count as active hitbox");
    require(escapeAvailable(p,1.25,{},4,2,{warning}),"Do not bomb merely for warning line");
    warning.timer=24;
    auto laserDodge=plan(p,2,1.25,{}, {},{warning});
    require(laserDodge.x!=0,"Leave beam before activation");
    require(clearance(p,velocity(laserDodge,2),1.25,{}, {warning})>0,"Predicted warning dodge clears the beam");
    require(escapeAvailable(p,1.25,{},4,2,{warning}),"Preserve bomb when warning beam is escapable");
    Laser trapped=warning; trapped.timer=29; trapped.width=200;
    require(!escapeAvailable(p,1.25,{},4,2,{trapped}),"Autobomb detects unavoidable activating wide laser");
    Laser fading=vertical; fading.phase=2;
    require(laserClearance(p,p,1.25,{fading},0)>0,"Fading NC laser has no damaging hitbox");
    require(escapeAvailable(p,1.25,{},4,2,{fading}),"Fading visual must not waste bombs");
    require(!collectionCorridor({192,400},{},{warning}),"Warning beam blocks long collection ascent");
    require(collectionCorridor({192,400},{},{fading}),"Despawned beam permits collection");
    require(preferFocus({180,350},{},{{},Objective::Collect},{vertical}),"Nearby beam requests precise movement");
    Laser extending=shortBeam; extending.end=300; extending.maxLength=300; extending.speed=10;
    require(laserClearance(p,p,1.25,{extending},0)>0 && laserClearance(p,p,1.25,{extending},5)<0,"Predict growing beam tip");
    Laser rotating=vertical; rotating.angle=1.370796327f; rotating.turn=.02f;
    require(laserClearance(p,p,1.25,{rotating},0)>0 && laserClearance(p,p,1.25,{rotating},10)<0,"Predict rotating beam sweep");
    require(segmentDistance({0,0},{10,0},{5,0},{20,0})==0,"Collinear overlapping segments");
    require(std::abs(segmentDistance({0,0},{0,0},{3,4},{3,4})-5)<.001f,"Degenerate segment distance");
    LaserTracker tracker;
    std::vector<Laser> tracked{vertical}; tracker.update(tracked,100);
    tracked[0].angle+=.04f; tracked[0].origin.x+=2; tracked[0].timer+=2; tracker.update(tracked,102);
    require(std::abs(tracked[0].turn-.02f)<.001f && tracked[0].drift.x==1,"Track rotation and translation in simulation frames");
    tracker.update(tracked,102);
    require(std::abs(tracked[0].turn-.02f)<.001f,"Duplicate polling retains measured motion");
    tracked[0]=vertical; tracker.update(tracked,103);
    require(tracked[0].turn==0 && tracked[0].drift.x==0,"Timer rollback resets reused laser slot");
    auto resting=intention({170,370},4,{}, {},{},false,true,0);
    require(resting.direction==Direction{},"Idle bottom position does not drift back to center");
    require(intention({170,180},4,{}, {},{},false,true,0).direction.y==1,"Return to lower field after collection");
    require(intention(p,4,{{{192,100},{0,2},0}},enemies,{},false,true,0).objective==Objective::Attack,"Ignore isolated high P while fighting");
    auto rare=pickupTarget(p,4,{{{192,350},{},2},{{260,180},{0,2},3}},&enemies[0],true,128);
    require(rare && rare->x==260 && rare->y>=330,"Bomb outranks nearby P and is intercepted from below");
    auto life=pickupTarget(p,4,{{{220,350},{},3},{{130,300},{0,2},5}},nullptr,true,128);
    require(life && life->x==130,"Life outranks bomb and remains eligible at full power");
    require(intention(p,4,{{{220,350},{},5}},enemies,{},false,true,128).objective==Objective::Collect,"Autoplay collects extra lives during combat");
    require(!pickupTarget(p,4,{{{220,350},{},5,true}},nullptr,true,128),"Already homing rare drop needs no pursuit");
    require(intention(p,4,{{{220,350},{},3}}, {},{-1,0},true,false).direction==Direction{-1,0},"F7 still respects manual control around rare drops");
    SweepControl smallBatch;
    require(!smallBatch.update(0,p,0,{{{192,100},{},0}}, {},{}),"Single P does not cause full-height ascent");
    SweepControl rareSweep;
    require(rareSweep.update(0,p,128,{{{80,100},{},5}},enemies,{}),"High extra life justifies safe collection ascent");
    require(!rareSweep.update(.1,p,128,{{{80,100},{},5},{{200,400},{},3}},enemies,{}),"Low bomb interrupts ascent before it falls offscreen");
    require(intention({192,350},4,{},{{{192,110},{},{24,24},10,false,true,true}}, {},false,true).direction.y==1,"Attack position stays near lower part of field");
    navigation::Forecast emptyForecast({},{});
    auto travel=navigation::choose(p,4,2,1.25,emptyForecast,{300,350},{1,0},false,false);
    require(travel.direction.x==1 && travel.safeFrames==navigation::horizon,"Route planner progresses toward clear target");
    auto forced=navigation::choose(p,4,2,1.25,emptyForecast,{300,350},{1,0},false,true);
    require(forced.focus,"Physical Shift constrains route speed");
    auto blocked=navigation::choose(p,4,2,1.25,navigation::Forecast({{p,{},20}},{}),{300,350},{1,0},false,false);
    require(blocked.safeFrames==0,"Route planner reports immediate overlap");
    auto laserRoute=navigation::choose({180,350},4,2,1.25,navigation::Forecast({},{vertical}),{210,350},{1,0},false,false);
    require(laserRoute.safeFrames==navigation::horizon && laserRoute.direction.x!=1,"Route respects continuous beam barrier");
    auto preview=navigation::choose({180,350},4,2,1.25,navigation::Forecast({},{vertical}),{210,350},{1,0},false,false,{},.22f,std::nullopt,true);
    require(preview.direction==laserRoute.direction && preview.focus==laserRoute.focus && preview.margin==laserRoute.margin,
            "Preview preserves the planner decision");
    require(preview.path.count==navigation::horizon+1 && preview.path.safeFrames==navigation::horizon && preview.path.searched && preview.path.target->x==210,
            "Preview records full selected route and goal");
    Vec firstStep=velocity(preview.direction,preview.focus ? 2:4);
    require(std::abs(preview.path.points[1].x-180-firstStep.x)<.001f && std::abs(preview.path.points[1].y-350-firstStep.y)<.001f,
            "Preview begins with the action sent to the game");
    navigation::Forecast laserForecast({},{vertical}); bool previewSafe=true;
    for(int frame=0;frame<navigation::horizon;++frame) previewSafe=previewSafe && laserForecast.clearance(preview.path.points[frame],preview.path.points[frame+1],frame,2.05f)>0;
    require(previewSafe,"Every displayed safe segment avoids the laser");
    auto trappedPreview=navigation::choose(p,4,2,1.25,navigation::Forecast({{p,{},20}},{}),p,{},false,false,{},.22f,std::nullopt,true);
    require(trappedPreview.path.count==2 && trappedPreview.path.safeFrames==0,"No-route preview marks only the immediate fallback");
    auto projected=prediction::project({374,430},{1,1},4);
    require(projected.count==13 && projected.points[12].x==376 && projected.points[12].y==432 && !projected.searched,
            "Direction forecast stops at playfield boundaries");
    auto map=prediction::mapping(1920,1080); auto origin=map.point({0,0}); auto bottom=map.point({384,448});
    require(origin.x==528 && origin.y==36 && bottom.x==1392 && bottom.y==1044,"Preview aligns with New Classic widescreen playfield");
    Laser upcoming=vertical; upcoming.phase=0; upcoming.startTime=18; upcoming.width=80;
    auto early=navigation::choose(p,4,2,1.25,navigation::Forecast({},{upcoming}),p,{},true,false);
    require(early.safeFrames==navigation::horizon && early.direction.x!=0,"Leave wide warning before old 12-frame horizon");
    auto edgeRoute=navigation::choose({374,420},4,2,1.25,emptyForecast,{500,500},{1,1},false,false);
    require(edgeRoute.direction!=Direction{1,1},"Planner avoids wedging into field corner");
    // Exact bullet spawn animation and exFlags physics tests.
    Bullet spawning{{192,365},{0,4},4,0,2};
    require(escapeAvailable({192,365},1.25f,{spawning},4,2),"Spawn-animation bullets do not trigger false panic bombs");
    Bullet curved{{192,250},{0,3},4,0,1,0x0020u};
    curved.speed=3; curved.curSpeed=3; curved.angle=1.5707963f; curved.angVel=-.04f; curved.speedAcc=.05f; curved.exDuration=30;
    auto curveMove=navigation::choose({222,365},4,2,1.25f,navigation::Forecast({curved},{},false,{222,365}),{222,365},{},true,false);
    require(curveMove.safeFrames==navigation::horizon,"Curved bullet forecast avoids late-breaking collision");
    Bullet knife{{192,200},{0,4},4,0,1,0x0080u};
    knife.speed=4; knife.curSpeed=4; knife.angle=1.5707963f; knife.exInterval=12; knife.exLimit=2;
    Bullet knifeAt=knife;
    for(int f=0;f<13;++f) knifeAt=stepBullet(knifeAt,{260,365});
    require(knifeAt.v.x>1.f && knifeAt.v.y>1.f,"Stop-and-reaim knife points toward player on interval");
    Bullet bounce{{1,200},{-4,0},3,0,1,0x0800u}; bounce.speed=4; bounce.curSpeed=4; bounce.angle=3.14159265f; bounce.exLimit=1;
    bounce=stepBullet(stepBullet(bounce,p),p);
    require(bounce.v.x>0,"Wall-bouncing bullet reflects off left boundary");
    // One-frame first step allows tight gap alignment where 4-frame chunks would overshoot.
    std::vector<Bullet> tightCorridor{{{185,365},{0,0},3},{{203,365},{0,0},3}};
    auto micro=navigation::choose({191,365},4,2,1.25f,navigation::Forecast(tightCorridor,{}),{240,365},{1,0},false,false);
    require(micro.safeFrames==navigation::horizon && micro.direction.x==1,"One-frame step safely centers into narrow gap without overshoot");
    // End-of-horizon exit check avoids corridors closing right at frames 50..59.
    // End-of-horizon exit check avoids entering a closing pocket behind a divider.
    Laser pocketDivider=vertical; pocketDivider.width=16; pocketDivider.phase=0; pocketDivider.startTime=3; pocketDivider.duration=70;
    std::vector<Bullet> pocketWalls;
    for(float bx=200;bx<=240;bx+=10) {
        pocketWalls.push_back({{bx,344},{0,0},4});
        pocketWalls.push_back({{bx,386},{0,0},4});
    }
    for(float by=344;by<=386;by+=10) pocketWalls.push_back({{236,by},{0,0},4});
    for(int tClose:{54,58}) for(float by:{352.f,364.f,376.f}) for(float bx:{206.f,218.f,230.f})
        pocketWalls.push_back({{bx+float(tClose)*8.f,by},{-8.f,0},6.f});
    auto pocketAvoid=navigation::choose({192,365},4,2,1.25f,navigation::Forecast(pocketWalls,{pocketDivider}),{206,365},{},false,false);
    require(pocketAvoid.safeFrames==navigation::horizon && pocketAvoid.direction.x<0,"Probing past horizon steers out of late-closing pockets");
    // Stage mob clearing takes precedence over off-lane items and intercepts fleeing fairies with lead aim.
    std::vector<Enemy> stageWave{
        {{192,120},{},{24,24},80,true,true,true,-1},
        {{300,140},{2.f,0},{24,24},15,false,true,true,5}
    };
    require(planAttack(p,4.f,stageWave).enemy==&stageWave[0],
            "A fleeing fairy beyond first-shot reach cannot pull aim off a reachable target");
    stageWave[1].v.x=1.3f;
    auto wavePlan=planAttack(p,4.f,stageWave);
    require(wavePlan.enemy==&stageWave[1] && wavePlan.aim.x>300.f && wavePlan.urgent,
            "Attack planner intercepts fleeing drop-carrying fairies with lead aim");
    auto waveIntent=intention(p,4.f,{{{64,200},{0,1},1}},stageWave,{},false,true,128,true,scoring::Rules::forGame(true,3,false));
    require(waveIntent.objective==Objective::Attack && waveIntent.target && waveIntent.target->x>300.f &&
            waveIntent.target->y>=365.f && waveIntent.target->y<=382.f,
            "Score priority prioritizes clearing active mobs cleanly over off-lane ordinary drops");
    require(!bombEligible(true,false,0,false,false,10),"Autoplay stays bomb-free when Autobomb is disabled");
    require(bombEligible(true,true,0,false,false,10),"Autobomb remains active when explicitly enabled");
    SweepSurvival survival;
    require(!survival.update(p,{},1),"Normal field retains lower combat behavior");
    Laser sword=vertical; sword.origin={192,90}; sword.width=80;
    auto flank=survival.update({150,365},{sword},2);
    require(flank && flank->x<100 && flank->y<300,"Wide sword triggers flank escape instead of bottom fighting");
    auto top=survival.update({47,180},{sword},3);
    require(top && top->y==40,"After reaching flank continue above boss");
    require(survival.update({47,50},{},20).has_value(),"Retain escape through brief gaps between laser samples");
    require(!survival.update({47,50},{},60),"Resume normal strategy after laser phase ends");
    LaserTracker staggered;
    std::vector<Laser> staggeredLasers{vertical}; staggered.update(staggeredLasers,10);
    staggeredLasers[0].angle+=.02f; staggeredLasers[0].timer++;
    staggered.update(staggeredLasers,10); staggered.update(staggeredLasers,11);
    require(std::abs(staggeredLasers[0].turn-.02f)<.001f,"Same-frame polling does not erase rotating laser motion");
        controls::Binding binding{VK_F8};
    binding.press(true); binding.tick(true,true);
    require(binding.active,"Custom toggle activates on press");
    binding.press(false); binding.tick(true,true);
    require(binding.active,"Key repeat cannot toggle off");
    binding.tick(false,true); require(binding.active,"Toggle survives release");
    binding.tick(false,false); require(!binding.active && binding.enabled,"Focus loss suspends toggle without forgetting preference");
    binding.press(true); binding.tick(true,true); require(!binding.active,"Second physical press disables toggle");
    binding.hold=true; binding.enabled=true; binding.tick(true,true);
    require(binding.active,"Armed hold runs while physically down");
    binding.tick(false,true); require(!binding.active,"Hold releases immediately");
    binding.bind(VK_LSHIFT,true); binding.tick(true,true); require(!binding.active,"Binding capture does not activate until release");
    binding.tick(false,true); binding.tick(true,true); require(binding.active,"Rebound Shift activates on next hold");
    binding.tick(true,false); require(!binding.active,"Open menu suspends hold");
    controls::Shared input; input.physical[VK_LSHIFT]=true;
    require(input.held(VK_SHIFT) && !input.held(VK_RSHIFT),"Physical shift respects left and right bindings");
    input.bindings[0].enabled=true; input.stop(); require(!input.bindings[0].enabled,"Panic disables armed hold and toggle");
    auto& preferences=controls::state;
    preferences.config=std::filesystem::temp_directory_path()/("scarlet-settings-test-"+std::to_string(GetCurrentProcessId())+".ini");
    struct RemoveTestIni { std::filesystem::path path; ~RemoveTestIni() { std::error_code error; std::filesystem::remove(path,error); } } cleanupIni{preferences.config};
    controls::readPreferences();
    require(!preferences.showEnemyHitboxes && !preferences.showSpellHitboxes &&
            !preferences.showPlayerHitbox && !preferences.showPocLine && preferences.showHud,
            "Missing hitbox settings default to off and mini HUD defaults to on");
    for(int language=0;language<3;++language) {
        preferences.language=i18n::valid(language);
        preferences.showPrediction=language!=1;
        preferences.showEnemyHitboxes=language!=0;
        preferences.showSpellHitboxes=language!=1;
        preferences.showPlayerHitbox=language!=2;
        preferences.showPocLine=language==1;
        preferences.showHud=language!=1;
        preferences.setScoreMode(language!=1);
        preferences.rage=language==0;
        preferences.oneCC=language!=0;
        preferences.humanizer=language==1;
        preferences.bindings[0].key=VK_LSHIFT; preferences.bindings[0].hold=true; preferences.bindings[0].enabled=true;
        controls::save(); require(!preferences.saveFailed,"Save preferences to INI");
        preferences.language=i18n::Language::English; preferences.bindings[0].key=VK_F8; preferences.bindings[0].hold=false;
        preferences.showPrediction=!preferences.showPrediction;
        preferences.showEnemyHitboxes=!preferences.showEnemyHitboxes;
        preferences.showSpellHitboxes=!preferences.showSpellHitboxes;
        preferences.showPlayerHitbox=!preferences.showPlayerHitbox;
        preferences.showPocLine=!preferences.showPocLine;
        preferences.showHud=!preferences.showHud;
        preferences.scoreMode=!preferences.scoreMode;
        preferences.rage=!preferences.rage;
        preferences.oneCC=!preferences.oneCC;
        preferences.humanizer=!preferences.humanizer;
        controls::readPreferences();
        require(int(preferences.language)==language,"Language persists across settings reload");
        require(preferences.bindings[0].key==VK_LSHIFT && preferences.bindings[0].hold,"Custom Shift hold binding persists");
        require(!preferences.bindings[0].enabled,"Reload never arms automation");
        require(preferences.showPrediction==(language!=1),"Prediction visibility persists across settings reload");
        require(preferences.showEnemyHitboxes==(language!=0) && preferences.showSpellHitboxes==(language!=1) &&
                preferences.showPlayerHitbox==(language!=2) && preferences.showPocLine==(language==1) &&
                preferences.showHud==(language!=1),
                "Enemy, spell, player hitboxes, POC line and mini HUD persist independently");
        require(preferences.humanizer==(language==1) && !preferences.bindings[3].enabled,
                "Humanizer persists independently without starting Autoplay");
        require(preferences.scoreMode==(language!=1) && !preferences.bindings[3].enabled,
                "Score priority persists without enabling autoplay");
        require(preferences.rageEnabled()==(language==0) && (!preferences.scoreMode ? !preferences.rage:true),
                "RAGE persists only when Score priority is enabled");
        require(preferences.oneCC==(language!=0) && !preferences.bindings[3].enabled,
                "1CC persists without enabling Autoplay");
    }
    controls::stopAll(); controls::readPreferences();
    require(!preferences.showEnemyHitboxes && !preferences.showSpellHitboxes &&
            !preferences.showPlayerHitbox && !preferences.showPocLine,
            "Panic turns off saved hitbox and POC outlines");
    // Profile presets configure modes cleanly without breaking INI safety invariants.
    preferences.applyProfile(controls::Profile::OneCC);
    require(preferences.profile()==controls::Profile::OneCC && preferences.scoreMode &&
            !preferences.rageEnabled() && preferences.oneCC && preferences.bindings[3].enabled && !preferences.bindings[2].enabled,
            "1CC profile sets Score+1CC with Autoplay armed and bombs off");
    preferences.applyProfile(controls::Profile::Record);
    require(preferences.profile()==controls::Profile::Record && preferences.scoreMode &&
            preferences.rageEnabled() && !preferences.oneCC && preferences.bindings[3].enabled,
            "Record profile sets Score+RAGE with Autoplay armed");
    preferences.applyProfile(controls::Profile::Training);
    require(preferences.profile()==controls::Profile::Training && !preferences.bindings[3].enabled &&
            preferences.showEnemyHitboxes && preferences.showSpellHitboxes &&
            preferences.showPlayerHitbox && preferences.showPocLine,
            "Training profile turns off automation and enables all hitbox layers");
    controls::save(); controls::readPreferences();
    require(!preferences.bindings[3].enabled,"Reload after saving profile never arms automation");
    WritePrivateProfileStringW(L"Feature3",L"ScoreMode",L"0",preferences.config.c_str());
    WritePrivateProfileStringW(L"Feature3",L"Rage",L"1",preferences.config.c_str());
    controls::readPreferences();
    require(!preferences.scoreMode && !preferences.rage && !preferences.rageEnabled(),
            "Loading Rage=1 without ScoreMode=1 keeps RAGE disabled");
    WritePrivateProfileStringW(L"UI",L"Language",L"99",preferences.config.c_str()); controls::readPreferences();
    require(preferences.language==i18n::Language::English,"Invalid language falls back to English");
    hitboxTests(require);
    blackboxTests(require);
    blackboxPlayerTests(require);
    replayTests(require);
    buildGuardTests(require);
    extraTests(require);
    humanizerTests(require);
    mazeTests(require);
    mazeCorridorTests(require);
    scoringTests(require);
    autoplayTests(require);
    std::cout << tests << " planner / behavior / toggle tests passed.\n"; return 0;
}

struct TimerResolution {
    HMODULE winmm=nullptr;
    using PeriodFn=UINT (WINAPI*)(UINT);
    PeriodFn endPeriod=nullptr;
    bool active=false;
    TimerResolution() {
        winmm=LoadLibraryW(L"winmm.dll");
        if(!winmm) return;
        auto rawBegin=GetProcAddress(winmm,"timeBeginPeriod");
        auto rawEnd=GetProcAddress(winmm,"timeEndPeriod");
        PeriodFn beginPeriod=nullptr;
        static_assert(sizeof(rawBegin)==sizeof(PeriodFn));
        if(rawBegin && rawEnd) {
            std::memcpy(&beginPeriod,&rawBegin,sizeof(PeriodFn));
            std::memcpy(&endPeriod,&rawEnd,sizeof(PeriodFn));
            if(beginPeriod(1)==0) active=true;
        }
    }
    ~TimerResolution() {
        if(active && endPeriod) endPeriod(1);
        if(winmm) FreeLibrary(winmm);
    }
    TimerResolution(const TimerResolution&)=delete;
    TimerResolution& operator=(const TimerResolution&)=delete;
};

int assistMain(int argc,char** argv) {
    try {
        std::string mode = argc>1 ? argv[1] : "--assist";
        if (mode == "--self-test") return selfTest();
        if (mode == "--verify-layout") {
            if(argc!=3) throw std::runtime_error("Usage: --verify-layout path-to-th06nc.exe");
            const auto code=ExecutableCode::load(std::filesystem::path(argv[2]));
            const auto resolved=resolveLayout(code); printLayout(resolved,std::cout);
            verifyLayoutRelocation(code);
            std::cout<<"All required fields resolved; simulated relink passed for "
                     <<(resolved.difficulty ? 19:18)<<" global addresses.\n";
            return 0;
        }
        if (mode == "--check-build") {
            if(argc!=3) throw std::runtime_error("Usage: --check-build path-to-th06nc.exe");
            const auto report=build_guard::inspectExecutable(std::filesystem::path(argv[2]),build_guard::defaultStateFolder());
            std::cout<<build_guard::formatReport(report);
            return report.usable() ? 0:1;
        }
        if (mode == "--analyze-replay") {
            if(argc<3 || argc>4) throw std::runtime_error("Usage: --analyze-replay path-to-a.rpy [path-to-b.rpy]");
            const auto a=replay::parseFile(std::filesystem::path(argv[2]));
            if(argc==4) {
                const auto b=replay::parseFile(std::filesystem::path(argv[3]));
                std::cout<<replay::formatReport(a,&b);
            } else {
                std::cout<<replay::formatReport(a);
            }
            return 0;
        }
        if (mode == "--inspect-death") {
            if(argc!=3) throw std::runtime_error("Usage: --inspect-death path-to-death.txt");
            auto rec=blackbox_player::loadFile(std::filesystem::path(argv[2]));
            std::cout<<blackbox_player::formatSummary(rec);
            return 0;
        }
        if (mode == "--stop") {
            Handle event(OpenEventW(EVENT_MODIFY_STATE,FALSE,L"Local\\TouhouNewClassicDodgeAssistStop"));
            if(event.value) SetEvent(event.value);
            return 0;
        }
        if (mode != "--assist" && mode != "--probe" && mode != "--trace" && mode != "--spell-list") {
            std::cout << "dodge_assist.exe [--assist | --probe [seconds] | --trace [seconds] | --self-test | --spell-list | --verify-layout EXE | --check-build EXE | --analyze-replay RPY [RPY_B] | --inspect-death TXT | --stop]\n"; return 0;
        }
        #ifndef TH_ASSIST_DLL
        SetConsoleCtrlHandler(control,TRUE);
#endif
        DWORD pid = findGame();
        if(!pid && mode=="--trace") {
            std::cout << "Waiting up to five minutes for th06nc.exe; read-only recording.\n" << std::flush;
            for(int attempt=0;attempt<300 && !pid && !stopping;++attempt) {
                std::this_thread::sleep_for(std::chrono::seconds(1)); pid=findGame();
            }
        }
        if (!pid) throw std::runtime_error("Start th06nc.exe and enter a stage first.");
        Game game(pid);
        if(mode=="--spell-list") {
            std::cout << "spellState=" << game.read<int>(game.layout.spellState) << " spellId=" << game.read<int>(game.layout.spellId) << '\n';
            for(size_t i=0;i<game.layout.spellRecordCount;++i) {
                std::array<char,129> name{};
                game.read(game.layout.spellRecords+i*game.layout.spellRecordStride+game.layout.spellRecordName,name.data(),128);
                std::string key=name.data();
                if(key.starts_with("ST_ECLDATA7_")) std::cout << i << " " << key << " = " << game.translate(key) << '\n';
            }
            for(int sub=58;sub<85;++sub) {
                auto key="ST_ECLDATA7_SUB"+std::to_string(sub)+"_0";
                auto translated=game.translate(key);
                if(translated!=key) std::cout << "key " << key << " = " << translated << '\n';
            }
            return 0;
        }
        const bool trace = mode == "--trace";
        const bool probe = mode == "--probe" || trace;
        Handle singleton(probe ? nullptr : CreateMutexW(nullptr,FALSE,L"Local\\TouhouNewClassicDodgeAssist"));
        if(!probe && (!singleton.value || GetLastError()==ERROR_ALREADY_EXISTS))
            throw std::runtime_error("An assist instance is already running, or its lock is unavailable. F9 stops the running instance.");
        Handle stopEvent(probe ? nullptr:CreateEventW(nullptr,TRUE,FALSE,L"Local\\TouhouNewClassicDodgeAssistStop"));
        if(!probe && !stopEvent.value) throw std::runtime_error("Cannot create stop event.");
        const int seconds = probe ? (argc>2 ? std::stoi(argv[2]) : 15) : 0;
        if (probe && (seconds<1 || seconds>3600)) throw std::runtime_error("Probe duration must be 1..3600 seconds.");
        std::cout << (probe ? "READ-ONLY probe; no keyboard injection.\n" :
            "F8: dodge. F7: red P collection. F6: autobomb. F5: autoplay (power + fire + focus + sweep).\nAll start OFF. F9: quit.\n");
        // No keyboard hook or synthetic input is installed in probe mode.
        std::unique_ptr<Keyboard> keyboard;
        if(!probe) keyboard = std::make_unique<Keyboard>();
        const auto start = Clock::now();
        auto report = start;
        Toggle dodge{false,down(VK_F8)}, collect{false,down(VK_F7)}, autoplay{false,down(VK_F5)}, autobomb{false,down(VK_F6)};
        bool scoreMode=false,rageMode=false,oneCC=false,humanize=false;
        bool lastDialogue=false;
        AutoPilot pilot;
        auto& extra=pilot.extra;
        ExtraStrategy manualCard;
        navigation::Decision route;
        uint32_t plannedFrame=std::numeric_limits<uint32_t>::max();
        BombControl bomb;
        LaserTracker laserTracker;
        blackbox::Recorder recorder;
        unsigned prevPlayerState=0;
        uint32_t lastDecisionUs=0;
        uint32_t tracedFrame=std::numeric_limits<uint32_t>::max();
        uint32_t stallFrame=0;
        Vec stallPos{};
        int stallCount=0;
        auto lastRepulse=Clock::time_point{};
        auto lastStallLog=Clock::time_point{};
        TimerResolution timerResolution;
        #ifdef TH_ASSIST_DLL
        controls::status("Gotowy",true);
        assist34::Menu autoMenu;
        live3::Session live;
        ULONGLONG until=0;
        unsigned pulse=0;
        session_stats::Meter meter;
        session_stats::Writer writer(controls::state.config.parent_path()/L"Studio");
        writer.publish(meter);auto nextStats=start;bool dirtyStats=false;
#endif
        while(!stopping && game.live()) {
#ifndef TH_ASSIST_DLL
            if(down(VK_F9)) break;
#endif
            if(stopEvent.value && WaitForSingleObject(stopEvent.value,0)==WAIT_OBJECT_0) break;
            auto tick = Clock::now();
            if(probe && std::chrono::duration<double>(tick-start).count()>=seconds) break;
            if(keyboard) keyboard->pump();
            if(keyboard) {
                // Update each key, even if another toggle changed during this tick.
                #ifdef TH_ASSIST_DLL
                auto enabled=controls::tick(game.foreground());
                bool localMode=false;
                bool requestedScore,requestedRage,requestedOneCC,requestedHuman;
                {
                    std::lock_guard lock(controls::state.mutex);
                    auto& ui=controls::state;
                    bool local=ui.background && !ui.bindings[3].hold && enabled[3] && controls::gameWindow.load() && controls::backgroundHooksReady();
                    controls::backgroundArmed=local && !ui.menu;
                    localMode=local;
                    pilot.bossPriority=ui.dps;
                    pilot.steady=ui.steady;
                    ui.knownMenu=game.promptLayout;
                    requestedScore=controls::state.scoreMode;
                    requestedRage=controls::state.rageEnabled();
                    requestedOneCC=controls::state.oneCC;
                    requestedHuman=controls::state.humanizer;
                }
                keyboard->routeTo(localMode);
                bool changed=dodge.enabled!=enabled[0] || collect.enabled!=enabled[1] || autobomb.enabled!=enabled[2] ||
                    autoplay.enabled!=enabled[3] || scoreMode!=requestedScore || rageMode!=requestedRage ||
                    oneCC!=requestedOneCC || humanize!=requestedHuman;
                scoreMode=requestedScore;
                rageMode=requestedRage;
                oneCC=requestedOneCC;
                humanize=requestedHuman;
                dodge.enabled=enabled[0]; collect.enabled=enabled[1]; autobomb.enabled=enabled[2]; autoplay.enabled=enabled[3];
#else
                bool changed=dodge.update(down(VK_F8));
                changed=collect.update(down(VK_F7)) || changed;
                changed=autoplay.update(down(VK_F5)) || changed;
                changed=autobomb.update(down(VK_F6)) || changed;
#endif
                if(changed) {
                    pilot.suspend(!autoplay.enabled);
                    plannedFrame=std::numeric_limits<uint32_t>::max();
                    keyboard->release(game.foreground());
                    if(!autoplay.enabled) keyboard->shoot(false,game.foreground());
                    std::cout << "Dodge " << (dodge.enabled ? "ON" : "OFF")
                        << " | Collect " << (collect.enabled ? "ON" : "OFF")
                        << " | Autobomb " << (autobomb.enabled ? "ON" : "OFF")
                        << " | Autoplay " << (autoplay.enabled ? "ON" : "OFF") << '\n' << std::flush;
                }
            }
            State s;
            try { s=sample(game,game.foreground() && down(VK_SHIFT)); }
            catch(const std::exception& error) {
                if(!trace) throw;
                std::cerr << "Skipped inconsistent read: " << error.what() << '\n';
                std::this_thread::sleep_for(std::chrono::milliseconds(3));
                continue;
            }
            laserTracker.update(s.lasers,s.simulationFrame);
            if(trace && tracedFrame!=s.simulationFrame) {
                tracedFrame=s.simulationFrame;
                auto target=extra.update(s.spellKey,s.simulationFrame,s.player,s.bullets,s.lasers,s.enemies);
                std::cout << "T " << s.simulationFrame << ' ' << s.scene << ' ' << s.spell << ' ' << s.playerState
                    << ' ' << s.player.x << ' ' << s.player.y << ' ' << s.bombs << ' ' << extra.phase
                    << ' ' << (target ? target->x:0) << ' ' << (target ? target->y:0) << '\n';
                for(const auto& l:s.lasers) std::cout << "L " << l.slot << ' ' << l.phase << ' ' << l.timer << ' '
                    << l.origin.x << ' ' << l.origin.y << ' ' << l.angle << ' ' << l.turn << ' ' << l.width
                    << ' ' << l.start << ' ' << l.end << ' ' << l.startTime << ' ' << l.duration
                    << ' ' << l.maxLength << ' ' << l.speed << ' ' << l.drift.x << ' ' << l.drift.y << '\n';
                for(const auto& e:s.enemies) std::cout << "E " << e.p.x << ' ' << e.p.y << ' ' << e.life
                    << ' ' << e.boss << ' ' << e.collidable << ' ' << e.damageable << ' ' << e.size.x << ' ' << e.size.y
                    << ' ' << e.v.x << ' ' << e.v.y << ' ' << e.itemDrop << '\n';
                for(const auto& b:s.bullets)
                    std::cout << "B " << b.p.x << ' ' << b.p.y << ' ' << b.v.x << ' ' << b.v.y << ' ' << b.radius << ' ' << b.age
                        << ' ' << b.state << ' ' << b.exFlags << '\n';
                for(const auto& item:s.items)
                    std::cout << "I " << item.type << ' ' << item.p.x << ' ' << item.p.y << ' ' << item.v.x << ' ' << item.v.y << ' ' << item.homing << '\n';
                std::cout << "S " << s.fast << ' ' << s.slow << ' ' << s.radius << ' ' << s.power << ' ' << s.bombActive
                    << ' ' << s.active << ' ' << s.dialogue << ' ' << s.spellKey << '\n';
                std::cout << std::flush;
            }
            // A clear field still needs collection / attack. Pause is read directly from the game.
            bool active = s.active;
            Direction d{};
            bool correction = false;
            bool focused=false;
            Intent intent{};
            if(keyboard) {
                bool foreground=game.foreground();
                bool inWindow=controls::backgroundArmed && !IsIconic(controls::gameWindow.load());
                bool playing=active && (foreground || inWindow);
                bool showPrediction=false,cue=false;
#ifdef TH_ASSIST_DLL
                {
                    std::lock_guard lock(controls::state.mutex); auto& ui=controls::state;
                    playing=playing && !ui.menu;
                    cue=ui.cue && foreground && !ui.menu;
                    const auto nowMs=GetTickCount64();
                    if(playing && !s.dialogue && (ui.zones || ui.meter) && nowMs-ui.danger.stamp>=45)
                        ui.danger.sample(s,ui.zones,nowMs);
                    if(!playing || s.dialogue) ui.danger.stamp=0;
                    assist34::Prompt prompt;
                    if(!ui.menu && !ui.cue && s.scene==2 && !active && (foreground || inWindow) &&
                        controls::backgroundHooksReady() && (ui.retry || ui.resume)) {
                        try {prompt=gamePrompt(game,ui.retry,ui.resume);} catch(const std::exception&) {}
                    }
                    if(prompt.kind!=autoMenu.kind || prompt.phase!=autoMenu.phase || !prompt.kind ||
                        (prompt.kind==1 && prompt.index!=2)) until=0;
                    if(auto key=autoMenu.step(prompt,nowMs)) {pulse=key;until=nowMs+70;}
                    unsigned restartKey=0;
                    if(game.promptLayout && s.scene==2 && (ui.resetMode || ui.recordAuto || ui.cardProfiles || ui.countdown || ui.liveStats || live.w.out.is_open())) {
                        auto flags=game.read<std::array<unsigned char,10>>(game.layout.pause);
                        int st=game.read<int>(0x48f314);
                        bool practice=flags[4]!=0;
                        bool valid=st>=1 && st<=7 && !flags[5] && !flags[8];
                        bool armed=valid && foreground && !ui.menu && !ui.cue && controls::backgroundHooksReady()
                            && !game.read<unsigned char>(0x48f31a) && !flags[1] && !flags[6] &&
                            ((ui.resetMode==1 && practice) || (ui.resetMode==2 && !practice));
                        bool fresh=live.stage!=st || live.last>s.simulationFrame;
                        if(fresh) {
                            live.stats={};
                            if(st==1 || practice || live.stage==st) live.restart={};
                        }
                        bool death=s.playerState==2 && prevPlayerState!=2 && live.stats.valid;
                        restartKey=live.restart.step(armed,death,flags[0],practice?1:ui.lossLimit,nowMs);
                        if(valid && (active || death) && !flags[0] && (fresh || death || !live.stats.valid || live.stats.tick!=s.simulationFrame || (ui.recordAuto && !live.w.out.is_open()))) {
                            auto& a=live.stats;
                            live.record(ui.config.parent_path()/L"ReplayEdit"/L"Recordings",s,st,ui.recordAuto,extra.phase);
                            if(live.failed) {ui.recError=true;ui.recordAuto=false;live.failed=false;}
                            if(!a.valid || a.tick!=s.simulationFrame || death) {
                                a.update(s,keyboard->shooting(),ui.liveStats || ui.countdown);
                                ui.liveLine.clear();
                                if(ui.countdown) ui.liveLine=a.eta>0?"T-"+std::to_string(a.eta)+"f / "+std::to_string(a.eta*1000/60)+"ms":"T > 1s";
                                if(ui.liveStats) ui.liveLine+="  U "+std::to_string(a.dodges)+"  HIT "+std::to_string(a.hits)+"  B "+std::to_string(a.bombs)+"  DPS "+(a.target?std::to_string(100*a.on/a.target)+"%":"--");
                            }
                            auto k=std::to_wstring(st)+L"_"+std::to_wstring(s.spell);
                            if(k!=live.key) {
                                live.key=k;
                                live.profile=s.spell<0?0:GetPrivateProfileIntW(L"CardProfiles",k.c_str(),0,ui.config.c_str());
                            }
                        }
                        if(ui.cardProfiles && live.profile && live.card==s.spell) {
                                pilot.bossPriority=live.profile==2;
                                pilot.steady=true;
                        }
                    } else {
                        live.restart={};live.key.clear();ui.liveLine.clear();
                        if(live.stage) live.record({},s,0,false,0);
                    }
                    if(!ui.recordAuto && live.w.out.is_open()) live.record({},s,live.stage,false,0);
                    controls::promptFrame=restartKey?restartKey:(nowMs<until?pulse:0);
                    controls::skipFrame=controls::skipKeys(s.scene,s.dialogue,playing,ui.skipDialogue,ui.skipCredits,
                        !ui.cue && !ui.menu && (foreground || inWindow) && controls::backgroundHooksReady(),GetTickCount64());
                    if(!cue || !playing || s.dialogue) ui.cueTime=0;
                    ui.playing=playing; ui.bullets=int(s.bullets.size()); ui.lasers=int(s.lasers.size());
                    ui.power=s.power; ui.bombs=s.bombs; ui.lunatic=s.scene==2 && s.difficulty==scoring::Rules::lunaticLevel;
                    ui.difficulty=s.scene==2 ? s.difficulty:-1;
                    const auto* currentCard=s.scene==2 ? extraProfile(s.spellKey):nullptr;
                    ui.pattern=currentCard ? std::string(currentCard->name):"--";
                    // Copy raw geometry before obstacles() adds virtual body circles.
                    ui.hitboxes.capture(playing && ui.showEnemyHitboxes,playing && ui.showSpellHitboxes,
                                        s.enemies,s.bullets,s.lasers,
                                        playing && ui.showPlayerHitbox,s.player,s.radius,
                                        ui.dangerOnly ? float(ui.dangerRadius):0.f);
                    pilot.preferredPoint=ui.routes.step(s.scene==2 ? s.spellKey:"",s.player,s.simulationFrame,playing);
                    ui.hitboxTime=GetTickCount64();
                    ui.lastDecisionMs=autoplay.enabled ? lastDecisionUs/1000.f:0.f;
                    showPrediction=ui.showPrediction || (ui.ghost && cue);
                    if(!showPrediction || !playing || !(dodge.enabled || collect.enabled || autoplay.enabled || (ui.ghost && cue))) ui.prediction.count=0;
                }
#endif
                auto threats=obstacles(s.bullets,s.enemies);
                double now=std::chrono::duration<double>(tick-start).count();
                bool autoMove=autoplay.enabled;
                const bool effectiveOneCC=autoMove && oneCC;
                bool advise=cue && !s.dialogue;
                if((!autoMove && !advise) || !playing) {
                    pilot.suspend((!autoMove && !advise) || s.scene!=2);
                    plannedFrame=std::numeric_limits<uint32_t>::max();
                }
                if(playing && (dodge.enabled || collect.enabled || autoMove || advise)) {
                    auto user = keyboard->user();
                    const bool forced=keyboard->physicalFocus();
                    if(autoMove || advise) {
                        if(plannedFrame!=s.simulationFrame || lastDialogue!=s.dialogue || (forced && !route.focus) || (showPrediction && !route.path.count)) {
                            const auto dt0=Clock::now();
                            route=pilot.decide(s,threats,now,scoreMode,humanize,forced,showPrediction,rageMode,effectiveOneCC);
                            lastDecisionUs=uint32_t(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-dt0).count());
                            plannedFrame=s.simulationFrame;
                            lastDialogue=s.dialogue;
                        }
                        intent=pilot.intent;
                        d=route.direction; focused=route.focus; s.speed=focused ? s.slow:s.fast;
                    } else {
                        focused=forced; s.speed=focused ? s.slow:s.fast;
                        intent=intention(s.player,s.fast,s.items,s.enemies,user,collect.enabled,false,s.power);
                        d=plan(s.player,s.speed,s.radius,threats,intent.direction,s.lasers);
                    }
                    correction = !cue && (autoMove || d != user);
                    if(advise) {
                        std::lock_guard lock(controls::state.mutex);
                        auto& ui=controls::state;
                        ui.cueDir=d;ui.cueAt=s.player;ui.cueTime=GetTickCount64();
                    }
#ifdef TH_ASSIST_DLL
                    if(showPrediction && (!cue || advise)) {
                        auto path=(autoMove || advise) ? route.path:prediction::project(s.player,d,s.speed);
                        if(!autoMove && !advise) { path.target=intent.target; path.focus=focused; }
                        std::lock_guard lock(controls::state.mutex);
                        controls::state.prediction=path; controls::state.predictionTime=GetTickCount64();
                    }
#endif
                    if(correction && (inWindow || game.foreground())) {
                        keyboard->correct(d,autoMove,focused);
                        if(autoMove && !s.dialogue && s.playerState==0 && d!=Direction{}) {
                            if(s.simulationFrame!=stallFrame) {
                                const bool xStuck=d.x!=0 && ((d.x<0 && s.player.x>10.f) || (d.x>0 && s.player.x<374.f)) &&
                                    std::abs(s.player.x-stallPos.x)<.05f;
                                const bool yStuck=d.y!=0 && ((d.y<0 && s.player.y>18.f) || (d.y>0 && s.player.y<430.f)) &&
                                    std::abs(s.player.y-stallPos.y)<.05f;
                                if(stallFrame!=0 && s.simulationFrame-stallFrame<=4 && (xStuck || yStuck)) ++stallCount;
                                else stallCount=0;
                                stallFrame=s.simulationFrame;
                                stallPos=s.player;
                                if(stallCount>=4 && tick-lastRepulse>=std::chrono::milliseconds(250) && game.foreground()) {
                                    lastRepulse=tick;
                                    keyboard->repulse(d,focused);
                                    if(tick-lastStallLog>=std::chrono::seconds(1)) {
                                        lastStallLog=tick;
#ifdef TH_ASSIST_DLL
                                        std::ofstream out(controls::state.config.parent_path()/L"overlay.log",std::ios::app);
                                        out<<"stall repulse f="<<s.simulationFrame<<" pos=("<<s.player.x<<','<<s.player.y
                                           <<") dir=("<<d.x<<','<<d.y<<") focus="<<focused<<" xStuck="<<xStuck<<" yStuck="<<yStuck<<'\n';
#endif
                                    }
                                }
                            }
                        } else {
                            stallCount=0; stallFrame=0;
                        }
                    } else {
                        keyboard->release(game.foreground());
                        stallCount=0; stallFrame=0;
                    }
                } else {
                    keyboard->release(game.foreground());
                    stallCount=0; stallFrame=0;
                }
                bool stillHere=inWindow || game.foreground();
                keyboard->focus(autoMove && playing && stillHere && focused,stillHere);
                keyboard->shoot(autoplay.enabled && playing && stillHere && (!autoMove || pilot.entry.canFire(s,now,effectiveOneCC)),stillHere);
                // 1CC is active only during Autoplay and strictly forbids bombing even if F6 is armed.
                bool eligible=!effectiveOneCC && bombEligible(playing,autobomb.enabled,s.playerState,
                    s.bombActive,s.dialogue,s.grace);
                bool imminentTrail=autoMove && extra.card==ExtraCard::Laevateinn && plannedFrame==s.simulationFrame && route.safeFrames<3;
                bool trapped=eligible && (imminentTrail || !escapeAvailable(s.player,s.radius,threats,
                    keyboard->physicalFocus() ? s.slow:s.fast,s.slow,s.lasers));
                stillHere=inWindow || game.foreground();
                keyboard->bomb(!effectiveOneCC && bomb.update(now,eligible && stillHere,trapped),stillHere);
                keyboard->publish();
#ifdef TH_ASSIST_DLL
                bool measured=playing && autoMove && !cue && !s.dialogue && s.scene==2 && s.playerState==0;
                bool hit=autoMove && s.scene==2 && s.playerState==2 && prevPlayerState!=2;
                meter.sample(s.simulationFrame,inWindow?(foreground?1:2):0,measured,hit);
                dirtyStats|=measured || hit;
                if(dirtyStats && (tick>=nextStats || hit || !measured)) {
                    writer.publish(meter);nextStats=tick+std::chrono::seconds(2);dirtyStats=false;
                }
#endif
                // Record last ~5s of unique frames for automatic death blackbox dumps.
                const auto* liveCard=s.scene==2 ? extraProfile(s.spellKey):nullptr;
                const std::string cardName=liveCard ? std::string(liveCard->name):std::string{};
                if(autoMove || !liveCard) manualCard.reset();
                else if(playing && (!recorder.latest() || recorder.latest()->frame!=s.simulationFrame))
                    manualCard.update(s.spellKey,s.simulationFrame,s.player,s.bullets,s.lasers,s.enemies);
                const int recordedPhase=autoMove ? extra.phase:manualCard.phase;
                if(s.scene==2 && s.playerState==2 && prevPlayerState!=2 && recorder.size()>0) {
                    auto hit=recorder.classify(s.player,s.radius,s.enemies,s.bullets,s.lasers,
                                               s.simulationFrame,cardName,recordedPhase);
                    recorder.record(s.simulationFrame,s.scene,s.spell,s.difficulty,s.power,s.bombs,s.playerState,
                                    s.dialogue,s.player,s.fast,s.slow,s.radius,false,{},false,0,0,0,s.spellKey,
                                    cardName,hit.phase,"Hit",{},s.enemies,s.bullets,s.lasers);
#ifdef TH_ASSIST_DLL
                    int lang=0;
                    std::filesystem::path folder;
                    {
                        std::lock_guard lock(controls::state.mutex);
                        lang=int(controls::state.language);
                        controls::state.lastHit=hit.format(lang);
                        folder=controls::state.config.parent_path();
                    }
                    std::string header="Scarlet Assist "+std::string(app::version)+" auto="+std::to_string(autoMove)+
                        " score="+std::to_string(scoreMode)+" rage="+std::to_string(rageMode)+
                        " 1cc="+std::to_string(oneCC)+" human="+std::to_string(humanize)+
                        " fast="+std::to_string(s.fast)+" slow="+std::to_string(s.slow)+" radius="+std::to_string(s.radius);
                    auto dumped=recorder.flush(folder,header,hit,20);
                    if(!dumped.empty()) {
                        std::ofstream out(folder/L"overlay.log",std::ios::app);
                        out<<"blackbox saved "<<dumped.filename().string()<<" cause="<<hit.cause
                           <<" frame="<<hit.frame<<" safe="<<hit.safeFrames<<'\n';
                    }
#else
                    std::cout<<"BLACKBOX HIT: "<<hit.format(1)<<'\n'<<std::flush;
#endif
                } else if(s.scene==2 && playing && !s.dialogue && (s.playerState==0 || s.playerState==3)) {
                    recorder.record(s.simulationFrame,s.scene,s.spell,s.difficulty,s.power,s.bombs,s.playerState,
                                    s.dialogue,s.player,s.fast,s.slow,s.radius,
                                    autoMove,d,focused,route.safeFrames,route.margin,lastDecisionUs,
                                    s.spellKey,cardName,recordedPhase,std::string(objectiveName(intent.objective)),
                                    intent.target,s.enemies,s.bullets,s.lasers);
                } else if(s.scene!=2) {
                    recorder.reset();
                }
                prevPlayerState=s.playerState;
            }
            if(tick>=report) {
                int redCount=0, bossLife=0;
                for(const auto& item:s.items) if(redPower(item.type)) ++redCount;
                for(const auto& enemy:s.enemies) if(enemy.boss) bossLife+=enemy.life;
                std::cout << "F8=" << dodge.enabled << " F7=" << collect.enabled << " F6=" << autobomb.enabled << " F5=" << autoplay.enabled
                    << " scorePriority=" << scoreMode
                    << " rage=" << (scoreMode && rageMode)
                    << " oneCC=" << (autoplay.enabled && oneCC)
                    << " humanizer=" << humanize
                    << " objective=" << objectiveName(intent.objective) << " scene=" << s.scene << " active=" << s.active << " player=(" << s.player.x << ',' << s.player.y
                    << ") state=" << s.playerState << " speed=" << s.speed << " radius=" << s.radius
                    << " bullets=" << s.bullets.size() << " lasers=" << s.lasers.size() << " items=" << s.items.size() << " enemies=" << s.enemies.size()
                    << " redP=" << redCount << " bossHP=" << bossLife
                    << " difficulty=" << s.difficulty << " power=" << s.power << "/128 bombs=" << s.bombs << " bombActive=" << s.bombActive
                    << " grace=" << s.grace << " dialogue=" << s.dialogue << " focus=" << focused
                    << " routeFrames=" << route.safeFrames
                    << " spell=" << s.spell << " spellState=" << s.spellState
                    << " pattern=" << (extra.profile ? extra.profile->name:std::string_view("none"))
                    << " patternPhase=" << extra.phase
                    << " pivot=" << extra.boss.x << ',' << extra.boss.y << " pivotKnown=" << extra.bossKnown << " orbit=" << extra.orbit
                    << " correction=" << correction << " dir=" << d.x << ',' << d.y << '\n' << std::flush;
                if(probe) {
                    if(!s.spellKey.empty()) std::cout << "  spellKey=" << s.spellKey << '\n';
                    for(const auto& item:s.items) if(redPower(item.type)) {
                        std::cout << "  red P type=" << item.type << " pos=" << item.p.x << ',' << item.p.y << " velocity=" << item.v.x << ',' << item.v.y << '\n';
                        break;
                    }
                    if(!s.enemies.empty()) {
                        const auto& e=s.enemies.front();
                        std::cout << "  enemy pos=" << e.p.x << ',' << e.p.y << " hp=" << e.life << " boss=" << e.boss
                            << " damageable=" << e.damageable << " size=" << e.size.x << ',' << e.size.y << '\n';
                    }
                }
                if(probe) for(const auto& l:s.lasers) {
                    auto [a,b]=laserSegment(l,0);
                    std::cout << "  laser slot=" << l.slot << " phase=" << l.phase << " timer=" << l.timer
                        << " startTime=" << l.startTime << " duration=" << l.duration << " width=" << l.width
                        << " from=" << a.x << ',' << a.y << " to=" << b.x << ',' << b.y
                        << " speed=" << l.speed << " turn=" << l.turn << '\n';
                }
                if(probe && !s.bullets.empty()) {
                    const auto& b=s.bullets.front();
                    std::cout << "  first bullet pos=" << b.p.x << ',' << b.p.y << " velocity=" << b.v.x << ',' << b.v.y << " radius=" << b.radius << '\n';
                }
                report=tick+std::chrono::seconds(1);
            }
            std::this_thread::sleep_until(tick+std::chrono::milliseconds(3));
        }
#ifdef TH_ASSIST_DLL
        writer.publish(meter);
#endif
        if(keyboard) { keyboard->release(game.foreground()); keyboard->shoot(false,game.foreground()); keyboard->focus(false,game.foreground()); keyboard->bomb(false,game.foreground()); }
        return 0;
    } catch(const std::exception& error) {
#ifdef TH_ASSIST_DLL
        controls::status(error.what());
#endif
        std::cerr << "ERROR: " << error.what() << '\n'; return 1; }
}




#if !defined(TH_ASSIST_DLL) && !defined(TH_ASSIST_LIBRARY)
int main(int argc,char** argv) { return assistMain(argc,argv); }
#endif





