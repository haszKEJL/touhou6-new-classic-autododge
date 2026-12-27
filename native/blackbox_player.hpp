#pragma once
#include "autoplay.hpp"
#include "blackbox.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace blackbox_player {
struct RecomputedFrame {
    bool valid=false;
    Direction dir{};
    bool focus=false;
    int safeFrames=0;
    float margin=0.f;
    uint32_t decisionUs=0;
    int extraPhase=0;
    std::string objective;
    std::string cardName;
    prediction::Path path;
};

struct Recording {
    std::filesystem::path filePath;
    std::string fileName;
    std::string header;
    blackbox::HitSummary hit;
    bool hasDecisions=false;
    std::vector<blackbox::FrameRecord> frames;
    std::vector<RecomputedFrame> recomputed;

    bool empty() const { return frames.empty(); }
    void clearRecomputed() { recomputed.clear(); }
};

inline std::string trimValue(const std::string& line,const std::string& key) {
    auto p=line.find(key+"=");
    if(p==std::string::npos) return {};
    p+=key.size()+1;
    auto end=line.find(' ',p);
    return end==std::string::npos ? line.substr(p):line.substr(p,end-p);
}

inline Recording loadFile(const std::filesystem::path& path) {
    if(std::filesystem::file_size(path)>480ull*1024*1024) throw std::runtime_error("Zbyt duży plik śladu.");
    auto vecOK=[](Vec p){return std::abs(p.x)<1000000 && std::abs(p.y)<1000000;};
    std::ifstream in(path);
    if(!in) throw std::runtime_error("Cannot open blackbox/trace file: "+path.string());
    Recording rec;
    rec.filePath=path;
    auto label=path.filename().u8string();
    rec.fileName.assign(label.begin(),label.end());
    blackbox::FrameRecord* cur=nullptr;
    std::string line;
    while(std::getline(in,line)) {
        if(line.size()>65536) throw std::runtime_error("Zbyt długa linia śladu.");
        if(line.empty()) continue;
        if(line.back()=='\r') line.pop_back();
        if(line.starts_with("# HIT ")) {
            auto cause=trimValue(line,"cause");
            if(!cause.empty()) rec.hit.cause=cause;
            auto fr=trimValue(line,"frame");
            if(!fr.empty()) rec.hit.frame=uint32_t(std::stoul(fr));
            auto hd=trimValue(line,"hasDecision");
            if(!hd.empty()) rec.hit.hasDecision=hd=="1";
            auto sf=trimValue(line,"safe");
            if(!sf.empty()) rec.hit.safeFrames=std::stoi(sf);
            auto c=line.find(" card="),p=line.find(" phase=");
            if(c!=std::string::npos && p!=std::string::npos && p>=c+6) {
                auto card=line.substr(c+6,p-c-6);
                if(card!="none") rec.hit.card=card;
            }
            auto ph=trimValue(line,"phase");
            if(!ph.empty()) rec.hit.phase=std::stoi(ph);
            continue;
        }
        if(line.starts_with("# ")) {
            if(rec.header.empty()) rec.header=line.substr(2);
            continue;
        }
        std::istringstream iss(line);
        char tag=0; iss>>tag;
        if(tag=='T') {
            cur=nullptr;
            blackbox::FrameRecord fr;
            float tx=0.f, ty=0.f;
            if(!(iss>>fr.frame>>fr.scene>>fr.spell>>fr.playerState>>fr.player.x>>fr.player.y
                    >>fr.bombs>>fr.extraPhase>>tx>>ty)) continue;
            if(!vecOK(fr.player) || !vecOK({tx,ty})) throw std::runtime_error("Błędna pozycja w śladzie.");
            if(tx!=0.f || ty!=0.f) { fr.hasTarget=true; fr.target={tx,ty}; }
            fr.fast=4.f; fr.slow=2.f; fr.radius=1.25f;
            if(fr.frame>10000000 || rec.frames.size()>=120000) throw std::runtime_error("Trace frame limit.");
            rec.frames.push_back(std::move(fr));
            cur=&rec.frames.back();
        } else if(tag=='D' && cur) {
            int autoMove=0, focus=0, dialogue=0;
            iss>>autoMove>>cur->objective>>cur->dir.x>>cur->dir.y>>focus
               >>cur->safeFrames>>cur->margin>>cur->decisionUs
               >>cur->difficulty>>cur->power>>dialogue>>cur->spellKey;
            if(cur->dir.x<-1 || cur->dir.x>1 || cur->dir.y<-1 || cur->dir.y>1)
                throw std::runtime_error("Błędny kierunek w śladzie.");
            cur->autoMove=autoMove!=0;
            cur->focus=focus!=0;
            cur->dialogue=dialogue!=0;
            if(const auto* profile=extraProfile(cur->spellKey)) cur->cardName=profile->name;
            rec.hasDecisions=true;
        } else if(tag=='S' && cur) {
            int bombActive=0,active=0,dialogue=0;
            iss>>cur->fast>>cur->slow>>cur->radius>>cur->power>>bombActive>>active>>dialogue>>cur->spellKey;
            cur->dialogue=dialogue!=0;
            if(const auto* profile=extraProfile(cur->spellKey)) cur->cardName=profile->name;
        } else if(tag=='E' && cur) {
            Enemy e{}; int boss=0, col=0, dmg=0;
            if(iss>>e.p.x>>e.p.y>>e.life>>boss>>col>>dmg>>e.size.x>>e.size.y>>e.v.x>>e.v.y>>e.itemDrop) {
                e.boss=boss!=0; e.collidable=col!=0; e.damageable=dmg!=0;
                if(cur->enemies.size()>=256 || !vecOK(e.p) || !vecOK(e.v) || !vecOK(e.size))
                    throw std::runtime_error("Błędny przeciwnik w śladzie.");
                cur->enemies.push_back(e);
            }
        } else if(tag=='L' && cur) {
            Laser l{};
            if(iss>>l.slot>>l.phase>>l.timer>>l.origin.x>>l.origin.y>>l.angle>>l.turn
                  >>l.width>>l.start>>l.end>>l.startTime>>l.duration>>l.maxLength
                  >>l.speed>>l.drift.x>>l.drift.y) {
                if(cur->lasers.size()>=64 || l.slot>=64 || !vecOK(l.origin) || !vecOK(l.drift) ||
                    std::abs(l.angle)>=1e6f || std::abs(l.turn)>1 || l.width<0 || l.width>1024 ||
                    std::abs(l.start)>100000 || std::abs(l.end)>100000 || std::abs(l.speed)>100 ||
                    l.maxLength<0 || l.maxLength>100000 || l.timer<0 || l.timer>10000000 ||
                    l.duration<0 || l.duration>10000000 || l.startTime<0 || l.startTime>10000000)
                    throw std::runtime_error("Błędny laser w śladzie.");
                cur->lasers.push_back(l);
            }
        } else if(tag=='B' && cur) {
            blackbox::CompactBullet b{};
            if(iss>>b.p.x>>b.p.y>>b.v.x>>b.v.y>>b.radius>>b.age>>b.state>>b.exFlags) {
                if(cur->bullets.size()>=640 || !vecOK(b.p) || !vecOK(b.v) || b.radius<0 || b.radius>128 ||
                    b.age<-1 || b.age>1000000) throw std::runtime_error("Błędny pocisk w śladzie.");
                cur->bullets.push_back(b);
            }
        }
    }
    for(auto& f:rec.frames)
        if(f.fast>10 || f.slow>10 || f.radius>10 || f.fast<0 || f.slow<0 || f.radius<0)
            throw std::runtime_error("Błędne parametry gracza.");
    // Parse recorded fast/slow speeds from header if present (death_*.txt stores them there).
    auto radius=trimValue(rec.header,"radius");
    if(!radius.empty()) {
        float rad=std::stof(radius);
        if(rad>0 && rad<=10) for(auto& f:rec.frames) f.radius=rad;
    }
    auto fastStr=trimValue(rec.header,"fast");
    auto slowStr=trimValue(rec.header,"slow");
    if(!fastStr.empty() && !slowStr.empty()) {
        float fast=std::stof(fastStr), slow=std::stof(slowStr);
        if(fast>0.f && fast<=10.f && slow>0.f && slow<=fast) {
            for(auto& fr:rec.frames) { fr.fast=fast; fr.slow=slow; }
        }
    }
    if(rec.frames.empty()) throw std::runtime_error("Brak klatek w pliku.");
    return rec;
}

