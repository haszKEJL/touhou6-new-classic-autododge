#pragma once
#include "build_guard.hpp"
#include "autoplay.hpp"
#include "assist34.hpp"
#include <iostream>
// Shared verifier and read-only snapshots. Input handling stays in the assistant.
struct Handle {
    HANDLE value = nullptr;
    explicit Handle(HANDLE h) : value(h) {}
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};

inline std::string hashFile(const std::filesystem::path& path) {
    return build_guard::sha256File(path);
}

inline DWORD findGame() {
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    PROCESSENTRY32W entry{}; entry.dwSize = sizeof(entry);
    DWORD result = 0;
    if (Process32FirstW(snapshot.value, &entry)) do {
        if (_wcsicmp(entry.szExeFile, L"th06nc.exe") == 0) {
            if (result) throw std::runtime_error("More than one th06nc process. Close the extra instance.");
            result = entry.th32ProcessID;
        }
    } while (Process32NextW(snapshot.value, &entry));
    return result;
}

struct Game {
    DWORD pid;
    Handle process;
    uintptr_t base = 0;
    size_t imageSize=0;
    std::filesystem::path imagePath;
    GameLayout layout{};
    std::string profileName;
    bool promptLayout=false;
    explicit Game(DWORD id) : pid(id), process(OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, id)) {
        if (!process.value) throw std::runtime_error("Cannot read game process. Use the same privilege level as the game.");
        Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid));
        MODULEENTRY32W module{}; module.dwSize = sizeof(module);
        if (Module32FirstW(snapshot.value, &module)) do {
            if (_wcsicmp(module.szModule, L"th06nc.exe") == 0) {
                base = reinterpret_cast<uintptr_t>(module.modBaseAddr); imageSize=module.modBaseSize; imagePath=module.szExePath; break;
            }
        } while (Module32NextW(snapshot.value, &module));
        if (!base || !imageSize) throw std::runtime_error("Game module not found.");
        const auto hash=hashFile(imagePath);
        promptLayout=hash=="aaaf4bb974a4e652cd5a7a573af6c28104d5d413d7594df9115358c053f23b55";
        if (hash == offsets::sha256) {
            layout=legacyLayout(); profileName="New Classic verified 1.03";
            const std::array<unsigned char, 10> expected{0xc7,0x83,0x30,0x77,0,0,0,0,0x40,0x43};
            std::array<unsigned char, 10> actual{}; read(0x6822e,actual.data(),actual.size());
            if(actual!=expected) throw std::runtime_error("Loaded player code differs from the verified profile.");
        } else {
            const auto executable=ExecutableCode::load(imagePath);
            IMAGE_DOS_HEADER dos{}; read(0,&dos,sizeof(dos));
            if(dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<64) throw std::runtime_error("Invalid loaded image.");
            IMAGE_NT_HEADERS64 nt{}; read(size_t(dos.e_lfanew),&nt,sizeof(nt));
            if(nt.Signature!=IMAGE_NT_SIGNATURE || nt.FileHeader.TimeDateStamp!=executable.timestamp ||
               nt.OptionalHeader.SizeOfImage!=executable.imageSize || imageSize!=executable.imageSize)
                throw std::runtime_error("Game was updated while running. Restart it before attaching.");
            layout=resolveLayout(executable);
            profileName="New Classic signature profile";
        }
        std::cout << "Matched " << profileName << ". Module: 0x" << std::hex << base << std::dec << '\n';
    }
    void read(uintptr_t rva, void* data, size_t size) const {
        if(rva>imageSize || size>imageSize-rva) throw std::runtime_error("Game read outside module bounds.");
        SIZE_T received = 0;
        if (!ReadProcessMemory(process.value, reinterpret_cast<const void*>(base+rva), data, size, &received) || received != size)
            throw std::runtime_error("Incomplete memory read; input stopped.");
    }
    template<class T> T read(uintptr_t rva) const { T v{}; read(rva,&v,sizeof(v)); return v; }
    void absolute(uintptr_t address,void* data,size_t size) const {
        SIZE_T got=0;
        if(!ReadProcessMemory(process.value,reinterpret_cast<void*>(address),data,size,&got) || got!=size)
            throw std::runtime_error("Incomplete absolute memory read.");
    }
    template<class T> T absolute(uintptr_t address) const { T v{}; absolute(address,&v,sizeof(v)); return v; }
    std::string nativeString(uintptr_t address) const {
        auto length=absolute<uint64_t>(address+0x10), capacity=absolute<uint64_t>(address+0x18);
        if(length>512 || capacity<length) return {};
        std::string value(size_t(length),'\0');
        if(length) absolute(capacity<=15 ? address:absolute<uintptr_t>(address),value.data(),value.size());
        return value;
    }
    std::string translate(const std::string& key) const {
        auto map=read<uintptr_t>(layout.translations);
        if(!map || key.empty()) return key;
        uint64_t hash=0xcbf29ce484222325ull;
        for(unsigned char c:key) { hash^=c; hash*=0x100000001b3ull; }
        auto mask=absolute<uint64_t>(map+0x30);
        if(mask>0x100000) return key;
        auto bucket=absolute<uintptr_t>(map+0x18)+(hash&mask)*16;
        auto head=absolute<uintptr_t>(map+8), first=absolute<uintptr_t>(bucket), node=absolute<uintptr_t>(bucket+8);
        for(int i=0;i<128 && node && node!=head;++i) {
            if(nativeString(node+0x10)==key) return nativeString(node+0x30);
            if(node==first) break;
            node=absolute<uintptr_t>(node+8);
        }
        return key;
    }
    bool foreground() const { DWORD active{}; GetWindowThreadProcessId(GetForegroundWindow(), &active); return active == pid; }
    bool live() const { return WaitForSingleObject(process.value,0) == WAIT_TIMEOUT; }
};

