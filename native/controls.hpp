#pragma once
#include <windows.h>
#include <array>
#include <algorithm>
#include <stdexcept>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include "i18n.hpp"
#include "prediction.hpp"
#include "hitboxes.hpp"
#include "extra.hpp"
#include "assist34.hpp"
#include <sstream>
namespace controls {
inline std::atomic<HWND> gameWindow{nullptr};
inline std::atomic_bool backgroundArmed{false};
// Keep the pressed and overridden lanes together. A poll must never mix two ticks.
inline std::atomic<uint32_t> virtualFrame{0};
inline std::atomic<uint32_t> promptFrame{0};
inline std::atomic<uint32_t> skipFrame{0};
inline std::atomic_bool hookKeyboardOk{false};
inline std::atomic_bool hookDirectInputOk{false};
inline bool backgroundHooksReady() { return hookKeyboardOk.load() || hookDirectInputOk.load(); }
inline void clearVirtualKeys() { virtualFrame=0; }
inline void setVirtualKeys(uint32_t pressedMask,uint32_t ownMask) {
    virtualFrame.store((pressedMask&255u)|((ownMask&255u)<<8),std::memory_order_relaxed);
}
// New Classic dispatches both endings and the subsequent staff roll in scene 10.
// Hold LCtrl for fast-forward and pulse Z for prompts that require a rising edge.
inline uint32_t skipKeys(int scene,bool dialogue,bool active,bool dialogs,bool credits,
                         bool allowed,ULONGLONG ms) {
    if(!allowed || !((scene==2 && active && dialogue && dialogs) || (scene==10 && credits))) return 0;
    return 1u | ((ms/84u)%2u ? 2u:0u);
}
inline bool foreground();
inline bool overrideInputs() {
    return backgroundArmed || ((skipFrame.load() || promptFrame.load()) && foreground());
}
inline void applySkip(uint8_t* data,bool direct) {
    if(auto k=promptFrame.load()) {
        if(k==8 || k==16) { data[direct?0x01:VK_ESCAPE]=k==8?128:0;data[direct?0x13:'R']=k==16?128:0;return; }
        data[direct?0x2c:'Z']=k==2?128:0;
        data[direct?0xc8:VK_UP]=k==4?128:0;
        return;
    }
    const auto mask=skipFrame.load();
    if(!mask) return;
    data[direct?0x1d:VK_LCONTROL]=0x80;
    if(!direct) data[VK_CONTROL]=0x80;
    data[direct?0x2c:'Z']=(mask&2u)?0x80:0;
}
// Exact key order matches Keyboard::keys in main.cpp and th06nc.exe VK->DIK table.
inline constexpr std::array<uint8_t,8> laneVk{VK_LEFT,VK_UP,VK_RIGHT,VK_DOWN,'Z',VK_LSHIFT,'X',VK_RSHIFT};
inline constexpr std::array<uint8_t,8> laneDik{0xCB,0xC8,0xCD,0xD0,0x2C,0x2A,0x2D,0x36};
inline void applyVirtualKeys(uint8_t* vkState,bool isForeground) {
    if(!vkState) return;
    const auto frame=virtualFrame.load(std::memory_order_relaxed);
    const uint32_t pressed=frame&255u, owned=frame>>8;
    if(!isForeground) std::memset(vkState,0,256);
    for(size_t i=0;i<laneVk.size();++i) {
        const uint32_t bit=1u<<i;
        if(!isForeground || (owned&bit)) vkState[laneVk[i]]=(pressed&bit) ? 0x80u:0x00u;
    }
    const bool shiftBit=(pressed&((1u<<5)|(1u<<7)))!=0;
    const bool shiftOwn=(owned&((1u<<5)|(1u<<7)))!=0;
    if(!isForeground || shiftOwn) vkState[VK_SHIFT]=shiftBit ? 0x80u:0x00u;
    applySkip(vkState,false);
}
inline void applyDirectInputKeys(uint8_t* dikState,bool isForeground) {
    if(!dikState) return;
    const auto frame=virtualFrame.load(std::memory_order_relaxed);
    const uint32_t pressed=frame&255u, owned=frame>>8;
    if(!isForeground) std::memset(dikState,0,256);
    for(size_t i=0;i<laneDik.size();++i) {
        const uint32_t bit=1u<<i;
        if(!isForeground || (owned&bit)) dikState[laneDik[i]]=(pressed&bit) ? 0x80u:0x00u;
    }
    applySkip(dikState,true);
}
inline bool postGameKey(HWND window,int key,bool pressed,bool extended) {
    DWORD pid=0;
    if(!window || !GetWindowThreadProcessId(window,&pid) || pid!=GetCurrentProcessId()) return false;
    auto scan=MapVirtualKeyW(key,MAPVK_VK_TO_VSC);
    LPARAM bits=1|(scan<<16)|(extended?1u<<24:0u)|(pressed?0u:0xc0000000u);
    return PostMessageW(window,pressed?WM_KEYDOWN:WM_KEYUP,key==VK_LSHIFT?VK_SHIFT:key,bits)!=0;
}
struct CardRoute {
    bool enabled=false;
    int radius=12;
    std::vector<Vec> points;
    void add(Vec p) {
        if(points.size()<32 && std::isfinite(p.x) && std::isfinite(p.y))
            points.push_back({std::clamp(p.x,8.f,376.f),std::clamp(p.y,16.f,432.f)});
    }
};
struct Routes {
    std::array<CardRoute,extraProfiles.size()> cards;
    int editor=0,recording=-1,active=-1;
    size_t cursor=0;
    uint32_t frame=0;
    std::optional<Vec> step(std::string_view key,Vec player,uint32_t now,bool playing) {
        auto* profile=extraProfile(key);
        int index=profile ? int(profile-extraProfiles.data()):-1;
        if(active!=index || now<frame) { cursor=0; active=index; }
        frame=now;
        if(index<0 || !playing) return {};
        auto& r=cards[size_t(index)];
        auto distance=[&](Vec p){return std::hypot(p.x-player.x,p.y-player.y);};
        if(recording==index) {
            if(r.points.empty() || distance(r.points.back())>=std::max(16,r.radius)) r.add(player);
            return {};
        }
        if(!r.enabled || r.points.empty()) return {};
        cursor=std::min(cursor,r.points.size()-1);
        if(cursor+1<r.points.size() && distance(r.points[cursor])<=r.radius) ++cursor;
        return r.points[cursor];
    }
};
struct Binding {
    int key=0;
    bool hold=false, enabled=false, active=false, blocked=false;
    void press(bool rising) { if(rising && !hold && !blocked) enabled=!enabled; }
    void tick(bool down,bool usable) { if(!down) blocked=false; active=usable && enabled && (!hold || (down && !blocked)); }
    void bind(int value,bool isDown) { key=value; blocked=isDown; active=false; }
};
enum class Profile { Custom, OneCC, Record, Training };
struct Shared {
    std::mutex mutex;
    std::array<Binding,4> bindings{{{VK_F8},{VK_F7},{VK_F6},{VK_F5}}};
    std::array<bool,256> physical{};
    std::atomic_bool menu{true};
    int capture=-1;
    i18n::Language language=i18n::Language::English;
    bool saveFailed=false, stopped=false;
    std::string status, pattern, lastHit;
    float lastDecisionMs=0.f;
    int bullets=0, lasers=0, power=0, bombs=0, difficulty=-1;
    bool playing=false, ready=false;
    bool showPrediction=false, showHud=true, background=false;
    bool showEnemyHitboxes=false, showSpellHitboxes=false;
    bool showPlayerHitbox=false, showPocLine=false;
    bool dangerOnly=false;
    int dangerRadius=80;
    bool cue=false,skipDialogue=false,skipCredits=false;
    Vec cueAt{};
    Direction cueDir{};
    ULONGLONG cueTime=0;
    int reloadStatus=0;
    bool dps=false,steady=false,zones=false,meter=false,retry=false,resume=false,knownMenu=false;
    bool ghost=false,countdown=false,liveStats=false,recordAuto=false,cardProfiles=false,recError=false;
    int resetMode=0,lossLimit=1,hudX=1,hudY=1,hudSize=100,hudAlpha=100;
    std::string liveLine;
    assist34::Map danger;
    Routes routes;
    hitboxes::Frame hitboxes;
    ULONGLONG hitboxTime=0;
    bool scoreMode=false;
    bool rage=false;
    bool oneCC=false;
    bool rageEnabled() const { return scoreMode && rage; }
    void setScoreMode(bool value) {
        scoreMode=value;
        if(!scoreMode) rage=false;
    }
    Profile profile() const {
        if(!bindings[0].enabled && !bindings[1].enabled && !bindings[2].enabled && !bindings[3].enabled &&
           !scoreMode && !oneCC && showEnemyHitboxes && showSpellHitboxes && showPlayerHitbox && showPocLine)
            return Profile::Training;
        if(scoreMode && !rage && oneCC && !humanizer) return Profile::OneCC;
        if(scoreMode && rage && !oneCC && !humanizer) return Profile::Record;
        return Profile::Custom;
    }
    void applyProfile(Profile value) {
        cue=false;cueTime=0;
        if(value==Profile::Training) {
            for(auto& b:bindings) { b.enabled=false; b.active=false; }
            setScoreMode(false); oneCC=false; humanizer=false;
            showEnemyHitboxes=showSpellHitboxes=showPlayerHitbox=showPocLine=true;
        } else if(value==Profile::OneCC) {
            bindings[0].enabled=bindings[1].enabled=bindings[2].enabled=false;
            bindings[3].enabled=true;
            setScoreMode(true); rage=false; oneCC=true; humanizer=false;
        } else if(value==Profile::Record) {
            bindings[0].enabled=bindings[1].enabled=bindings[2].enabled=false;
            bindings[3].enabled=true;
            setScoreMode(true); rage=true; oneCC=false; humanizer=false;
        }
    }
    bool lunatic=false;
    bool humanizer=false;
    prediction::Path prediction;
    ULONGLONG predictionTime=0;
    std::filesystem::path config;
    bool held(int key) const {
        if(key==VK_SHIFT) return physical[VK_LSHIFT] || physical[VK_RSHIFT];
        if(key==VK_CONTROL) return physical[VK_LCONTROL] || physical[VK_RCONTROL];
        if(key==VK_MENU) return physical[VK_LMENU] || physical[VK_RMENU];
        return key>0 && key<256 && physical[key];
    }
    void stop() {
        resetMode=0;ghost=recordAuto=false;retry=resume=zones=meter=false;promptFrame=0;
        cue=skipDialogue=skipCredits=false;cueTime=0;skipFrame=0;
        routes.recording=-1;
        for(auto& b:bindings) { b.enabled=false; b.active=false; b.blocked=true; }
        prediction.count=0; capture=-1;
        showEnemyHitboxes=showSpellHitboxes=showPlayerHitbox=showPocLine=false;
        hitboxes.clear();
    }
};
inline Shared state;
inline void saveRoute(int idx) {
    const auto& r=state.routes.cards.at(size_t(idx));
    std::wostringstream out;
    out<<int(r.enabled)<<' '<<r.radius;
    for(auto p:r.points) out<<' '<<int(std::round(p.x))<<' '<<int(std::round(p.y));
    if(!WritePrivateProfileStringW(L"Extra",(L"Route"+std::to_wstring(idx)).c_str(),out.str().c_str(),state.config.c_str())) state.saveFailed=true;
    state.routes.cursor=0;
}
inline void savePlus() {
    auto put=[](const wchar_t* name,int value){if(!WritePrivateProfileStringW(L"AssistPlus",name,std::to_wstring(value).c_str(),state.config.c_str())) state.saveFailed=true;};
    put(L"dps",state.dps);
    put(L"steady",state.steady);
    put(L"zones",state.zones);
    put(L"meter",state.meter);
    put(L"countdown",state.countdown);
    put(L"liveStats",state.liveStats);
    put(L"recordAuto",state.recordAuto);
    put(L"cardProfiles",state.cardProfiles);
    put(L"hudX",state.hudX);
    put(L"hudY",state.hudY);
    put(L"hudSize",state.hudSize);
    put(L"hudAlpha",state.hudAlpha);
    put(L"lossLimit",state.lossLimit);
}
inline void save() {
    state.saveFailed=!WritePrivateProfileStringW(L"UI",L"Language",std::to_wstring(int(state.language)).c_str(),state.config.c_str());
    if(!WritePrivateProfileStringW(L"UI",L"Prediction",state.showPrediction ? L"1":L"0",state.config.c_str())) state.saveFailed=true;
    if(!WritePrivateProfileStringW(L"UI",L"ShowHud",state.showHud ? L"1":L"0",state.config.c_str())) state.saveFailed=true;
    if(!WritePrivateProfileStringW(L"UI",L"EnemyHitboxes",state.showEnemyHitboxes ? L"1":L"0",state.config.c_str())) state.saveFailed=true;
    if(!WritePrivateProfileStringW(L"UI",L"SpellHitboxes",state.showSpellHitboxes ? L"1":L"0",state.config.c_str())) state.saveFailed=true;
    if(!WritePrivateProfileStringW(L"UI",L"PlayerHitbox",state.showPlayerHitbox ? L"1":L"0",state.config.c_str())) state.saveFailed=true;
    if(!WritePrivateProfileStringW(L"UI",L"PocLine",state.showPocLine ? L"1":L"0",state.config.c_str())) state.saveFailed=true;
    if(!WritePrivateProfileStringW(L"UI",L"Near",state.dangerOnly?L"1":L"0",state.config.c_str()) ||
       !WritePrivateProfileStringW(L"UI",L"NearRadius",std::to_wstring(state.dangerRadius).c_str(),state.config.c_str())) state.saveFailed=true;
    if(!WritePrivateProfileStringW(L"Feature3",L"ScoreMode",state.scoreMode ? L"1":L"0",state.config.c_str())) state.saveFailed=true;
    if(!WritePrivateProfileStringW(L"Feature3",L"Rage",state.rageEnabled() ? L"1":L"0",state.config.c_str())) state.saveFailed=true;
    if(!WritePrivateProfileStringW(L"Feature3",L"OneCC",state.oneCC ? L"1":L"0",state.config.c_str())) state.saveFailed=true;
    if(!WritePrivateProfileStringW(L"Feature3",L"Humanizer",state.humanizer ? L"1":L"0",state.config.c_str())) state.saveFailed=true;
    for(int i=0;i<4;++i) {
        auto section=L"Feature"+std::to_wstring(i);
        if(!WritePrivateProfileStringW(section.c_str(),L"Key",std::to_wstring(state.bindings[i].key).c_str(),state.config.c_str())) state.saveFailed=true;
        if(!WritePrivateProfileStringW(section.c_str(),L"Hold",state.bindings[i].hold ? L"1":L"0",state.config.c_str())) state.saveFailed=true;
    }
}
inline void stopAll() {
    backgroundArmed=false;
    clearVirtualKeys();
    bool changed=state.showEnemyHitboxes || state.showSpellHitboxes || state.showPlayerHitbox || state.showPocLine;
    state.stop();
    if(changed) save();
}
inline bool reloadRoutes() {
    if(state.routes.recording>=0) return false;
    Routes updated; updated.editor=state.routes.editor;
    std::error_code ec;
    if(!std::filesystem::is_regular_file(state.config,ec)) return false;
    bool found=false;
    for(int idx=0;idx<int(extraProfiles.size());++idx) {
        wchar_t buf[512]{};
        auto n=GetPrivateProfileStringW(L"Extra",(L"Route"+std::to_wstring(idx)).c_str(),L"",buf,512,state.config.c_str());
        if(!n) continue;
        if(n>=511) return false;
        found=true;
        std::wistringstream in(buf);
        auto& r=updated.cards[idx]; int enabled=0;
        if(!(in>>enabled>>r.radius) || (enabled!=0 && enabled!=1) || r.radius<4 || r.radius>48) return false;
        r.enabled=enabled==1;
        Vec p;
        while(in>>std::ws && !in.eof()) {
            if(!(in>>p.x>>p.y) || !std::isfinite(p.x) || !std::isfinite(p.y) || r.points.size()>=32) return false;
            r.add(p);
        }
    }
    if(!found) return false;
    state.routes=std::move(updated);
    return true;
}
inline void readPreferences() {
    auto get=[](const wchar_t* name,int value){return int(GetPrivateProfileIntW(L"AssistPlus",name,value,state.config.c_str()));};
    state.dps=get(L"dps",0)==1;
    state.steady=get(L"steady",0)==1;
    state.zones=get(L"zones",0)==1;
    state.meter=get(L"meter",0)==1;
    state.countdown=get(L"countdown",0)==1;
    state.liveStats=get(L"liveStats",0)==1;
    state.recordAuto=get(L"recordAuto",0)==1;
    state.cardProfiles=get(L"cardProfiles",0)==1;
    state.hudX=std::clamp(get(L"hudX",1),0,100);
    state.hudY=std::clamp(get(L"hudY",1),0,100);
    state.hudSize=std::clamp(get(L"hudSize",100),60,175);
    state.hudAlpha=std::clamp(get(L"hudAlpha",100),15,100);
    state.lossLimit=std::clamp(get(L"lossLimit",1),1,9);

    state.routes={};
    state.dangerOnly=GetPrivateProfileIntW(L"UI",L"Near",0,state.config.c_str())==1;
    state.dangerRadius=std::clamp(int(GetPrivateProfileIntW(L"UI",L"NearRadius",80,state.config.c_str())),12,320);
    reloadRoutes();
    state.language=i18n::valid(int(GetPrivateProfileIntW(L"UI",L"Language",0,state.config.c_str())));
    state.showPrediction=GetPrivateProfileIntW(L"UI",L"Prediction",0,state.config.c_str())==1;
    state.showHud=GetPrivateProfileIntW(L"UI",L"ShowHud",1,state.config.c_str())==1;
    state.showEnemyHitboxes=GetPrivateProfileIntW(L"UI",L"EnemyHitboxes",0,state.config.c_str())==1;
    state.showSpellHitboxes=GetPrivateProfileIntW(L"UI",L"SpellHitboxes",0,state.config.c_str())==1;
    state.showPlayerHitbox=GetPrivateProfileIntW(L"UI",L"PlayerHitbox",0,state.config.c_str())==1;
    state.showPocLine=GetPrivateProfileIntW(L"UI",L"PocLine",0,state.config.c_str())==1;
    state.setScoreMode(GetPrivateProfileIntW(L"Feature3",L"ScoreMode",0,state.config.c_str())==1);
    state.rage=state.scoreMode && GetPrivateProfileIntW(L"Feature3",L"Rage",0,state.config.c_str())==1;
    state.oneCC=GetPrivateProfileIntW(L"Feature3",L"OneCC",0,state.config.c_str())==1;
    state.humanizer=GetPrivateProfileIntW(L"Feature3",L"Humanizer",0,state.config.c_str())==1;
    for(int i=0;i<4;++i) {
        auto section=L"Feature"+std::to_wstring(i); auto& b=state.bindings[i];
        int key=int(GetPrivateProfileIntW(section.c_str(),L"Key",b.key,state.config.c_str()));
        if(key>=0 && key<=255 && key!=VK_INSERT && key!=VK_F9) b.key=key;
        b.hold=GetPrivateProfileIntW(section.c_str(),L"Hold",0,state.config.c_str())==1;
        b.enabled=false; b.active=false; b.blocked=false;
    }
}
inline void load() {
    wchar_t path[32768]{};
    if(!GetEnvironmentVariableW(L"LOCALAPPDATA",path,32768)) throw std::runtime_error("LOCALAPPDATA unavailable");
    state.config=std::filesystem::path(path)/L"TouhouAssist"/L"settings.ini";
    std::filesystem::create_directories(state.config.parent_path());
    readPreferences();
}
inline bool foreground() { DWORD pid=0; GetWindowThreadProcessId(GetForegroundWindow(),&pid); return pid==GetCurrentProcessId(); }
inline void event(int key,bool pressed) {
    if(key<=0 || key>=256) return;
    std::lock_guard lock(state.mutex);
    bool rising=pressed && !state.physical[key]; state.physical[key]=pressed;
    if(!foreground()) return;
    if(rising && key==VK_F9) { stopAll(); return; }
    if(rising && key==VK_INSERT) { state.menu=!state.menu.load(); state.capture=-1; return; }
    if(state.menu) {
        if(state.capture>=0 && rising) {
            if(key!=VK_ESCAPE) {
                auto& b=state.bindings[state.capture];
                b.bind(key==VK_BACK || key==VK_DELETE ? 0:key,true); save();
            }
            state.capture=-1;
        }
        return;
    }
    if(state.cue) return;
    if(rising) for(auto& b:state.bindings) {
        bool match=b.key==key || (b.key==VK_SHIFT && (key==VK_LSHIFT || key==VK_RSHIFT));
        if(match) b.press(true);
    }
}
inline std::array<bool,4> tick(bool foreground) {
    std::lock_guard lock(state.mutex); std::array<bool,4> result{};
    if(state.cue) return result;
    for(int i=0;i<4;++i) { auto& b=state.bindings[i]; b.tick(foreground && state.held(b.key),true); result[i]=b.active; b.active=b.active && foreground && !state.menu; }
    return result;
}
inline void status(const std::string& value,bool ready=false) { std::lock_guard lock(state.mutex); state.status=value; state.ready=ready; }
}




