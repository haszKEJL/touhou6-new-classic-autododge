#pragma once
#include "planner.hpp"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

namespace blackbox {
struct CompactBullet {
    Vec p{}, v{};
    float radius=0;
    int age=-1;
    uint16_t state=0, exFlags=0;
};
struct FrameRecord {
    uint32_t frame=0, decisionUs=0;
    int scene=0, spell=-1, difficulty=-1, power=0, bombs=0, extraPhase=0, safeFrames=0;
    unsigned playerState=0;
    bool dialogue=false, focus=false, hasTarget=false, autoMove=false;
    Vec player{}, target{};
    float fast=0, slow=0, radius=0, margin=0;
    Direction dir{};
    std::string spellKey, cardName, objective;
    std::vector<Enemy> enemies;
    std::vector<Laser> lasers;
    std::vector<CompactBullet> bullets;
};
struct HitSummary {
    std::string cause="unknown";
    std::string card;
    uint32_t frame=0;
    int safeFrames=0, phase=0;
    bool hasDecision=false;
    std::string format(int language) const {
        const char* label=cause.c_str();
        if(language==1) {
            if(cause=="bullet" || cause=="reaim" || cause=="accel") label=cause=="reaim" ? "Pocisk (cel.)":"Pocisk";
            else if(cause=="blade" || cause=="trail" || cause=="laser") label=cause=="trail" ? "Ślad lasera":"Laser";
            else if(cause=="body") label="Kontakt";
            else label="Nieznana";
        } else if(language==2) {
            if(cause=="bullet" || cause=="reaim" || cause=="accel") label="Пуля";
            else if(cause=="blade" || cause=="trail" || cause=="laser") label="Лазер";
            else if(cause=="body") label="Контакт";
            else label="Неизвестно";
        } else {
            if(cause=="bullet") label="Bullet";
            else if(cause=="reaim") label="Reaim bullet";
            else if(cause=="accel") label="Accel bullet";
            else if(cause=="blade") label="Blade";
            else if(cause=="trail") label="Laser trail";
            else if(cause=="laser") label="Laser";
            else if(cause=="body") label="Body";
            else label="Unknown";
        }
        std::string out=label;
        if(hasDecision) out+=" (safe "+std::to_string(safeFrames)+")";
        if(!card.empty()) {
            out+=' '+card;
            if(card=="Laevateinn" && phase>=0) out+=" p"+std::to_string(phase);
        } else if(frame>0) {
            out+=" f="+std::to_string(frame);
        }
        return out;
    }
};
inline std::string timestampName(const SYSTEMTIME& st) {
    char buf[64]{};
    std::snprintf(buf,sizeof(buf),"death_%04u%02u%02u_%02u%02u%02u_%03u.txt",
                  st.wYear,st.wMonth,st.wDay,st.wHour,st.wMinute,st.wSecond,st.wMilliseconds);
    return buf;
}
inline void pruneOld(const std::filesystem::path& folder,size_t maxFiles) {
    std::error_code ec;
    std::vector<std::filesystem::directory_entry> files;
    for(const auto& entry:std::filesystem::directory_iterator(folder,ec)) {
        if(ec || !entry.is_regular_file(ec)) continue;
        auto name=entry.path().filename().string();
        if(name.starts_with("death_") && name.ends_with(".txt")) files.push_back(entry);
    }
    if(files.size()<=maxFiles) return;
    std::sort(files.begin(),files.end(),[](const auto& a,const auto& b){
        return a.path().filename().string()<b.path().filename().string();
    });
    const size_t removeCount=files.size()-maxFiles;
    for(size_t i=0;i<removeCount;++i) {
        std::error_code rm;
        std::filesystem::remove(files[i].path(),rm);
    }
}
class Recorder {
public:
    static constexpr size_t capacity=300; // ~5s at 60fps
private:
    std::array<FrameRecord,capacity> ring{};
    size_t head=0, count=0;
    uint32_t lastFrame=std::numeric_limits<uint32_t>::max();
public:
    void reset() { head=0; count=0; lastFrame=std::numeric_limits<uint32_t>::max(); }
    size_t size() const { return count; }
    const FrameRecord* latest() const {
        if(!count) return nullptr;
        return &ring[(head+capacity-1)%capacity];
    }
    const FrameRecord& atChronological(size_t index) const {
        size_t start=(head+capacity-count)%capacity;
        return ring[(start+index)%capacity];
    }
    void record(uint32_t frame,int scene,int spell,int difficulty,int power,int bombs,unsigned playerState,
                bool dialogue,Vec player,float fast,float slow,float radius,
                bool autoMove,Direction dir,bool focus,int safeFrames,float margin,uint32_t decisionUs,
                const std::string& spellKey,const std::string& cardName,int extraPhase,
                const std::string& objective,std::optional<Vec> target,
                const std::vector<Enemy>& enemies,const std::vector<Bullet>& bullets,const std::vector<Laser>& lasers) {
        if(frame==lastFrame) return;
        lastFrame=frame;
        auto& slot=ring[head];
        slot.frame=frame; slot.scene=scene; slot.spell=spell; slot.difficulty=difficulty;
        slot.power=power; slot.bombs=bombs; slot.playerState=playerState; slot.dialogue=dialogue;
        slot.player=player; slot.fast=fast; slot.slow=slow; slot.radius=radius;
        slot.autoMove=autoMove; slot.dir=dir; slot.focus=focus; slot.safeFrames=safeFrames;
        slot.margin=margin; slot.decisionUs=decisionUs;
        slot.spellKey=spellKey; slot.cardName=cardName; slot.extraPhase=extraPhase; slot.objective=objective;
        slot.hasTarget=target.has_value(); slot.target=target.value_or(Vec{});
        slot.enemies=enemies;
        slot.lasers=lasers;
        slot.bullets.resize(bullets.size());
        for(size_t i=0;i<bullets.size();++i) {
            const auto& b=bullets[i];
            slot.bullets[i]={b.p,b.v,b.radius,b.age,b.state,b.exFlags};
        }
        head=(head+1)%capacity;
        if(count<capacity) ++count;
    }
    HitSummary classify(Vec curPlayer,float radius,const std::vector<Enemy>& enemies,
                        const std::vector<Bullet>& bullets,const std::vector<Laser>& lasers,
                        uint32_t frame,const std::string& cardName,int extraPhase) const {
        HitSummary hit;
        hit.frame=frame;
        hit.card=cardName;
        hit.phase=extraPhase;
        Vec prevPlayer=curPlayer;
        if(const auto* prev=latest()) {
            prevPlayer=prev->player;
            hit.hasDecision=prev->autoMove;
            hit.safeFrames=prev->safeFrames;
            if(hit.card.empty()) { hit.card=prev->cardName; hit.phase=prev->extraPhase; }
        }
        auto checkLasers=[&](const std::vector<Laser>& list) -> const char* {
            for(const auto& l:list) if(l.phase==1) {
                auto [a,b]=laserSegment(l,0);
                if(segmentDistance(a,b,prevPlayer,curPlayer)<=radius+l.width*.25f+1.5f) {
                    if(l.duration>0 && l.duration<=8) return "trail";
                    if(l.width>=20 && l.end-l.start>220) return "blade";
                    return "laser";
                }
            }
            return nullptr;
        };
        if(const char* c=checkLasers(lasers)) { hit.cause=c; return hit; }
        for(const auto& e:enemies) if(e.collidable && e.life>0 &&
            std::abs(e.p.x-curPlayer.x)<=e.size.x/3.f+radius+1.f &&
            std::abs(e.p.y-curPlayer.y)<=e.size.y/3.f+radius+1.f) {
            hit.cause="body"; return hit;
        }
        auto checkBullets=[&](const std::vector<Bullet>& list) -> const char* {
            float best=1e9f; const char* bestKind=nullptr;
            for(const auto& b:list) if(b.state==1) {
                Vec end{b.p.x+b.v.x,b.p.y+b.v.y};
                float d=pointSegmentDistance({},subtract(b.p,prevPlayer),subtract(end,curPlayer))-b.radius-radius;
                if(d<=1.5f && d<best) {
                    best=d;
                    if(b.exFlags&0x0080u) bestKind="reaim";
                    else if(b.exFlags&0x0010u) bestKind="accel";
                    else bestKind="bullet";
                }
            }
            return bestKind;
        };
        if(const char* c=checkBullets(bullets)) { hit.cause=c; return hit; }
        if(const auto* prev=latest()) {
            if(const char* c=checkLasers(prev->lasers)) { hit.cause=c; return hit; }
            for(const auto& e:prev->enemies) if(e.collidable && e.life>0 &&
                std::abs(e.p.x-curPlayer.x)<=e.size.x/3.f+radius+1.5f &&
                std::abs(e.p.y-curPlayer.y)<=e.size.y/3.f+radius+1.5f) {
                hit.cause="body"; return hit;
            }
            float best=1e9f; const char* bestKind=nullptr;
            for(const auto& b:prev->bullets) if(b.state==1) {
                Vec end{b.p.x+b.v.x,b.p.y+b.v.y};
                float d=pointSegmentDistance({},subtract(b.p,prevPlayer),subtract(end,curPlayer))-b.radius-radius;
                if(d<=2.f && d<best) {
                    best=d;
                    if(b.exFlags&0x0080u) bestKind="reaim";
                    else if(b.exFlags&0x0010u) bestKind="accel";
                    else bestKind="bullet";
                }
            }
            if(bestKind) { hit.cause=bestKind; return hit; }
        }
        return hit;
    }
    std::filesystem::path flush(const std::filesystem::path& folder,const std::string& header,
                                const HitSummary& hit,size_t maxFiles=20) const {
        if(folder.empty() || !count) return {};
        std::error_code ec;
        std::filesystem::create_directories(folder,ec);
        SYSTEMTIME st{};
        GetLocalTime(&st);
        auto path=folder/timestampName(st);
        std::ofstream out(path,std::ios::trunc);
        if(!out) return {};
        out<<"# "<<header<<'\n';
        out<<"# HIT cause="<<hit.cause<<" frame="<<hit.frame<<" hasDecision="<<hit.hasDecision
           <<" safe="<<hit.safeFrames<<" card="<<(hit.card.empty() ? "none":hit.card)
           <<" phase="<<hit.phase<<" frames="<<count<<'\n';
        for(size_t i=0;i<count;++i) {
            const auto& r=atChronological(i);
            out<<"T "<<r.frame<<' '<<r.scene<<' '<<r.spell<<' '<<r.playerState
               <<' '<<r.player.x<<' '<<r.player.y<<' '<<r.bombs<<' '<<r.extraPhase
               <<' '<<(r.hasTarget ? r.target.x:0.f)<<' '<<(r.hasTarget ? r.target.y:0.f)<<'\n';
            out<<"D "<<r.autoMove<<' '<<r.objective<<' '<<r.dir.x<<' '<<r.dir.y
               <<' '<<r.focus<<' '<<r.safeFrames<<' '<<r.margin<<' '<<r.decisionUs
               <<' '<<r.difficulty<<' '<<r.power<<' '<<r.dialogue<<' '<<r.spellKey<<'\n';
            for(const auto& e:r.enemies)
                out<<"E "<<e.p.x<<' '<<e.p.y<<' '<<e.life<<' '<<e.boss<<' '<<e.collidable<<' '<<e.damageable
                   <<' '<<e.size.x<<' '<<e.size.y<<' '<<e.v.x<<' '<<e.v.y<<' '<<e.itemDrop<<'\n';
            for(const auto& l:r.lasers)
                out<<"L "<<l.slot<<' '<<l.phase<<' '<<l.timer<<' '<<l.origin.x<<' '<<l.origin.y
                   <<' '<<l.angle<<' '<<l.turn<<' '<<l.width<<' '<<l.start<<' '<<l.end
                   <<' '<<l.startTime<<' '<<l.duration<<' '<<l.maxLength<<' '<<l.speed
                   <<' '<<l.drift.x<<' '<<l.drift.y<<'\n';
            for(const auto& b:r.bullets)
                out<<"B "<<b.p.x<<' '<<b.p.y<<' '<<b.v.x<<' '<<b.v.y<<' '<<b.radius
                   <<' '<<b.age<<' '<<b.state<<' '<<b.exFlags<<'\n';
        }
        out.close();
        if(!out) return {};
        pruneOld(folder,maxFiles);
        return path;
    }
};
} // namespace blackbox
