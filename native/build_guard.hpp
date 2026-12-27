#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <tlhelp32.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include "game_layout.hpp"
#include "layout_tests.hpp"
#include "offsets.hpp"

namespace build_guard {
struct KnownBuild {
    const char* sha256;
    const char* label;
    const char* steamBuildId;
};

inline constexpr std::array<KnownBuild,3> kKnownBuilds{{
    {offsets::sha256, "Legacy 1.03 x64", ""},
    {"48630a42a2eb6762d0db2a7e0d151203efbe67220fef7d2f9d0d51857928ac82", "Steam build 25306795", "25306795"},
    {"aaaf4bb974a4e652cd5a7a573af6c28104d5d413d7594df9115358c053f23b55", "Steam build 27438036", "27438036"}
}};

struct SteamManifest {
    bool found=false;
    std::string appid;
    std::string name;
    std::string installdir;
    std::string buildid;
    std::string lastUpdated;
    std::string sizeOnDisk;
};

struct SignatureCheck {
    std::string name;
    bool required=true;
    bool ok=false;
    size_t matches=0;
    int variant=-1;
    uintptr_t rva=0;
    std::string note;
};

enum class BuildStatus { VerifiedExact, CompatibleNewBuild, Degraded, Broken };

struct LastBuildRecord {
    bool present=false;
    std::string sha256;
    std::string steamBuildId;
    uint32_t timestamp=0;
};

struct BuildReport {
    std::filesystem::path exePath;
    BuildStatus status=BuildStatus::Broken;
    std::string sha256;
    std::string knownLabel;
    uint64_t fileSize=0;
    uint32_t peTimestamp=0;
    size_t imageSize=0;
    uintptr_t textRva=0;
    size_t textSize=0;
    bool simScoped=false;
    size_t simBegin=0, simEnd=0;
    bool relocationOk=false;
    int relocatedAddresses=0;
    bool hasOptionalDifficulty=false;
    bool bulletPhysics=false;
    bool enemyInteractive=false;
    bool enemyDrop=false;
    bool changedSinceLast=false;
    bool legacyProfile=false;
    std::string previousSha256;
    std::string previousBuildId;
    SteamManifest steam;
    GameLayout layout{};
    std::vector<SignatureCheck> checks;
    std::vector<std::string> warnings;
    std::string error;

    bool usable() const { return status!=BuildStatus::Broken; }
};

inline const char* statusLabel(BuildStatus s,int language=0) {
    if(language==1) {
        switch(s) {
            case BuildStatus::VerifiedExact: return "ZWERYFIKOWANO";
            case BuildStatus::CompatibleNewBuild: return "NOWA ZGODNA WERSJA";
            case BuildStatus::Degraded: return "CZĘŚCIOWA ZGODNOŚĆ";
            default: return "NIEZGODNA / BŁĄD";
        }
    }
    if(language==2) {
        switch(s) {
            case BuildStatus::VerifiedExact: return "ПРОВЕРЕНО";
            case BuildStatus::CompatibleNewBuild: return "НОВАЯ СОВМЕСТИМАЯ ВЕРСИЯ";
            case BuildStatus::Degraded: return "ЧАСТИЧНАЯ СОВМЕСТИМОСТЬ";
            default: return "НЕСОВМЕСТИМО / ОШИБКА";
        }
    }
    switch(s) {
        case BuildStatus::VerifiedExact: return "VERIFIED";
        case BuildStatus::CompatibleNewBuild: return "NEW COMPATIBLE BUILD";
        case BuildStatus::Degraded: return "DEGRADED";
        default: return "BROKEN / INCOMPATIBLE";
    }
}

inline std::string sha256File(const std::filesystem::path& path) {
    std::ifstream input(path,std::ios::binary);
    if(!input) throw std::runtime_error("Cannot open executable for SHA-256 check.");
    BCRYPT_ALG_HANDLE algorithm=nullptr;
    BCRYPT_HASH_HANDLE hash=nullptr;
    if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)
        throw std::runtime_error("SHA-256 provider unavailable.");
    struct Cleanup {
        BCRYPT_ALG_HANDLE& a;
        BCRYPT_HASH_HANDLE& h;
        ~Cleanup() { if(h) BCryptDestroyHash(h); if(a) BCryptCloseAlgorithmProvider(a,0); }
    } cleanup{algorithm,hash};
    if(BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0)<0)
        throw std::runtime_error("SHA-256 init failed.");
    std::array<unsigned char,65536> buffer{};
    while(input) {
        input.read(reinterpret_cast<char*>(buffer.data()),buffer.size());
        auto got=input.gcount();
        if(got>0 && BCryptHashData(hash,buffer.data(),ULONG(got),0)<0)
            throw std::runtime_error("SHA-256 update failed.");
    }
    if(!input.eof()) throw std::runtime_error("Cannot read full executable.");
    std::array<unsigned char,32> digest{};
    if(BCryptFinishHash(hash,digest.data(),ULONG(digest.size()),0)<0)
        throw std::runtime_error("SHA-256 finish failed.");
    std::ostringstream out;
    for(auto b:digest) out<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(b);
    return out.str();
}

