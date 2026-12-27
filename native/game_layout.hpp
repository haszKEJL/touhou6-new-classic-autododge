#pragma once
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>
#include "offsets.hpp"
// A layout is accepted only when its executable signatures resolve uniquely.
// The original Steam build still uses the verified fixed profile; newer builds
// use the code references below and fail closed if their structure changes.
struct GameLayout {
    uintptr_t spellState{},spellId{},spellRecords{},power{},bombs{},gui{},translations{};
    uintptr_t difficulty{}; // Optional, only the verified scoring switch can supply this.
    size_t spellRecordStride{},spellRecordName{},spellRecordCount{};
    size_t bombActive{},bombGrace{},dialogue{};
    uintptr_t player{}; size_t playerXY{},playerRadius{},speed{},focusSpeed{},playerState{};
    uintptr_t bullets{}; size_t bulletStride{},bulletCount{},bulletXY{},bulletVelocity{},bulletState{},bulletSize{},bulletAge{};
    bool bulletPhysics=false;
    size_t bulletSpeed=0x00,bulletExInterval=0x04,bulletExFlags=0x14,bulletAngVel=0x18,bulletExCounter=0x1c,bulletExLimit=0x20,bulletCurSpeed=0x24,bulletAngle=0x40,bulletExDuration=0x48,bulletSpeedAcc=0x600,bulletAccel=0x608,bulletExAngle=0x614;
    uintptr_t lasers{},simulationFrame{}; size_t laserStride{},laserCount{},laserWidth{},laserTimer{},laserStart{},laserEnd{},laserAngle{},laserDuration{},laserSpeed{},laserStartTime{},laserInUse{},laserOrigin{},laserLength{},laserPhase{};
    uintptr_t scene{},pause{},retry{},menu{},timeStop{};
    uintptr_t items{}; size_t itemStride{},itemCount{},itemActive{},itemXY{},itemVelocity{},itemType{};
    uintptr_t enemies{}; size_t enemyStride{},enemyCount{},enemyXY{},enemyFlags{},enemyLife{},enemySize{},enemyVelocity{},enemyDrop=0x10a8;
    bool enemyInteractiveChecked=false,enemyDropKnown=false;
    bool signatureResolved=false;
};

GameLayout legacyLayout() {
    GameLayout l;
    l.spellState=offsets::spellState; l.spellId=offsets::spellId; l.spellRecords=offsets::spellRecords;
    l.spellRecordStride=offsets::spellRecordStride; l.spellRecordName=offsets::spellRecordName; l.spellRecordCount=offsets::spellRecordCount;
    l.power=offsets::power; l.bombs=offsets::bombs; l.gui=offsets::gui; l.bombActive=offsets::bombActive; l.bombGrace=offsets::bombGrace; l.dialogue=offsets::dialogue;
    l.translations=0xa6ec28;
    l.player=offsets::player; l.playerXY=offsets::playerXY; l.playerRadius=offsets::playerRadius; l.speed=offsets::speed; l.focusSpeed=offsets::focusSpeed; l.playerState=offsets::playerState;
    l.bullets=offsets::bullets; l.bulletStride=offsets::bulletStride; l.bulletCount=offsets::bulletCount; l.bulletXY=offsets::bulletXY; l.bulletVelocity=offsets::bulletVelocity; l.bulletState=offsets::bulletState; l.bulletSize=offsets::bulletSize; l.bulletAge=offsets::bulletAge;
    l.lasers=offsets::lasers; l.simulationFrame=offsets::simulationFrame; l.laserStride=offsets::laserStride; l.laserCount=offsets::laserCount; l.laserWidth=offsets::laserWidth; l.laserTimer=offsets::laserTimer; l.laserStart=offsets::laserStart; l.laserEnd=offsets::laserEnd; l.laserAngle=offsets::laserAngle; l.laserDuration=offsets::laserDuration; l.laserSpeed=offsets::laserSpeed; l.laserStartTime=offsets::laserStartTime; l.laserInUse=offsets::laserInUse; l.laserOrigin=offsets::laserOrigin; l.laserLength=offsets::laserLength; l.laserPhase=offsets::laserPhase;
    l.scene=offsets::scene; l.pause=offsets::pause; l.retry=offsets::retry; l.menu=offsets::menu; l.timeStop=offsets::timeStop;
    l.items=offsets::items; l.itemStride=offsets::itemStride; l.itemCount=offsets::itemCount; l.itemActive=offsets::itemActive; l.itemXY=offsets::itemXY; l.itemVelocity=offsets::itemVelocity; l.itemType=offsets::itemType;
    l.enemies=offsets::enemies; l.enemyStride=offsets::enemyStride; l.enemyCount=offsets::enemyCount; l.enemyXY=offsets::enemyXY; l.enemyFlags=offsets::enemyFlags; l.enemyLife=offsets::enemyLife; l.enemySize=offsets::enemySize; l.enemyVelocity=offsets::enemyVelocity;
    return l;
}