template<class T> T field(const unsigned char* data, size_t at) { T v; std::memcpy(&v,data+at,sizeof(v)); return v; }
inline bool finite(Vec v) { return std::isfinite(v.x) && std::isfinite(v.y); }
inline assist34::Prompt gamePrompt(const Game& game,bool retry,bool cont) {
    if(!game.promptLayout || (!retry && !cont) || game.layout.pause!=0x48f340 || game.read<int>(game.layout.scene)!=2) return {};
    auto flags=game.read<std::array<unsigned char,10>>(game.layout.pause);
    if(flags[0] || flags[4] || flags[5] || flags[9]) return {};
    const bool practice=game.read<unsigned char>(0x48f31a)!=0;
    bool spell=retry && practice && flags[6]==1 && !flags[1];
    bool resume=cont && !practice && !flags[8] && flags[1]==1 && !flags[6] && game.read<int>(game.layout.difficulty)<4 && game.read<unsigned char>(0x48f368)<3;
    if(!spell && !resume) return {};
    // Pause/result panels belong to the menu manager, distinct from the dialogue GUI.
    auto panel=game.base+0x47f5a0+(spell?0x6e20:0x6078);
    auto side=game.absolute<int>(panel+0xd9c);
    auto age=game.absolute<int>(panel+0xb4c);
    if(spell && game.absolute<unsigned char>(panel+0xda0)!=0) return {};
    if(game.read<int>(game.layout.scene)!=2 || flags!=game.read<std::array<unsigned char,10>>(game.layout.pause)) return {};
    return {spell?1:2,side,age,spell?game.absolute<int>(panel+0xb44):0};
}
inline State sampleFrame(const Game& game, bool focus) {
    State state;
    state.simulationFrame=game.read<uint32_t>(game.layout.simulationFrame);
    state.scene = game.layout.scene ? game.read<int>(game.layout.scene):2;
    if(state.scene==10) {state.dialogue=false;return state;}
    std::array<unsigned char, 0x170> p{};
    const uintptr_t player=game.base+game.layout.player;
    game.absolute(player+game.layout.playerXY,p.data(),p.size());
    state.player = field<Vec>(p.data(),0);
    state.radius = field<float>(p.data(), game.layout.playerRadius-game.layout.playerXY);
    state.speed = field<float>(p.data(), (focus ? game.layout.focusSpeed : game.layout.speed)-game.layout.playerXY);
    state.playerState = p[game.layout.playerState-game.layout.playerXY];
    state.fast=field<float>(p.data(),game.layout.speed-game.layout.playerXY);
    state.slow=field<float>(p.data(),game.layout.focusSpeed-game.layout.playerXY);
    state.grace=game.layout.bombGrace ? game.absolute<int>(player+game.layout.bombGrace):0;
    state.power=game.layout.power ? game.read<uint16_t>(game.layout.power):0;
    if(game.layout.difficulty) {
        int level=game.read<int>(game.layout.difficulty);
        if(level>=0 && level<=4) state.difficulty=level;
    }
    state.bombs=game.read<uint8_t>(game.layout.bombs);
    state.bombActive=game.layout.bombActive ? game.absolute<uint8_t>(player+game.layout.bombActive)!=0:false;
    auto gui=game.layout.gui ? game.read<uintptr_t>(game.layout.gui):0;
    state.dialogue=false;
    if(gui && game.layout.dialogue) {
        int dialogue=0; SIZE_T received=0;
        if(!ReadProcessMemory(game.process.value,reinterpret_cast<void*>(gui+game.layout.dialogue),&dialogue,sizeof(dialogue),&received) || received!=sizeof(dialogue))
            throw std::runtime_error("Invalid dialogue snapshot.");
        state.dialogue=dialogue>=0;
    }
    state.spellState=game.layout.spellState ? game.read<int>(game.layout.spellState):0;
    int spell=game.layout.spellId ? game.read<int>(game.layout.spellId):-1;
    if(state.spellState>0 && spell>=0 && spell<int(game.layout.spellRecordCount)) state.spell=spell;
    if(state.spell>=0) {
        std::array<char,129> key{};
        game.read(game.layout.spellRecords+state.spell*game.layout.spellRecordStride+game.layout.spellRecordName,key.data(),128);
        std::string value=key.data();
        if(value.starts_with("ST_ECLDATA")) state.spellKey=value;
    }
    std::array<unsigned char,10> flags{};
    if(game.layout.pause) game.read(game.layout.pause,flags.data(),flags.size());
    const bool validPlayerState=state.playerState==0 || state.playerState==3;
    state.active = state.scene == 2 && !flags[0] && !flags[1] && !flags[6] && !flags[9] &&
        validPlayerState && finite(state.player) &&
        state.player.x >= 0 && state.player.x <= 384 && state.player.y >= 0 && state.player.y <= 448 &&
        std::isfinite(state.speed) && state.speed > 0 && state.speed <= 10 &&
        std::isfinite(state.radius) && state.radius > 0 && state.radius <= 10 &&
        std::isfinite(state.fast) && state.fast>0 && state.fast<=10 &&
        std::isfinite(state.slow) && state.slow>0 && state.slow<=state.fast && state.power<=128 && state.bombs<=8;
    // Reuse the large pool buffer across polling ticks.
    thread_local std::vector<unsigned char> data;
    data.resize(game.layout.bulletStride*game.layout.bulletCount);
    game.read(game.layout.bullets,data.data(),data.size());
    for (size_t i=0; i<game.layout.bulletCount; ++i) {
        const auto* b = data.data()+i*game.layout.bulletStride;
        auto status = field<uint16_t>(b,game.layout.bulletState);
        if (status == 0 || status == 5) continue;
        if (status > 5) throw std::runtime_error("Invalid bullet state; profile or snapshot invalid.");
        Vec pos = field<Vec>(b,game.layout.bulletXY), v = field<Vec>(b,game.layout.bulletVelocity);
        Vec size = field<Vec>(b,game.layout.bulletSize);
        if (!finite(pos) || !finite(v) || !finite(size) || size.x <= 0 || size.y <= 0 ||
            size.x > 128 || size.y > 128 || std::abs(v.x)>100 || std::abs(v.y)>100)
            throw std::runtime_error("Invalid bullet values; input stopped.");
        auto age=field<uint32_t>(b,game.layout.bulletAge);
        Bullet bullet{pos,v,std::min(size.x,size.y)*.5f,age<=1000000 ? int(age):-1,status};
        if(game.layout.bulletPhysics) {
            uint16_t exFlags=field<uint16_t>(b,game.layout.bulletExFlags)&0x0df1u;
            float bSpeed=field<float>(b,game.layout.bulletSpeed);
            float curSpeed=field<float>(b,game.layout.bulletCurSpeed);
            float angle=field<float>(b,game.layout.bulletAngle);
            float angVel=field<float>(b,game.layout.bulletAngVel);
            float speedAcc=field<float>(b,game.layout.bulletSpeedAcc);
            Vec accel=field<Vec>(b,game.layout.bulletAccel);
            float exAngle=field<float>(b,game.layout.bulletExAngle);
            int exDuration=field<int>(b,game.layout.bulletExDuration);
            int exInterval=field<int>(b,game.layout.bulletExInterval);
            int exCounter=field<int>(b,game.layout.bulletExCounter);
            int exLimit=field<int>(b,game.layout.bulletExLimit);
            if(std::isfinite(bSpeed) && std::isfinite(curSpeed) && std::isfinite(angle) && std::isfinite(angVel) &&
               std::isfinite(speedAcc) && finite(accel) && std::isfinite(exAngle) &&
               std::abs(bSpeed)<=100 && std::abs(curSpeed)<=100 && std::abs(accel.x)<=20 && std::abs(accel.y)<=20) {
                if((exFlags&0x0030u) && (exDuration<0 || exDuration>100000)) exFlags&=~uint16_t(0x0030u);
                if((exFlags&0x01c0u) && (exInterval<=0 || exInterval>100000 || exCounter<0 || exCounter>10000 || exLimit<0 || exLimit>10000)) exFlags&=~uint16_t(0x01c0u);
                if((exFlags&0x0c00u) && (exCounter<0 || exCounter>10000 || exLimit<0 || exLimit>10000)) exFlags&=~uint16_t(0x0c00u);
                bullet.exFlags=exFlags;
                bullet.speed=bSpeed;
                bullet.curSpeed=curSpeed;
                bullet.angle=angle;
                bullet.angVel=angVel;
                bullet.speedAcc=speedAcc;
                bullet.accel=accel;
                bullet.exAngle=exAngle;
                bullet.exDuration=std::clamp(exDuration,0,100000);
                bullet.exInterval=std::clamp(exInterval,0,100000);
                bullet.exCounter=std::clamp(exCounter,0,10000);
                bullet.exLimit=std::clamp(exLimit,0,10000);
            }
        }
        state.bullets.push_back(bullet);
    }
    data.resize(game.layout.laserStride*game.layout.laserCount);
    game.read(game.layout.lasers,data.data(),data.size());
    for(size_t i=0;i<game.layout.laserCount;++i) {
        const auto* raw=data.data()+i*game.layout.laserStride;
        if(!raw[game.layout.laserInUse]) continue;
        Laser laser;
        laser.slot=unsigned(i);
        laser.origin=field<Vec>(raw,game.layout.laserOrigin);
        laser.angle=field<float>(raw,game.layout.laserAngle);
        laser.start=field<float>(raw,game.layout.laserStart);
        laser.end=field<float>(raw,game.layout.laserEnd);
        laser.maxLength=field<float>(raw,game.layout.laserLength);
        laser.speed=field<float>(raw,game.layout.laserSpeed);
        laser.width=field<float>(raw,game.layout.laserWidth);
        laser.phase=raw[game.layout.laserPhase];
        laser.timer=field<int>(raw,game.layout.laserTimer);
        laser.startTime=field<int>(raw,game.layout.laserStartTime);
        laser.duration=field<int>(raw,game.layout.laserDuration);
        if(!finite(laser.origin) || !std::isfinite(laser.angle) || !std::isfinite(laser.start) ||
           !std::isfinite(laser.end) || !std::isfinite(laser.maxLength) || !std::isfinite(laser.speed) ||
           !std::isfinite(laser.width) || laser.width<0 || laser.width>1024 || std::abs(laser.speed)>100 ||
           std::abs(laser.start)>100000 || std::abs(laser.end)>100000 || laser.maxLength<0 || laser.maxLength>100000 ||
           laser.phase>2 || laser.timer<0 || laser.timer>10000000 || laser.startTime<0 || laser.startTime>10000000 ||
           laser.duration<0 || laser.duration>10000000) throw std::runtime_error("Invalid laser snapshot; input stopped.");
        state.lasers.push_back(laser);
    }
    data.resize(game.layout.itemStride*game.layout.itemCount);
    game.read(game.layout.items,data.data(),data.size());
    for(size_t i=0;i<game.layout.itemCount;++i) {
        const auto* item=data.data()+i*game.layout.itemStride;
        if(!item[game.layout.itemActive]) continue;
        Vec pos=field<Vec>(item,game.layout.itemXY), v=field<Vec>(item,game.layout.itemVelocity);
        int type=item[game.layout.itemType];
        if(!finite(pos) || !finite(v) || type>6) throw std::runtime_error("Invalid item snapshot.");
        state.items.push_back({pos,v,type,item[0x0c]==1});
    }
    data.resize(game.layout.enemyStride*game.layout.enemyCount);
    game.read(game.layout.enemies,data.data(),data.size());
    for(size_t i=0;i<game.layout.enemyCount;++i) {
        const auto* enemy=data.data()+i*game.layout.enemyStride;
        if(!(enemy[game.layout.enemyFlags]&0x80)) continue;
        unsigned flags=enemy[game.layout.enemyFlags+1];
        unsigned flags2=enemy[game.layout.enemyFlags+2];
        Vec pos=field<Vec>(enemy,game.layout.enemyXY), v=field<Vec>(enemy,game.layout.enemyVelocity);
        Vec size=field<Vec>(enemy,game.layout.enemySize);
        int life=field<int>(enemy,game.layout.enemyLife);
        if(!finite(pos) || !finite(v) || !finite(size)) throw std::runtime_error("Invalid enemy snapshot.");
        if(!(flags&9) || life<=0) continue;
        int itemDrop=game.layout.enemyDropKnown ? int(static_cast<int8_t>(enemy[game.layout.enemyDrop])):-1;
        if(game.layout.enemyInteractiveChecked && (!(flags&4) || (flags2&8))) {
            if((flags&8) && (!state.arrivingBoss || life>state.arrivingBoss->life))
                state.arrivingBoss=Enemy{pos,v,size,life,true,false,false,itemDrop};
            continue;
        }
        state.enemies.push_back({pos,v,size,life,bool(flags&8),bool((flags&1)&&(flags&16)),bool((flags&1)&&(flags&2)),itemDrop});
    }
    // Refuse a sample if a pause/menu transition occurred during the block read.
    std::array<unsigned char,10> after{};
    if(game.layout.pause) game.read(game.layout.pause,after.data(),after.size());
    state.active = state.active && after == flags && game.read<int>(game.layout.scene) == state.scene;
    return state;
}

// Do not label old bullet coordinates with the next frame number. That
// used to keep an outdated action in the cache for the entire next tick.
inline State sample(const Game& game,bool focus) {
    for(int attempt=0;;++attempt) {
        State state=sampleFrame(game,focus);
        if(!state.active) return state;
        Vec check=game.read<Vec>(game.layout.player+game.layout.playerXY);
        if(check.x==state.player.x && check.y==state.player.y &&
           game.read<uint32_t>(game.layout.simulationFrame)==state.simulationFrame) return state;
        if(attempt==2) { state.active=false; return state; }
    }
}