inline std::string extractVdfField(const std::string& text,const std::string& key) {
    std::string needle="\""+key+"\"";
    size_t pos=0;
    while((pos=text.find(needle,pos))!=std::string::npos) {
        pos+=needle.size();
        while(pos<text.size() && (text[pos]==' ' || text[pos]=='\t')) ++pos;
        if(pos<text.size() && text[pos]=='"') {
            ++pos;
            size_t end=text.find('"',pos);
            if(end!=std::string::npos) return text.substr(pos,end-pos);
        }
    }
    return {};
}

inline SteamManifest parseSteamManifest(const std::string& text) {
    SteamManifest m;
    m.appid=extractVdfField(text,"appid");
    m.name=extractVdfField(text,"name");
    m.installdir=extractVdfField(text,"installdir");
    m.buildid=extractVdfField(text,"buildid");
    m.lastUpdated=extractVdfField(text,"LastUpdated");
    m.sizeOnDisk=extractVdfField(text,"SizeOnDisk");
    m.found=!m.appid.empty() && !m.installdir.empty();
    return m;
}

inline SteamManifest findSteamManifest(const std::filesystem::path& exePath) {
    std::error_code ec;
    auto gameDir=exePath.parent_path();
    auto dirName=gameDir.filename().string();
    auto steamapps=gameDir.parent_path().parent_path();
    if(steamapps.empty() || !std::filesystem::is_directory(steamapps,ec)) return {};
    for(const auto& entry:std::filesystem::directory_iterator(steamapps,ec)) {
        if(ec || !entry.is_regular_file(ec)) continue;
        auto fname=entry.path().filename().string();
        if(!fname.starts_with("appmanifest_") || !fname.ends_with(".acf")) continue;
        std::ifstream in(entry.path());
        if(!in) continue;
        std::ostringstream ss; ss<<in.rdbuf();
        auto m=parseSteamManifest(ss.str());
        if(m.found && (m.appid=="4659620" || _stricmp(m.installdir.c_str(),dirName.c_str())==0 ||
                       _stricmp(m.installdir.c_str(),"th06nc")==0))
            return m;
    }
    return {};
}