// Resolve code references, never search mutable game data for plausible floats.
// A changed object layout must match the structural checks below before use.
struct ExecutableCode {
    struct Range { uintptr_t begin; size_t size; };
    std::vector<unsigned char> bytes;
    std::vector<Range> writable;
    uintptr_t rva=0;
    size_t imageSize=0;
    uint32_t timestamp=0;

    static ExecutableCode load(const std::filesystem::path& path) {
        std::ifstream stream(path,std::ios::binary|std::ios::ate);
        if(!stream) throw std::runtime_error("Cannot read game executable.");
        const auto length=stream.tellg();
        if(length<64 || length>256*1024*1024) throw std::runtime_error("Invalid executable size.");
        std::vector<unsigned char> file(static_cast<size_t>(length));
        stream.seekg(0); stream.read(reinterpret_cast<char*>(file.data()),length);
        if(!stream) throw std::runtime_error("Incomplete executable read.");
        auto get=[&]<class T>(size_t offset) {
            if(offset>file.size() || sizeof(T)>file.size()-offset) throw std::runtime_error("Truncated PE header.");
            T value{}; std::memcpy(&value,file.data()+offset,sizeof(value)); return value;
        };
        const auto dos=get.template operator()<IMAGE_DOS_HEADER>(0);
        if(dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<64) throw std::runtime_error("Invalid DOS header.");
        const auto nt=get.template operator()<IMAGE_NT_HEADERS64>(size_t(dos.e_lfanew));
        if(nt.Signature!=IMAGE_NT_SIGNATURE || nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64 ||
           nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC || nt.FileHeader.NumberOfSections==0 ||
           nt.FileHeader.NumberOfSections>96 || nt.FileHeader.SizeOfOptionalHeader<sizeof(IMAGE_OPTIONAL_HEADER64) ||
           nt.OptionalHeader.SizeOfImage<0x1000 || nt.OptionalHeader.SizeOfImage>512*1024*1024)
            throw std::runtime_error("Unsupported PE image; expected Windows x64.");
        ExecutableCode result; result.imageSize=nt.OptionalHeader.SizeOfImage; result.timestamp=nt.FileHeader.TimeDateStamp;
        const size_t sectionTable=size_t(dos.e_lfanew)+offsetof(IMAGE_NT_HEADERS64,OptionalHeader)+nt.FileHeader.SizeOfOptionalHeader;
        for(unsigned i=0;i<nt.FileHeader.NumberOfSections;++i) {
            const auto section=get.template operator()<IMAGE_SECTION_HEADER>(sectionTable+i*sizeof(IMAGE_SECTION_HEADER));
            const size_t span=std::max(section.Misc.VirtualSize,section.SizeOfRawData);
            if(section.VirtualAddress>result.imageSize || span>result.imageSize-section.VirtualAddress ||
               section.PointerToRawData>file.size() || section.SizeOfRawData>file.size()-section.PointerToRawData)
                throw std::runtime_error("Invalid PE section range.");
            if(section.Characteristics&IMAGE_SCN_MEM_WRITE) result.writable.push_back({section.VirtualAddress,span});
            if(std::memcmp(section.Name,".text\0",6)==0 && (section.Characteristics&IMAGE_SCN_MEM_EXECUTE)) {
                if(!result.bytes.empty()) throw std::runtime_error("Duplicate executable section.");
                result.rva=section.VirtualAddress;
                const size_t count=std::min(section.Misc.VirtualSize,section.SizeOfRawData);
                result.bytes.assign(file.begin()+section.PointerToRawData,file.begin()+section.PointerToRawData+count);
            }
        }
        if(result.bytes.size()<0x10000 || result.writable.empty()) throw std::runtime_error("Required PE sections missing.");
        return result;
    }
    template<class T> T value(size_t offset) const {
        if(offset>bytes.size() || sizeof(T)>bytes.size()-offset) throw std::runtime_error("Code operand outside executable section.");
        T result{}; std::memcpy(&result,bytes.data()+offset,sizeof(result)); return result;
    }
    static std::vector<int> pattern(const char* text) {
        std::istringstream input(text); std::string token; std::vector<int> result;
        while(input>>token) {
            if(token=="??") result.push_back(-1);
            else {
                size_t used=0; const int v=std::stoi(token,&used,16);
                if(token.size()!=2 || used!=2 || v<0 || v>255) throw std::runtime_error("Invalid signature token.");
                result.push_back(v);
            }
        }
        if(result.empty() || std::all_of(result.begin(),result.end(),[](int v){return v<0;}))
            throw std::runtime_error("Empty signature.");
        return result;
    }
    static std::vector<size_t> findAll(const std::vector<unsigned char>& bytes,const std::vector<int>& p,size_t begin,size_t end) {
        std::vector<size_t> hits;
        const size_t limit=std::min(end,bytes.size());
        if(begin<limit && p.size()<=limit-begin) for(size_t at=begin;at<=limit-p.size();++at) {
            bool same=true;
            for(size_t j=0;j<p.size();++j) if(p[j]>=0 && bytes[at+j]!=p[j]) {same=false;break;}
            if(same) hits.push_back(at);
        }
        return hits;
    }
    struct VariantMatch { size_t offset; size_t variant; };
    size_t findIn(const char* text,const char* name,size_t begin,size_t end,bool unique=true) const {
        const auto hits=findAll(bytes,pattern(text),begin,end);
        if(unique ? hits.size()!=1 : hits.empty())
            throw std::runtime_error(std::string("Unsupported game layout: ")+name+" (matches="+std::to_string(hits.size())+"). Input disabled.");
        return hits.front();
    }
    size_t find(const char* text,const char* name,bool unique=true) const {
        return findIn(text,name,0,bytes.size(),unique);
    }
    template<size_t N> VariantMatch findVariant(const char* name,const char* const (&patterns)[N],size_t begin,size_t end,bool unique=true) const {
        size_t total=0; VariantMatch match{};
        for(size_t i=0;i<N;++i) {
            const auto hits=findAll(bytes,pattern(patterns[i]),begin,end);
            if(!hits.empty()) {
                if(!unique) return {hits.front(),i};
                if(hits.size()!=1) throw std::runtime_error(std::string("Unsupported game layout: ")+name+" (matches="+std::to_string(hits.size())+"). Input disabled.");
                match={hits.front(),i}; ++total;
            }
        }
        if(total!=1) throw std::runtime_error(std::string("Unsupported game layout: ")+name+" (matches="+std::to_string(total)+"). Input disabled.");
        return match;
    }
    uintptr_t data(uintptr_t address,size_t length=1) const {
        for(const auto& section:writable) if(address>=section.begin && address-section.begin<=section.size &&
            length<=section.size-(address-section.begin)) return address;
        throw std::runtime_error("Resolved field is outside writable game data.");
    }
    uintptr_t rip(size_t at,size_t displacement,size_t instructionSize,size_t length=1) const {
        const int64_t result=int64_t(rva)+int64_t(at)+int64_t(instructionSize)+value<int32_t>(at+displacement);
        if(result<0) throw std::runtime_error("Invalid relative data address.");
        return data(uintptr_t(result),length);
    }
};