inline State toState(const blackbox::FrameRecord& fr) {
    State s;
    s.simulationFrame=fr.frame;
    s.scene=fr.scene;
    s.spell=fr.spell;
    s.spellState=fr.spell>=0 ? 1:0;
    s.spellKey=fr.spellKey;
    s.difficulty=fr.difficulty;
    s.power=fr.power;
    s.bombs=fr.bombs;
    s.playerState=fr.playerState;
    s.dialogue=fr.dialogue;
    s.player=fr.player;
    s.fast=fr.fast>0.f ? fr.fast:4.f;
    s.slow=fr.slow>0.f ? fr.slow:2.f;
    s.speed=fr.focus ? s.slow:s.fast;
    s.radius=fr.radius>0.f ? fr.radius:1.25f;
    s.active=fr.scene==2 && (fr.playerState==0 || fr.playerState==3);
    s.enemies=fr.enemies;
    s.lasers=fr.lasers;
    s.bullets.reserve(fr.bullets.size());
    for(const auto& cb:fr.bullets) {
        Bullet b{cb.p,cb.v,cb.radius,cb.age,cb.state,cb.exFlags};
        s.bullets.push_back(b);
    }
    return s;
}

inline void recomputeAll(Recording& rec,bool scoreMode,bool rage,bool oneCC,bool humanize=false) {
    rec.recomputed.clear();
    rec.recomputed.resize(rec.frames.size());
    AutoPilot pilot;
    for(size_t i=0;i<rec.frames.size();++i) {
        State s=toState(rec.frames[i]);
        auto threats=obstacles(s.bullets,s.enemies);
        double now=double(i)/60.0;
        const auto t0=std::chrono::steady_clock::now();
        auto route=pilot.decide(s,threats,now,scoreMode,humanize,false,true,rage,oneCC);
        const auto us=uint32_t(std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now()-t0).count());
        RecomputedFrame rf;
        rf.valid=true;
        rf.dir=route.direction;
        rf.focus=route.focus;
        rf.safeFrames=route.safeFrames;
        rf.margin=route.margin;
        rf.decisionUs=us;
        rf.extraPhase=pilot.extra.phase;
        rf.objective=objectiveName(pilot.intent.objective);
        if(pilot.extra.profile) rf.cardName=pilot.extra.profile->name;
        rf.path=route.path;
        rec.recomputed[i]=std::move(rf);
    }
}