inline std::filesystem::path detectSteamGamePath() {
    // 1. Check running th06nc.exe process first.
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snap!=INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{}; pe.dwSize=sizeof(pe);
        DWORD pid=0;
        if(Process32FirstW(snap,&pe)) do {
            if(_wcsicmp(pe.szExeFile,L"th06nc.exe")==0) { pid=pe.th32ProcessID; break; }
        } while(Process32NextW(snap,&pe));
        CloseHandle(snap);
        if(pid) {
            HANDLE modSnap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid);
            if(modSnap!=INVALID_HANDLE_VALUE) {
                MODULEENTRY32W me{}; me.dwSize=sizeof(me);
                if(Module32FirstW(modSnap,&me)) do {
                    if(_wcsicmp(me.szModule,L"th06nc.exe")==0) {
                        std::filesystem::path p=me.szExePath;
                        CloseHandle(modSnap);
                        if(std::filesystem::is_regular_file(p)) return p;
                        break;
                    }
                } while(Module32NextW(modSnap,&me));
                CloseHandle(modSnap);
            }
        }
    }
    // 2. Default Steam install path.
    std::vector<std::filesystem::path> roots{
        L"C:\\Program Files (x86)\\Steam",
        L"C:\\Program Files\\Steam",
        L"D:\\Steam",
        L"D:\\SteamLibrary"
    };
    // 3. Registry SteamPath if readable.
    HKEY key=nullptr;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",0,KEY_READ,&key)==ERROR_SUCCESS) {
        wchar_t buf[1024]{}; DWORD size=sizeof(buf), type=0;
        if(RegQueryValueExW(key,L"SteamPath",nullptr,&type,reinterpret_cast<LPBYTE>(buf),&size)==ERROR_SUCCESS &&
           (type==REG_SZ || type==REG_EXPAND_SZ)) {
            roots.insert(roots.begin(),std::filesystem::path(buf));
        }
        RegCloseKey(key);
    }
    std::error_code ec;
    // Expand libraryfolders.vdf paths.
    const size_t baseCount=roots.size();
    for(size_t i=0;i<baseCount;++i) {
        auto vdf=roots[i]/L"steamapps"/L"libraryfolders.vdf";
        if(!std::filesystem::is_regular_file(vdf,ec)) continue;
        std::ifstream in(vdf);
        std::string line;
        while(std::getline(in,line)) {
            auto lib=extractVdfField(line,"path");
            if(lib.empty()) continue;
            std::string normalized;
            for(size_t k=0;k<lib.size();++k) {
                if(lib[k]=='\\' && k+1<lib.size() && lib[k+1]=='\\') { normalized.push_back('\\'); ++k; }
                else normalized.push_back(lib[k]);
            }
            roots.emplace_back(normalized);
        }
    }
    for(const auto& root:roots) {
        auto candidate=root/L"steamapps"/L"common"/L"th06nc"/L"th06nc.exe";
        if(std::filesystem::is_regular_file(candidate,ec)) return candidate;
    }
    return {};
}

inline std::filesystem::path defaultStateFolder() {
    wchar_t buf[32768]{};
    if(!GetEnvironmentVariableW(L"LOCALAPPDATA",buf,32768)) return {};
    return std::filesystem::path(buf)/L"TouhouAssist";
}

inline LastBuildRecord loadLastBuild(const std::filesystem::path& folder) {
    LastBuildRecord rec;
    if(folder.empty()) return rec;
    std::ifstream in(folder/L"last_build.txt");
    if(!in) return rec;
    std::string line;
    while(std::getline(in,line)) {
        if(line.starts_with("sha256=")) rec.sha256=line.substr(7);
        else if(line.starts_with("buildid=")) rec.steamBuildId=line.substr(8);
        else if(line.starts_with("timestamp=")) rec.timestamp=uint32_t(std::stoul(line.substr(10)));
    }
    rec.present=!rec.sha256.empty();
    return rec;
}