struct CodeRange { size_t begin=0,end=0; bool scoped=false; };

inline CodeRange resolveSimRange(const ExecutableCode& code) {
    const auto dispatch=ExecutableCode::findAll(code.bytes,
        ExecutableCode::pattern("48 8B 40 10 4C 8B 40 18 48 8D 05 ?? ?? ?? ?? 33 D2 B1 01 4C 3B C0 75 07 E8 ?? ?? ?? ??"),
        0,code.bytes.size());
    if(dispatch.empty()) return {0,code.bytes.size(),false};
    if(dispatch.size()!=1)
        throw std::runtime_error("Unsupported game layout: sim_current dispatch (matches="+std::to_string(dispatch.size())+"). Input disabled.");
    const size_t at=dispatch.front();
    const int64_t thunk=int64_t(code.rva)+int64_t(at)+15+code.value<int32_t>(at+11);
    const int64_t target=int64_t(code.rva)+int64_t(at)+29+code.value<int32_t>(at+25);
    if(thunk<int64_t(code.rva) || size_t(thunk-code.rva)+5>code.bytes.size())
        throw std::runtime_error("Unsupported game layout: invalid sim_current thunk.");
    const size_t thunkOff=size_t(thunk-code.rva);
    if(code.bytes[thunkOff]!=0xE9 || thunk+5+code.value<int32_t>(thunkOff+1)!=target)
        throw std::runtime_error("Unsupported game layout: sim_current dispatch target mismatch.");
    const auto ctors=ExecutableCode::findAll(code.bytes,
        ExecutableCode::pattern("48 89 5C 24 10 48 89 74 24 18 57 48 83 EC 30 48 83 3D ?? ?? ?? ?? 00 0F 85 ?? ?? ?? ?? B9 F8 66 03 00"),
        0,code.bytes.size());
    size_t begin=0,end=code.bytes.size(); bool foundBegin=false;
    for(size_t c:ctors) {
        if(c<thunkOff && (!foundBegin || c>begin)) { begin=c; foundBegin=true; }
        if(c>thunkOff && c<end) end=c;
    }
    if(!foundBegin || target<int64_t(code.rva+begin) || target>=int64_t(code.rva+end))
        throw std::runtime_error("Unsupported game layout: cannot bound sim_current module.");
    return {begin,end,true};
}

