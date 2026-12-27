#pragma once
#include "studio_training.hpp"
#include "controls.hpp"
#include <sstream>

namespace route_tuner {
namespace fs=std::filesystem;
struct Waypoint {
    Vec point{192,360};
    float minClearance=0;
    float meanClearance=0;
    int frames=0;
};
struct Metrics {
    int segments=0, passed=0, frames=0, totalFrames=0;
    float minClearance=0, avgClearance=0;
};
struct Report {
    int cardIndex=-1;
    std::string cardName;
    int filesScanned=0, matchingFiles=0, segments=0, frames=0, radius=16;
    std::vector<Waypoint> waypoints;
    Metrics baseline, tuned;
    bool valid=false;
};

inline std::vector<training::Sample> extractCardSegments(const capture::Recording& rec,std::string_view key,
                                                         size_t maxSegments=24,size_t maxLen=360) {
    std::vector<training::Sample> out;
    training::Sample cur;
    auto flush=[&] {
        if(cur.size()>=8) out.push_back(std::move(cur));
        cur.clear();
    };
    for(const auto& f:rec.frames) {
        const bool ok=f.spellKey==key && !f.dialogue && (f.playerState==0 || f.playerState==3) &&
                      f.fast>0 && f.slow>0 && f.radius>0 && finite(f.player);
        if(!ok) { flush(); continue; }
        if(!cur.empty() && f.frame!=cur.back().frame+1) flush();
        cur.push_back(f);
        if(cur.size()>=maxLen) flush();
    }
    flush();
    std::sort(out.begin(),out.end(),[](const auto& a,const auto& b){ return a.size()>b.size(); });
    if(out.size()>maxSegments) out.resize(maxSegments);
    return out;
}

inline Metrics simulate(const std::vector<training::Sample>& segments,const std::vector<Waypoint>& route,int radius) {
    Metrics m;
    m.segments=int(segments.size());
    double sumClear=0;
    bool haveMin=false;
    for(const auto& seg:segments) {
        if(seg.empty()) continue;
        m.totalFrames+=int(seg.size());
        Vec p=seg.front().player;
        AutoPilot bot;
        size_t cursor=0;
        float segMin=1e6f;
        int survived=0;
        for(const auto& f:seg) {
            if(!route.empty()) {
                cursor=std::min(cursor,route.size()-1);
                if(cursor+1<route.size() && std::hypot(route[cursor].point.x-p.x,route[cursor].point.y-p.y)<=radius)
                    ++cursor;
                bot.preferredPoint=route[cursor].point;
            } else {
                bot.preferredPoint.reset();
            }
            auto s=blackbox_player::toState(f);
            s.player=p;
            const double now=double(f.frame)/60.0;
            auto decision=bot.decide(s,obstacles(s.bullets,s.enemies),now,true,false,false,false,false,true);
            auto mask=deck::buttons(decision.direction,decision.focus,bot.entry.canFire(s,now,true));
            auto to=deck::advance(p,mask,decision.focus ? f.slow:f.fast);
            float d=deck::swept(f,p,to);
            segMin=std::min(segMin,d);
            if(d<=0.f) break;
            p=to;
            ++survived;
        }
        m.frames+=survived;
        if(survived==int(seg.size())) ++m.passed;
        if(segMin<1e5f) {
            sumClear+=segMin;
            m.minClearance=haveMin ? std::min(m.minClearance,segMin):segMin;
            haveMin=true;
        }
    }
    if(m.segments>0) m.avgClearance=float(sumClear/m.segments);
    return m;
}

inline Report analyzeSegments(int cardIndex,const std::vector<training::Sample>& segments) {
    Report rep;
    if(cardIndex<0 || cardIndex>=int(extraProfiles.size())) return rep;
    rep.cardIndex=cardIndex;
    rep.cardName=std::string(extraProfiles[size_t(cardIndex)].name);
    rep.segments=int(segments.size());
    size_t maxLen=0;
    for(const auto& seg:segments) { rep.frames+=int(seg.size()); maxLen=std::max(maxLen,seg.size()); }
    if(segments.empty() || maxLen<8) return rep;

    const int slices=std::clamp(int(maxLen/45),3,12);
    std::vector<Waypoint> route;
    route.reserve(size_t(slices));
    Vec prev{192,360};
    bool havePrev=false;
    for(int s=0;s<slices;++s) {
        const size_t lo=size_t(double(s)*double(maxLen)/slices);
        const size_t hi=std::max(lo+1,size_t(double(s+1)*double(maxLen)/slices));
        std::vector<const capture::Frame*> sliceFrames;
        for(const auto& seg:segments)
            for(size_t i=lo;i<std::min(hi,seg.size());++i)
                sliceFrames.push_back(&seg[i]);
        if(sliceFrames.empty()) continue;
        float bestScore=-1e9f;
        Waypoint best{};
        for(int gy=0;gy<9;++gy) for(int gx=0;gx<9;++gx) {
            Vec pt{28.f+gx*41.f,44.f+gy*45.f};
            float minD=1e6f;
            double sumD=0, sumBossDx=0;
            int bossCount=0;
            for(const auto* fr:sliceFrames) {
                float d=deck::distance(pt,*fr)-fr->radius;
                minD=std::min(minD,d);
                sumD+=std::clamp(d,-40.f,60.f);
                for(const auto& e:fr->enemies) if(e.boss && e.life>0) {
                    sumBossDx+=std::abs(pt.x-e.p.x);
                    ++bossCount;
                    break;
                }
            }
            const float meanD=float(sumD/double(sliceFrames.size()));
            const float meanBossDx=bossCount ? float(sumBossDx/bossCount):0.f;
            float score=0.f;
            if(minD<0.f) score+=minD*8.f-60.f;
            else score+=std::min(minD,28.f)*2.4f;
            score+=std::min(meanD,36.f)*0.8f;
            score-=meanBossDx*0.025f;
            if(pt.x<36.f || pt.x>348.f || pt.y<52.f || pt.y>396.f) score-=8.f;
            if(havePrev) {
                float stepDist=std::hypot(pt.x-prev.x,pt.y-prev.y);
                if(stepDist>70.f) score-=(stepDist-70.f)*0.07f;
            }
            if(score>bestScore) {
                bestScore=score;
                best={pt,minD<1e5f ? minD:0.f,meanD,int(sliceFrames.size())};
            }
        }
        route.push_back(best);
        prev=best.point;
        havePrev=true;
    }
    if(route.empty()) return rep;
    double avgMin=0;
    for(const auto& wp:route) avgMin+=std::max(0.f,wp.minClearance);
    avgMin/=double(route.size());
    rep.radius=std::clamp(int(std::round(avgMin*0.45)),12,24);
    rep.waypoints=std::move(route);
    rep.baseline=simulate(segments,{},rep.radius);
    rep.tuned=simulate(segments,rep.waypoints,rep.radius);
    rep.valid=true;
    return rep;
}

inline void saveToIni(const fs::path& iniPath,const Report& r) {
    if(!r.valid || r.cardIndex<0 || r.cardIndex>=int(extraProfiles.size()) || r.waypoints.empty())
        throw std::runtime_error("Brak gotowej trasy do zapisu.");
    fs::create_directories(iniPath.parent_path());
    std::wostringstream out;
    out<<1<<L' '<<std::clamp(r.radius,4,48);
    const size_t limit=std::min<size_t>(32,r.waypoints.size());
    for(size_t i=0;i<limit;++i) {
        int x=int(std::round(std::clamp(r.waypoints[i].point.x,8.f,376.f)));
        int y=int(std::round(std::clamp(r.waypoints[i].point.y,16.f,432.f)));
        out<<L' '<<x<<L' '<<y;
    }
    const auto key=L"Route"+std::to_wstring(r.cardIndex);
    if(!WritePrivateProfileStringW(L"Extra",key.c_str(),out.str().c_str(),iniPath.c_str()))
        throw std::runtime_error("Nie można zapisać trasy do settings.ini.");
}

class Job {
    std::mutex guard;
    Report result;
    std::string error;
    std::jthread worker;
    void run(std::stop_token token,int cardIndex,std::vector<fs::path> files,
             std::shared_ptr<const capture::Recording> extraRec) {
        try {
            const auto key=extraProfiles.at(size_t(cardIndex)).key;
            std::vector<training::Sample> segments;
            int scanned=0, matching=0;
            auto absorb=[&](const capture::Recording& rec) {
                auto found=extractCardSegments(rec,key);
                if(!found.empty()) {
                    ++matching;
                    for(auto& seg:found) {
                        segments.push_back(std::move(seg));
                        if(segments.size()>=24) break;
                    }
                }
            };
            if(extraRec) { ++scanned; absorb(*extraRec); }
            for(const auto& path:files) {
                if(token.stop_requested()) { live=0; return; }
                ++scanned;
                done=scanned;
                try {
                    auto rec=capture::read(path,7);
                    if(rec) absorb(*rec);
                } catch(const std::exception&) {}
                if(segments.size()>=24) break;
            }
            if(token.stop_requested()) { live=0; return; }
            auto rep=analyzeSegments(cardIndex,segments);
            rep.filesScanned=scanned;
            rep.matchingFiles=matching;
            std::lock_guard lock(guard);
            result=std::move(rep);
        } catch(const std::exception& e) {
            std::lock_guard lock(guard);
            error=e.what();
        }
        live=0;
    }
public:
    int total=0;
    std::atomic_int done{0}, live{0};
    void cancel() { if(worker.joinable()) worker.request_stop(); }
    void wait() { if(worker.joinable()) worker.join(); }
    ~Job() { cancel(); wait(); }
    Report snapshot() { std::lock_guard lock(guard); return result; }
    std::string failure() { std::lock_guard lock(guard); return error; }
    void start(int cardIndex,const fs::path& recordingsDir,std::shared_ptr<const capture::Recording> extraRec={}) {
        if(live) return;
        wait();
        {
            std::lock_guard lock(guard);
            result={};
            error.clear();
        }
        std::vector<fs::path> files;
        std::error_code ec;
        for(const auto& entry:fs::directory_iterator(recordingsDir,ec)) {
            if(!entry.is_regular_file(ec)) continue;
            auto ext=entry.path().extension().wstring();
            std::transform(ext.begin(),ext.end(),ext.begin(),::towlower);
            if(ext==L".srec") files.push_back(entry.path());
        }
        std::sort(files.begin(),files.end());
        total=int(files.size())+(extraRec ? 1:0);
        done=0;
        live=1;
        worker=std::jthread([this,cardIndex,files=std::move(files),extraRec](std::stop_token token){
            run(token,cardIndex,files,extraRec);
        });
    }
};
} // namespace route_tuner