inline std::vector<std::filesystem::path> listBlackboxFiles(const std::filesystem::path& folder) {
    std::vector<std::filesystem::path> out;
    std::error_code ec;
    if(folder.empty() || !std::filesystem::is_directory(folder,ec)) return out;
    for(const auto& entry:std::filesystem::directory_iterator(folder,ec)) {
        if(ec || !entry.is_regular_file(ec)) continue;
        auto name=entry.path().filename().string();
        if((name.starts_with("death_") || name.starts_with("trace")) && name.ends_with(".txt"))
            out.push_back(entry.path());
    }
    std::sort(out.begin(),out.end(),[](const auto& a,const auto& b){
        return a.filename().string()>b.filename().string();
    });
    return out;
}

inline std::string formatSummary(const Recording& rec) {
    std::ostringstream out;
    out<<"Recording: "<<(rec.fileName.empty() ? "(memory)":rec.fileName)
       <<"  frames="<<rec.frames.size()
       <<"  hasDecisions="<<rec.hasDecisions<<'\n';
    if(!rec.header.empty()) out<<"Header: "<<rec.header<<'\n';
    out<<"Hit: "<<rec.hit.format(0)<<"  frame="<<rec.hit.frame<<'\n';
    if(!rec.frames.empty()) {
        int minSafe=1000, zeroCount=0;
        size_t maxBullets=0;
        for(const auto& fr:rec.frames) {
            if(fr.autoMove) {
                minSafe=std::min(minSafe,fr.safeFrames);
                if(fr.safeFrames==0) ++zeroCount;
            }
            maxBullets=std::max(maxBullets,fr.bullets.size());
        }
        out<<"Span: f="<<rec.frames.front().frame<<".."<<rec.frames.back().frame
           <<"  maxBullets="<<maxBullets;
        if(rec.hasDecisions) out<<"  minSafe="<<minSafe<<"  zeroSafeFrames="<<zeroCount;
        out<<'\n';
        const auto& last=rec.frames.back();
        out<<"Last frame: f="<<last.frame<<" pos=("<<last.player.x<<','<<last.player.y<<")"
           <<" card="<<(last.cardName.empty() ? "--":last.cardName)<<" p="<<last.extraPhase
           <<" bullets="<<last.bullets.size()<<" lasers="<<last.lasers.size()<<'\n';
    }
    return out.str();
}
} // namespace blackbox_player