// In the point-item handler, cases 0/1 share a payout, 2 is Hard and
// 3 jumps to the 200000 / (184560 - 270*y) branch. Older builds can
// still use standard Score priority if this particular switch changes.
inline constexpr const char* difficultyPattern=
    "8B 0D ?? ?? ?? ?? 85 C9 0F 84 ?? ?? ?? ?? 83 E9 01 0F 84 ?? ?? ?? ?? 83 E9 01 74 ?? 83 E9 01 74 37 83 F9 01";
inline constexpr const char* lunaticPayoutPattern=
    "F3 0F 2C 46 14 3B C2 7D 0B 41 BF 40 0D 03 00 45 3B FF EB ?? 69 C0 0E 01 00 00 41 BF F0 D0 02 00 44 2B F8";
inline uintptr_t resolveDifficulty(const ExecutableCode& code,CodeRange sim) {
    const auto loads=ExecutableCode::findAll(code.bytes,ExecutableCode::pattern(difficultyPattern),sim.begin,sim.end);
    if(loads.size()!=1) return 0;
    const auto at=loads.front();
    const auto branch=at+33+0x37;
    const auto payout=ExecutableCode::pattern(lunaticPayoutPattern);
    if(ExecutableCode::findAll(code.bytes,payout,branch,std::min(sim.end,branch+payout.size())).empty()) return 0;
    return code.rip(at,2,6,4);
}