inline bool saveLastBuild(const std::filesystem::path& folder,const BuildReport& r) {
    if(folder.empty() || r.sha256.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(folder,ec);
    std::ofstream out(folder/L"last_build.txt",std::ios::trunc);
    if(!out) return false;
    out<<"sha256="<<r.sha256<<'\n'
       <<"buildid="<<r.steam.buildid<<'\n'
       <<"timestamp="<<r.peTimestamp<<'\n'
       <<"status="<<statusLabel(r.status,0)<<'\n';
    out.close();
    return bool(out);
}

inline const KnownBuild* findKnownBuild(const std::string& sha256) {
    for(const auto& k:kKnownBuilds) if(sha256==k.sha256) return &k;
    return nullptr;
}

inline void checkSingle(std::vector<SignatureCheck>& out,const ExecutableCode& code,const char* name,
                        const char* pat,size_t begin,size_t end,bool required,bool unique=true,
                        uintptr_t rva=0,const char* note="") {
    SignatureCheck sc;
    sc.name=name; sc.required=required; sc.rva=rva; sc.note=note;
    try {
        const auto hits=ExecutableCode::findAll(code.bytes,ExecutableCode::pattern(pat),begin,end);
        sc.matches=hits.size();
        sc.ok=unique ? (hits.size()==1):(!hits.empty());
        if(!sc.ok) sc.note=hits.empty() ? "missing":"ambiguous";
    } catch(const std::exception& e) {
        sc.ok=false; sc.note=e.what();
    }
    out.push_back(std::move(sc));
}

template<size_t N>
inline void checkVariant(std::vector<SignatureCheck>& out,const ExecutableCode& code,const char* name,
                         const char* const (&patterns)[N],size_t begin,size_t end,bool required,bool unique=true,
                         size_t* outOffset=nullptr,int* outVariant=nullptr,uintptr_t rva=0) {
    SignatureCheck sc;
    sc.name=name; sc.required=required; sc.rva=rva;
    size_t total=0; size_t matchOff=0; int matchVar=-1;
    bool dupInside=false;
    for(size_t i=0;i<N;++i) {
        const auto hits=ExecutableCode::findAll(code.bytes,ExecutableCode::pattern(patterns[i]),begin,end);
        if(!hits.empty()) {
            if(!unique) { total=1; matchOff=hits.front(); matchVar=int(i); break; }
            if(hits.size()!=1) { total+=hits.size(); dupInside=true; }
            else { ++total; matchOff=hits.front(); matchVar=int(i); }
        }
    }
    sc.matches=total; sc.variant=matchVar;
    sc.ok=!dupInside && (unique ? (total==1):(total>=1));
    if(!sc.ok) sc.note=total==0 ? "missing":"ambiguous";
    if(sc.ok && outOffset) *outOffset=matchOff;
    if(sc.ok && outVariant) *outVariant=matchVar;
    out.push_back(std::move(sc));
}

inline BuildReport inspectCode(const ExecutableCode& code,const std::string& sha256="",
                               const SteamManifest& steam={}) {
    BuildReport r;
    r.sha256=sha256;
    r.steam=steam;
    r.peTimestamp=code.timestamp;
    r.imageSize=code.imageSize;
    r.textRva=code.rva;
    r.textSize=code.bytes.size();
    if(const auto* known=findKnownBuild(sha256)) r.knownLabel=known->label;

    if(sha256==offsets::sha256) {
        r.legacyProfile=true;
        r.layout=legacyLayout();
        r.status=BuildStatus::VerifiedExact;
        r.relocationOk=true;
        r.checks.push_back({"legacy_1_03_profile",true,true,1,0,offsets::player,"Verified fixed SHA-256 profile"});
        return r;
    }

    CodeRange sim{0,code.bytes.size(),false};
    SignatureCheck simCheck{"sim_current dispatch",true,false,0,-1,0,""};
    try {
        sim=resolveSimRange(code);
        simCheck.ok=true; simCheck.matches=sim.scoped ? 1:0;
        simCheck.note=sim.scoped ? "scoped module":"single module";
    } catch(const std::exception& e) {
        simCheck.ok=false; simCheck.note=e.what();
    }
    r.simScoped=sim.scoped; r.simBegin=sim.begin; r.simEnd=sim.end;
    r.checks.push_back(std::move(simCheck));

    auto tryRip=[&](const char* pat,size_t disp,size_t insn,size_t len)->uintptr_t {
        try {
            const auto hits=ExecutableCode::findAll(code.bytes,ExecutableCode::pattern(pat),sim.begin,sim.end);
            if(hits.size()==1) return code.rip(hits.front(),disp,insn,len);
        } catch(...) {}
        return 0;
    };

    checkSingle(r.checks,code,"player object","48 8D 1D ?? ?? ?? ?? 33 D2 48 8B CB 41 B8 54 78 00 00",sim.begin,sim.end,true,true,
                tryRip("48 8D 1D ?? ?? ?? ?? 33 D2 48 8B CB 41 B8 54 78 00 00",3,7,0xa2b8));
    checkSingle(r.checks,code,"player position layout","C7 83 30 77 00 00 00 00 40 43 C7 83 34 77 00 00 00 00 C0 43",sim.begin,sim.end,true);
    checkSingle(r.checks,code,"player hitbox layout","48 C7 83 4C 77 00 00 00 00 A0 3F",sim.begin,sim.end,true);
    checkSingle(r.checks,code,"player speed layout","F3 0F 10 8B 60 78 00 00 F3 0F 10 93 64 78 00 00",sim.begin,sim.end,true);
    checkSingle(r.checks,code,"bullet manager","48 8D 1D ?? ?? ?? ?? 33 D2 48 8B CB 41 B8 10 50 0F 00",sim.begin,sim.end,true,true,
                tryRip("48 8D 1D ?? ?? ?? ?? 33 D2 48 8B CB 41 B8 10 50 0F 00",3,7,0xf5010));
    checkSingle(r.checks,code,"bullet stride and count","48 81 C3 20 06 00 00 48 81 C5 20 06 00 00 48 81 C6 20 06 00 00 41 B8 EF FF 00 00 41 B9 DF FF 00 00 41 81 FE 80 02 00 00",sim.begin,sim.end,true);

    const char* const laserPatterns[]={
        "48 8D 1D ?? ?? ?? ?? 80 BB 74 02 00 00 00 74 1C FF C0 48 81 C3 98 02 00 00 83 F8 40 7C",
        "48 8D 3D ?? ?? ?? ?? 80 BF 74 02 00 00 00 74 1C FF C0 48 81 C7 98 02 00 00 83 F8 40 7C"
    };
    size_t off=0; int var=-1;
    checkVariant(r.checks,code,"laser pool",laserPatterns,sim.begin,sim.end,true,true,&off,&var);
    if(var>=0) try { r.checks.back().rva=code.rip(off,3,7,offsets::laserStride*offsets::laserCount); } catch(...) { r.checks.back().ok=false; }

    const char* const itemPatterns[]={
        "48 8D 0D ?? ?? ?? ?? 0F 29 70 B8 44 0F B6 E2 0F 29 78 A8 48 8D 15 ?? ?? ?? ??",
        "48 8D 0D ?? ?? ?? ?? 0F 29 78 A8 44 0F B6 FA 44 0F 29 40 98 48 8D 15 ?? ?? ?? ??"
    };
    off=0; var=-1;
    checkVariant(r.checks,code,"item pool",itemPatterns,sim.begin,sim.end,true,true,&off,&var);
    if(var>=0) try { r.checks.back().rva=code.rip(off,3,7,offsets::itemStride*offsets::itemCount); } catch(...) { r.checks.back().ok=false; }
    if(var==1) checkSingle(r.checks,code,"item stride and count","48 69 D8 60 01 00 00 41 8B C4 48 03 DA 90 FF C7 89 3D ?? ?? ?? ?? 44 38 23 74 29 81 FF 00 04 00 00",sim.begin,sim.end,true);

    const char* const enemyPatterns[]={
        "48 8D 3D ?? ?? ?? ?? BB 01 01 00 00 48 8B CF E8 ?? ?? ?? ?? 48 81 C7 B0 10 00 00 48 83 EB 01 75",
        "48 8D 1D ?? ?? ?? ?? 0F 29 7C 24 30 45 33 FF 44 0F 29 44 24 20 41 8B E9 45 0F 57 C0 4C 63 F1 0F 28 FA 0F 28 F1 41 8B C7 0F 1F 44 00 00 44 38 BB BC 00 00 00 7D 15 FF C0 48 81 C3 B0 10 00 00 3D 00 01 00 00 7C"
    };
    off=0; var=-1;
    checkVariant(r.checks,code,"enemy pool",enemyPatterns,sim.begin,sim.end,true,true,&off,&var);
    if(var>=0) try { r.checks.back().rva=code.rip(off,3,7,offsets::enemyStride*offsets::enemyCount); } catch(...) { r.checks.back().ok=false; }
    checkSingle(r.checks,code,"enemy pool count","48 81 C3 B0 10 00 00 3D 00 01 00 00 7C",sim.begin,sim.end,true,false);

    checkSingle(r.checks,code,"power field","0F B7 05 ?? ?? ?? ?? 66 83 F8 10 77 04 8B C6 EB 08 B9 F0 FF 00 00 66 03 C1",sim.begin,sim.end,true,true,
                tryRip("0F B7 05 ?? ?? ?? ?? 66 83 F8 10 77 04 8B C6 EB 08 B9 F0 FF 00 00 66 03 C1",3,7,2));
    checkSingle(r.checks,code,"bomb and dialogue fields","48 8B 05 ?? ?? ?? ?? 39 B0 B0 36 00 00 0F 8D ?? ?? ?? ?? 39 B1 3C 77 00 00 0F 84 ?? ?? ?? ?? 0F B6 0D ?? ?? ?? ?? 84 C9",sim.begin,sim.end,true,true,
                tryRip("48 8B 05 ?? ?? ?? ?? 39 B0 B0 36 00 00 0F 8D ?? ?? ?? ?? 39 B1 3C 77 00 00 0F 84 ?? ?? ?? ?? 0F B6 0D ?? ?? ?? ?? 84 C9",3,7,8));
    checkSingle(r.checks,code,"active bomb field","40 38 B1 C8 9E 00 00 74 ?? 48 8B 81 D0 9E 00 00 FF D0",sim.begin,sim.end,true);

    const char* const playerStatePatterns[]={
        "80 BF 98 78 00 00 02 75",
        "0F B6 8F 98 78 00 00 80 F9 02 74"
    };
    checkVariant(r.checks,code,"player state field",playerStatePatterns,sim.begin,sim.end,true,false);

    // Scene & pause flags (legacy combined or split modern).
    const auto legacyFlags=ExecutableCode::findAll(code.bytes,
        ExecutableCode::pattern("83 3D ?? ?? ?? ?? 02 0F 28 D8 75 ?? 80 3D ?? ?? ?? ?? 00 75 ?? 80 3D ?? ?? ?? ?? 00 75 ?? 80 3D ?? ?? ?? ?? 00 75"),
        sim.begin,sim.end);
    if(legacyFlags.size()==1) {
        r.checks.push_back({"scene and pause flags",true,true,1,0,0,"combined"});
    } else if(legacyFlags.empty()) {
        checkSingle(r.checks,code,"scene flag","83 3D ?? ?? ?? ?? 02 0F 85 ?? ?? ?? ?? 45 32 FF 48 8D 6B 51 40 38 7B 51",sim.begin,sim.end,true,true,
                    tryRip("83 3D ?? ?? ?? ?? 02 0F 85 ?? ?? ?? ?? 45 32 FF 48 8D 6B 51 40 38 7B 51",2,7,4));
        checkSingle(r.checks,code,"pause flags","0F B6 05 ?? ?? ?? ?? 89 45 AF 33 C0 38 05 ?? ?? ?? ?? 0F 95 C0 89 45 B3 33 C0 38 05 ?? ?? ?? ?? 0F 95 C0 89 45 B7 33 C0 38 05 ?? ?? ?? ?? 0F 95 C0 89 45 BB",sim.begin,sim.end,true,true,
                    tryRip("0F B6 05 ?? ?? ?? ?? 89 45 AF 33 C0 38 05 ?? ?? ?? ?? 0F 95 C0 89 45 B3 33 C0 38 05 ?? ?? ?? ?? 0F 95 C0 89 45 B7 33 C0 38 05 ?? ?? ?? ?? 0F 95 C0 89 45 BB",3,7,10));
    } else {
        r.checks.push_back({"scene and pause flags",true,false,legacyFlags.size(),-1,0,"ambiguous"});
    }
    checkSingle(r.checks,code,"simulation stop flag","80 3D ?? ?? ?? ?? 00 48 8D 59 08 4C 8B F9 0F 85",sim.begin,sim.end,true,true,
                tryRip("80 3D ?? ?? ?? ?? 00 48 8D 59 08 4C 8B F9 0F 85",2,7,1));

    const char* const spellPatterns[]={
        "44 89 3D ?? ?? ?? ?? 41 0F BF 46 0E 89 05 ?? ?? ?? ?? 3D 86 00 00 00",
        "89 1D ?? ?? ?? ?? 0F BF 40 0E 89 05 ?? ?? ?? ?? 3D 86 00 00 00"
    };
    off=0; var=-1;
    checkVariant(r.checks,code,"spell state and index",spellPatterns,sim.begin,sim.end,true,true,&off,&var);
    if(var>=0) try { r.checks.back().rva=var==0 ? code.rip(off,3,7,4):code.rip(off,2,6,4); } catch(...) { r.checks.back().ok=false; }

    off=0; var=-1;
    checkVariant(r.checks,code,"spell record table",spellRecordPatterns,sim.begin,sim.end,true,true,&off,&var);
    if(var>=0) try { r.checks.back().rva=code.data(code.value<uint32_t>(off+11),offsets::spellRecordCount*offsets::spellRecordStride); } catch(...) { r.checks.back().ok=false; }

    const char* const translationPatterns[]={
        "4C 8B 3D ?? ?? ?? ?? 49 8D 5E 10 48 85 DB 75 ?? 4C 8D 3D",
        "48 8B 35 ?? ?? ?? ?? 0F 57 C0 0F 57 C9 41 B8 1D 00 00 00 0F 11 44 24 70 48 8D 0C 40 48 C1 E1 07 48 8D 05 ?? ?? ?? ?? 4C 8D B0 ?? ?? ?? ??"
    };
    off=0; var=-1;
    checkVariant(r.checks,code,"spell translations",translationPatterns,0,code.bytes.size(),true,true,&off,&var);
    if(var>=0) try { r.checks.back().rva=code.rip(off,3,7,8); } catch(...) { r.checks.back().ok=false; }

    // Optional capabilities.
    uintptr_t diffRva=0;
    try { diffRva=resolveDifficulty(code,sim); } catch(...) {}
    r.hasOptionalDifficulty=diffRva!=0;
    r.checks.push_back({"difficulty switch (optional)",false,r.hasOptionalDifficulty,size_t(r.hasOptionalDifficulty ? 1:0),-1,diffRva,
                        r.hasOptionalDifficulty ? "Lunatic scoring detected":"fallback scoring"});

    bool bp1=ExecutableCode::findAll(code.bytes,ExecutableCode::pattern("0F B7 4B 14 66 85 C9 0F 84 ?? ?? ?? ?? 41 84 CC"),sim.begin,sim.end).size()==1;
    bool bp2=ExecutableCode::findAll(code.bytes,ExecutableCode::pattern("F3 0F 10 4B 08 F3 0F 58 8B 08 06 00 00"),sim.begin,sim.end).size()==1;
    bool bp3=ExecutableCode::findAll(code.bytes,ExecutableCode::pattern("F3 0F 10 7B 18 41 8B CD F3 0F 58 7B 40"),sim.begin,sim.end).size()==1;
    r.bulletPhysics=bp1 && bp2 && bp3;
    r.checks.push_back({"bullet physics exFlags (optional)",false,r.bulletPhysics,size_t(bp1+bp2+bp3),-1,0,
                        r.bulletPhysics ? "3/3 verified":"missing exFlags physics"});

    r.enemyInteractive=ExecutableCode::findAll(code.bytes,ExecutableCode::pattern("A8 04 0F 84 ?? ?? ?? ?? F6 83 BE 00 00 00 08"),sim.begin,sim.end).size()==1;
    r.checks.push_back({"enemy interactive flags (optional)",false,r.enemyInteractive,size_t(r.enemyInteractive ? 1:0),-1,0,
                        r.enemyInteractive ? "arriving boss guard active":"guard unavailable"});

    r.enemyDrop=!ExecutableCode::findAll(code.bytes,ExecutableCode::pattern("88 83 A8 10 00 00"),sim.begin,sim.end).empty();
    r.checks.push_back({"enemy itemDrop field (optional)",false,r.enemyDrop,size_t(r.enemyDrop ? 1:0),-1,0,
                        r.enemyDrop ? "power-carrier hints active":"drop hints unavailable"});

    // Attempt full layout resolve + relocation regression test.
    bool requiredOk=true;
    for(const auto& c:r.checks) if(c.required && !c.ok) requiredOk=false;

    if(requiredOk) {
        try {
            r.layout=resolveLayout(code);
            verifyLayoutRelocation(code);
            r.relocationOk=true;
            r.relocatedAddresses=r.layout.difficulty ? 19:18;
        } catch(const std::exception& e) {
            r.relocationOk=false;
            r.error=e.what();
            requiredOk=false;
        }
    } else {
        r.error="One or more required executable signatures failed.";
    }

    if(!requiredOk) {
        r.status=BuildStatus::Broken;
    } else {
        bool optionalAll=r.hasOptionalDifficulty && r.bulletPhysics && r.enemyInteractive && r.enemyDrop;
        if(!optionalAll) {
            r.status=BuildStatus::Degraded;
            if(!r.hasOptionalDifficulty) r.warnings.push_back("Difficulty switch not matched; using generic scoring.");
            if(!r.bulletPhysics) r.warnings.push_back("Non-linear bullet physics (exFlags) not matched.");
            if(!r.enemyInteractive) r.warnings.push_back("Arriving boss interactivity check not matched.");
            if(!r.enemyDrop) r.warnings.push_back("Enemy itemDrop offset not matched.");
        } else if(!r.knownLabel.empty()) {
            r.status=BuildStatus::VerifiedExact;
        } else {
            r.status=BuildStatus::CompatibleNewBuild;
            r.warnings.push_back("Unrecognized executable SHA-256, but all signatures and relocation tests passed.");
        }
    }
    return r;
}

inline BuildReport inspectExecutable(const std::filesystem::path& exePath,
                                     const std::filesystem::path& stateFolder={}) {
    BuildReport r;
    r.exePath=exePath;
    try {
        std::error_code ec;
        if(!std::filesystem::is_regular_file(exePath,ec))
            throw std::runtime_error("Game executable not found: "+exePath.string());
        r.fileSize=std::filesystem::file_size(exePath,ec);
        std::string hash=sha256File(exePath);
        SteamManifest steam=findSteamManifest(exePath);
        if(hash==offsets::sha256) {
            r=inspectCode(ExecutableCode{},hash,steam);
            r.exePath=exePath; r.fileSize=std::filesystem::file_size(exePath,ec);
        } else {
            auto code=ExecutableCode::load(exePath);
            r=inspectCode(code,hash,steam);
            r.exePath=exePath; r.fileSize=std::filesystem::file_size(exePath,ec);
        }
    } catch(const std::exception& e) {
        r.status=BuildStatus::Broken;
        r.error=e.what();
    }
    if(!stateFolder.empty() && !r.sha256.empty()) {
        auto prev=loadLastBuild(stateFolder);
        if(prev.present) {
            r.previousSha256=prev.sha256;
            r.previousBuildId=prev.steamBuildId;
            if(prev.sha256!=r.sha256 || (!r.steam.buildid.empty() && !prev.steamBuildId.empty() && prev.steamBuildId!=r.steam.buildid)) {
                r.changedSinceLast=true;
                r.warnings.insert(r.warnings.begin(),"Executable changed since previous launch.");
            }
        }
    }
    return r;
}

inline std::string formatReport(const BuildReport& r) {
    std::ostringstream out;
    out<<"Build status: "<<statusLabel(r.status,0);
    if(!r.knownLabel.empty()) out<<" ("<<r.knownLabel<<")";
    out<<'\n';
    if(!r.exePath.empty()) out<<"Path: "<<r.exePath.string()<<'\n';
    if(!r.sha256.empty()) out<<"SHA-256: "<<r.sha256<<'\n';
    if(r.steam.found) {
        out<<"Steam: appid="<<r.steam.appid<<" buildid="<<r.steam.buildid
           <<" installdir="<<r.steam.installdir<<" updated="<<r.steam.lastUpdated<<'\n';
    }
    if(r.imageSize) {
        out<<"PE: timestamp=0x"<<std::hex<<r.peTimestamp<<" imageSize=0x"<<r.imageSize
           <<" textRva=0x"<<r.textRva<<" textSize=0x"<<r.textSize<<std::dec<<'\n';
    }
    out<<"Relocation: "<<(r.relocationOk ? "PASS":"FAIL")
       <<" ("<<r.relocatedAddresses<<" addresses)"
       <<" | simScoped="<<r.simScoped<<'\n';
    out<<"Features: difficulty="<<r.hasOptionalDifficulty
       <<" bulletPhysics="<<r.bulletPhysics
       <<" enemyInteractive="<<r.enemyInteractive
       <<" enemyDrop="<<r.enemyDrop<<'\n';
    if(r.changedSinceLast) {
        out<<"CHANGED since last run: prev_sha256="<<r.previousSha256
           <<" prev_buildid="<<r.previousBuildId<<'\n';
    }
    if(!r.error.empty()) out<<"Error: "<<r.error<<'\n';
    for(const auto& w:r.warnings) out<<"Warning: "<<w<<'\n';
    out<<"Checks:\n";
    for(const auto& c:r.checks) {
        out<<"  ["<<(c.ok ? "OK":"FAIL")<<"] "<<(c.required ? "REQ ":"OPT ")<<c.name
           <<" matches="<<c.matches;
        if(c.variant>=0) out<<" var="<<c.variant;
        if(c.rva) out<<" rva=0x"<<std::hex<<c.rva<<std::dec;
        if(!c.note.empty()) out<<" ("<<c.note<<")";
        out<<'\n';
    }
    return out.str();
}
} // namespace build_guard
