#pragma once
#include "studio_player.hpp"
#include <tuple>
namespace analysis34 {
struct Escape {
    Direction d{}; bool slow=false;
    int move=0,safe=0;
    float margin=1e6f;
    std::vector<Vec> points;
};
inline std::vector<Escape> escapes(const capture::Track& tape,int start,Vec origin,int frames) {
    std::vector<Escape> list;
    auto rank=[](const Escape& a){return std::tuple(a.safe,a.margin,-a.move);};
    for(Direction d:std::array<Direction,8>{{{-1,0},{1,0},{0,-1},{0,1},{-1,-1},{1,-1},{-1,1},{1,1}}}) {
        Escape best;
        for(bool slow:{false,true}) for(int stop:{frames,frames/2,frames/4}) {
            if(stop<1) continue;
            Escape e;e.d=d;e.slow=slow;e.move=stop;e.points.push_back(origin);
            for(int i=0;i<frames;i++) {
                auto f=tape.get(start+i);
                if(!f || f->dialogue) break;
                Vec p=e.points.back(),to=deck::advance(p,deck::buttons(i<stop?d:Direction{},slow,false),slow?f->slow:f->fast);
                if(!i && p.x==to.x && p.y==to.y) break;
                e.margin=std::min(e.margin,deck::swept(*f,p,to));
                e.points.push_back(to);
                if(e.margin<=0) break;
                ++e.safe;
            }
            if(e.points.size()>1 && (best.points.empty() || rank(e)>rank(best))) best=std::move(e);
        }
        if(!best.points.empty()) list.push_back(std::move(best));
    }
    std::stable_sort(list.begin(),list.end(),[&](auto& a,auto& b){return rank(a)>rank(b);});
    if(list.size()>5) list.resize(5);
    return list;
}
struct Fire {
    int target=0,aligned=0,idle=0,off=0,missing=0,first=-1;
};
inline Fire fire(deck::Player& p,int lo,int hi) {
    Fire result;
    for(int i=lo;i<=hi;i++) {
        auto f=p.a.tape.get(i);
        if(!f){++result.missing;continue;}
        if(f->dialogue || f->playerState==2) continue;
        bool boss=false,line=false;
        auto at=p.a.xy[i];
        for(auto& e:f->enemies) if(e.boss && e.damageable && e.life>0) {
            boss=true;
            if(e.p.y<at.y && std::abs(e.p.x-at.x)<=std::max(18.f,e.size.x*.55f)) line=true;
        }
        if(!boss) continue;
        ++result.target;
        if(!(p.track().keys[i]&replay::kShot)) ++result.idle;
        else if(line) ++result.aligned;
        else {++result.off;if(result.first<0) result.first=i;}
    }
    return result;
}
inline int contact(deck::Player& p,int near) {
    int hit=-1;
    for(int i=std::max(0,near-120);i<=std::min(p.n()-1,near+120);i++) {
        auto f=p.a.tape.get(i);
        if(!f || f->dialogue) continue;
        bool death=f->playerState==2 && (i==0 || !p.a.tape.get(i-1) || p.a.tape.get(i-1)->playerState!=2);
        if((death || (f->playerState!=2 && deck::swept(*f,p.a.xy[i],p.a.xy[i+1])<=0)) &&
            (hit<0 || std::abs(near-i)<std::abs(near-hit))) hit=i;
    }
    return hit;
}
inline std::pair<int,int> repairRange(deck::Player& p,int hit) {
    int lo=hit,hi=hit;
    auto ok=[&](int i){auto f=p.a.tape.get(i);return f && !f->dialogue;};
    while(lo>0 && hit-lo<45 && ok(lo-1) && p.a.tape.get(lo-1)->playerState!=2) --lo;
    while(hi+1<p.n() && hi-hit<14 && ok(hi+1) && p.a.tape.get(hi+1)->playerState!=3) ++hi;
    return {lo,hi};
}
struct Four {
    std::array<std::optional<replay::Replay>,4> sources;
    std::array<deck::Route,4> paths;
    std::array<int,4> index{};
    int stage=1,cursor=0;
    std::string message;
    void refresh(int n) {
        auto& r=sources[n];index[n]=-1;paths[n]={};
        if(!r) return;
        for(int i=0;i<int(r->stages.size());i++) if(r->stages[i].stageNumber==stage) {
            paths[n].rebuild(edit::expand(r->stages[i]),r->shot);
            index[n]=i;break;
        }
    }
    void set(int n,replay::Replay r) {
        for(auto& s:r.stages) if(s.totalFrames>600000) throw std::runtime_error("Zbyt długa plansza.");
        sources[n]=std::move(r);message.clear();
        auto shared=[&](int s){
            for(auto& run:sources) if(run && std::none_of(run->stages.begin(),run->stages.end(),
                [&](const auto& a){return a.stageNumber==s;})) return false;
            return true;
        };
        if(!shared(stage)) {
            for(int i=1;i<=7;i++) if(shared(i)){stage=i;break;}
            if(!shared(stage)) message="Pliki nie mają wspólnej planszy. Wybierz etap dla dostępnych tras.";
        }
        cursor=0;
        for(int i=0;i<4;i++) refresh(i);
    }
};
}