inline constexpr const char* spellRecordPatterns[]={
    "48 8D 0C 40 48 C1 E1 07 48 8D B6 ?? ?? ?? ?? 48 03 F1 48 8D 4E 18",
    "48 8D 0C 40 48 C1 E1 07 48 8D 99 ?? ?? ?? ?? 49 03 DC 48 8D 4B 18"
};

inline GameLayout resolveLayout(const ExecutableCode& code) {
    auto l=legacyLayout();
    const auto sim=resolveSimRange(code);
    const auto player=code.findIn("48 8D 1D ?? ?? ?? ?? 33 D2 48 8B CB 41 B8 54 78 00 00","player object",sim.begin,sim.end);
    l.player=code.rip(player,3,7,0xa2b8);
    code.findIn("C7 83 30 77 00 00 00 00 40 43 C7 83 34 77 00 00 00 00 C0 43","player position layout",sim.begin,sim.end);
    code.findIn("48 C7 83 4C 77 00 00 00 00 A0 3F","player hitbox layout",sim.begin,sim.end);
    code.findIn("F3 0F 10 8B 60 78 00 00 F3 0F 10 93 64 78 00 00","player speed layout",sim.begin,sim.end);
    const auto bullet=code.findIn("48 8D 1D ?? ?? ?? ?? 33 D2 48 8B CB 41 B8 10 50 0F 00","bullet manager",sim.begin,sim.end);
    const auto manager=code.rip(bullet,3,7,0xf5010);
    l.bullets=manager+8; l.simulationFrame=manager+4;
    code.findIn("48 81 C3 20 06 00 00 48 81 C5 20 06 00 00 48 81 C6 20 06 00 00 41 B8 EF FF 00 00 41 B9 DF FF 00 00 41 81 FE 80 02 00 00","bullet stride and count",sim.begin,sim.end);
    const char* const laserPatterns[]={
        "48 8D 1D ?? ?? ?? ?? 80 BB 74 02 00 00 00 74 1C FF C0 48 81 C3 98 02 00 00 83 F8 40 7C",
        "48 8D 3D ?? ?? ?? ?? 80 BF 74 02 00 00 00 74 1C FF C0 48 81 C7 98 02 00 00 83 F8 40 7C"
    };
    const auto laser=code.findVariant("laser pool",laserPatterns,sim.begin,sim.end);
    l.lasers=code.rip(laser.offset,3,7,l.laserStride*l.laserCount);
    const char* const itemPatterns[]={
        "48 8D 0D ?? ?? ?? ?? 0F 29 70 B8 44 0F B6 E2 0F 29 78 A8 48 8D 15 ?? ?? ?? ??",
        "48 8D 0D ?? ?? ?? ?? 0F 29 78 A8 44 0F B6 FA 44 0F 29 40 98 48 8D 15 ?? ?? ?? ??"
    };
    const auto items=code.findVariant("item pool",itemPatterns,sim.begin,sim.end);
    l.items=code.rip(items.offset,3,7,l.itemStride*l.itemCount);
    if(code.rip(items.offset+(items.variant==0 ? 19:20),3,7)!=l.items) throw std::runtime_error("Item pool references disagree.");
    if(items.variant==1) code.findIn("48 69 D8 60 01 00 00 41 8B C4 48 03 DA 90 FF C7 89 3D ?? ?? ?? ?? 44 38 23 74 29 81 FF 00 04 00 00","item stride and count",sim.begin,sim.end);
    const char* const enemyPatterns[]={
        "48 8D 3D ?? ?? ?? ?? BB 01 01 00 00 48 8B CF E8 ?? ?? ?? ?? 48 81 C7 B0 10 00 00 48 83 EB 01 75",
        "48 8D 1D ?? ?? ?? ?? 0F 29 7C 24 30 45 33 FF 44 0F 29 44 24 20 41 8B E9 45 0F 57 C0 4C 63 F1 0F 28 FA 0F 28 F1 41 8B C7 0F 1F 44 00 00 44 38 BB BC 00 00 00 7D 15 FF C0 48 81 C3 B0 10 00 00 3D 00 01 00 00 7C"
    };
    const auto enemies=code.findVariant("enemy pool",enemyPatterns,sim.begin,sim.end);
    l.enemies=code.rip(enemies.offset,3,7,l.enemyStride*l.enemyCount);
    code.findIn("48 81 C3 B0 10 00 00 3D 00 01 00 00 7C","enemy pool count",sim.begin,sim.end,false);

    const auto power=code.findIn("0F B7 05 ?? ?? ?? ?? 66 83 F8 10 77 04 8B C6 EB 08 B9 F0 FF 00 00 66 03 C1","power field",sim.begin,sim.end);
    l.power=code.rip(power,3,7,2);
    l.difficulty=resolveDifficulty(code,sim);
    const auto bomb=code.findIn("48 8B 05 ?? ?? ?? ?? 39 B0 B0 36 00 00 0F 8D ?? ?? ?? ?? 39 B1 3C 77 00 00 0F 84 ?? ?? ?? ?? 0F B6 0D ?? ?? ?? ?? 84 C9","bomb and dialogue fields",sim.begin,sim.end);
    l.gui=code.rip(bomb,3,7,8); l.bombs=code.rip(bomb+31,3,7);
    code.findIn("40 38 B1 C8 9E 00 00 74 ?? 48 8B 81 D0 9E 00 00 FF D0","active bomb field",sim.begin,sim.end);
    const char* const playerStatePatterns[]={
        "80 BF 98 78 00 00 02 75",
        "0F B6 8F 98 78 00 00 80 F9 02 74"
    };
    code.findVariant("player state field",playerStatePatterns,sim.begin,sim.end,false);

    const auto legacyFlags=ExecutableCode::findAll(code.bytes,
        ExecutableCode::pattern("83 3D ?? ?? ?? ?? 02 0F 28 D8 75 ?? 80 3D ?? ?? ?? ?? 00 75 ?? 80 3D ?? ?? ?? ?? 00 75 ?? 80 3D ?? ?? ?? ?? 00 75"),
        sim.begin,sim.end);
    if(legacyFlags.size()==1) {
        const auto flags=legacyFlags.front();
        l.scene=code.rip(flags,2,7,4); l.pause=code.rip(flags+12,2,7,10);
        l.retry=code.rip(flags+21,2,7); l.menu=code.rip(flags+30,2,7);
    } else if(legacyFlags.empty()) {
        const auto scene=code.findIn("83 3D ?? ?? ?? ?? 02 0F 85 ?? ?? ?? ?? 45 32 FF 48 8D 6B 51 40 38 7B 51","scene flag",sim.begin,sim.end);
        l.scene=code.rip(scene,2,7,4);
        const auto flags=code.findIn("0F B6 05 ?? ?? ?? ?? 89 45 AF 33 C0 38 05 ?? ?? ?? ?? 0F 95 C0 89 45 B3 33 C0 38 05 ?? ?? ?? ?? 0F 95 C0 89 45 B7 33 C0 38 05 ?? ?? ?? ?? 0F 95 C0 89 45 BB","pause flags",sim.begin,sim.end);
        l.pause=code.rip(flags,3,7,10);
        l.retry=code.rip(flags+12,2,6); l.menu=code.rip(flags+40,2,6);
    } else {
        throw std::runtime_error("Unsupported game layout: scene and pause flags (matches="+std::to_string(legacyFlags.size())+"). Input disabled.");
    }
    const auto stopped=code.findIn("80 3D ?? ?? ?? ?? 00 48 8D 59 08 4C 8B F9 0F 85","simulation stop flag",sim.begin,sim.end);
    l.timeStop=code.rip(stopped,2,7);
    if(l.retry!=l.pause+1 || l.menu!=l.pause+6 || l.timeStop!=l.pause+9)
        throw std::runtime_error("Game pause structure changed; input disabled.");

    const char* const spellPatterns[]={
        "44 89 3D ?? ?? ?? ?? 41 0F BF 46 0E 89 05 ?? ?? ?? ?? 3D 86 00 00 00",
        "89 1D ?? ?? ?? ?? 0F BF 40 0E 89 05 ?? ?? ?? ?? 3D 86 00 00 00"
    };
    const auto spell=code.findVariant("spell state and index",spellPatterns,sim.begin,sim.end);
    if(spell.variant==0) {
        l.spellState=code.rip(spell.offset,3,7,4); l.spellId=code.rip(spell.offset+12,2,6,4);
    } else {
        l.spellState=code.rip(spell.offset,2,6,4); l.spellId=code.rip(spell.offset+10,2,6,4);
    }
    const auto records=code.findVariant("spell record table",spellRecordPatterns,sim.begin,sim.end);
    l.spellRecords=code.data(code.value<uint32_t>(records.offset+11),l.spellRecordCount*l.spellRecordStride);
    const char* const translationPatterns[]={
        "4C 8B 3D ?? ?? ?? ?? 49 8D 5E 10 48 85 DB 75 ?? 4C 8D 3D",
        "48 8B 35 ?? ?? ?? ?? 0F 57 C0 0F 57 C9 41 B8 1D 00 00 00 0F 11 44 24 70 48 8D 0C 40 48 C1 E1 07 48 8D 05 ?? ?? ?? ?? 4C 8D B0 ?? ?? ?? ??"
    };
    const auto translation=code.findVariant("spell translations",translationPatterns,0,code.bytes.size());
    l.translations=code.rip(translation.offset,3,7,8);
    l.signatureResolved=true;
    l.bulletPhysics=
        ExecutableCode::findAll(code.bytes,ExecutableCode::pattern("0F B7 4B 14 66 85 C9 0F 84 ?? ?? ?? ?? 41 84 CC"),sim.begin,sim.end).size()==1 &&
        ExecutableCode::findAll(code.bytes,ExecutableCode::pattern("F3 0F 10 4B 08 F3 0F 58 8B 08 06 00 00"),sim.begin,sim.end).size()==1 &&
        ExecutableCode::findAll(code.bytes,ExecutableCode::pattern("F3 0F 10 7B 18 41 8B CD F3 0F 58 7B 40"),sim.begin,sim.end).size()==1;
    l.enemyInteractiveChecked=
        ExecutableCode::findAll(code.bytes,ExecutableCode::pattern("A8 04 0F 84 ?? ?? ?? ?? F6 83 BE 00 00 00 08"),sim.begin,sim.end).size()==1;
    l.enemyDropKnown=
        !ExecutableCode::findAll(code.bytes,ExecutableCode::pattern("88 83 A8 10 00 00"),sim.begin,sim.end).empty();
    return l;
}

inline void printLayout(const GameLayout& l,std::ostream& out) {
    out<<std::hex<<"player=0x"<<l.player<<" bullets=0x"<<l.bullets<<" frame=0x"<<l.simulationFrame
       <<" lasers=0x"<<l.lasers<<" items=0x"<<l.items<<" enemies=0x"<<l.enemies
       <<"\npower=0x"<<l.power<<" bombs=0x"<<l.bombs<<" gui=0x"<<l.gui
       <<" scene=0x"<<l.scene<<" pause=0x"<<l.pause<<" timeStop=0x"<<l.timeStop
       <<"\nspellState=0x"<<l.spellState<<" spellId=0x"<<l.spellId<<" records=0x"<<l.spellRecords
       <<" translations=0x"<<l.translations<<" difficulty=0x"<<l.difficulty<<std::dec
       <<"\nbulletPhysics="<<l.bulletPhysics<<" enemyInteractive="<<l.enemyInteractiveChecked
       <<" enemyDrop="<<l.enemyDropKnown<<'\n';
}
