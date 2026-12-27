#pragma once
#include "studio_capture.hpp"
#include <map>
#include <tuple>

namespace best_runs {
namespace fs=std::filesystem;
using Rank=std::tuple<uint32_t,int,int>;
struct Entry {
    fs::path file;
    std::string stem;
    Rank rank;
};
inline std::string group(const replay::Replay& r) {
    std::string stages;
    for(auto& stage:r.stages) stages+=std::to_string(stage.stageNumber);
    return std::to_string(r.mode)+"_"+std::to_string(r.difficultyOrSpell)+"_"+std::to_string(r.shot)+"_"+stages;
}
inline Entry entry(const replay::Replay& r) {
    std::string shot=replay::shotName(r.shot);std::erase(shot,' ');
    std::string level=r.isSpellPractice()?"Spell"+std::to_string(r.spellId()):replay::difficultyName(r.difficulty());
    auto span="S"+std::to_string(r.stages.front().stageNumber);
    if(r.stages.size()>1) span+="-"+std::to_string(r.stages.back().stageNumber);
    return {r.filePath,level+"_"+shot+"_"+std::to_string(r.totalDeaths())+"miss_"+span+"_"+std::to_string(r.totalScore),
            {r.totalScore,-r.totalDeaths(),-r.totalBombPresses()}};
}
inline std::map<std::string,Entry> leaders(const std::vector<fs::path>& files,int& invalid) {
    std::map<std::string,Entry> best;
    for(auto& path:files) try {
        auto r=replay::parseFile(path);
        if(!r.checksumValid || r.stages.empty()){++invalid;continue;}
        auto key=group(r);auto e=entry(r);
        if(!best.contains(key) || e.rank>best.at(key).rank) best[key]=std::move(e);
    } catch(const std::exception&){++invalid;}
    return best;
}
struct Archive {
    double next=0;
    int copies=0,invalid=0;
    bool browsing=false;
    std::string error;
    using Stamp=std::map<fs::path,std::pair<fs::file_time_type,uintmax_t>>;
    Stamp seen;
    void scan(const fs::path& source,const fs::path& folder,bool force=false) {
        if(source.empty() || folder.empty()) return;
        auto files=replay::listReplays(source);Stamp stamp;
        for(auto& p:files) stamp.emplace(p,std::make_pair(fs::last_write_time(p),fs::file_size(p)));
        if(!force && stamp==seen) return;
        invalid=0;error.clear();
        auto saved=leaders(replay::listReplays(folder),invalid);
        auto current=leaders(files,invalid);
        for(auto& [key,winner]:current) {
            if(saved.contains(key) && saved.at(key).rank>=winner.rank) continue;
            // Revalidate the exact bytes being copied in case a replay slot was replaced during the scan.
            auto n=stamp.at(winner.file).second;
            if(n<120 || n>64*1024*1024) {++invalid;continue;}
            std::ifstream in(winner.file,std::ios::binary);
            std::vector<uint8_t> bytes(static_cast<size_t>(n));
            if(!in.read(reinterpret_cast<char*>(bytes.data()),n) || in.peek()!=EOF)
                throw std::runtime_error("Plik zmienił się podczas odczytu. Ponowię skan.");
            auto r=replay::parseBytes(bytes);
            if(!r.checksumValid || r.stages.empty() || group(r)!=key || entry(r).rank!=winner.rank)
                throw std::runtime_error("Powtórka zmieniła się. Ponowię skan.");
            edit::writeUnique(folder,winner.stem,L".rpy",bytes);++copies;
        }
        seen=std::move(stamp);
    }
};
}
