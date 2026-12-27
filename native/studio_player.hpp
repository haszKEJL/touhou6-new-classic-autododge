#pragma once
#include "studio_capture.hpp"
#include <map>

namespace deck {
using namespace replay;
using capture::Frame;
namespace fs=std::filesystem;
inline Direction dir(uint32_t m){return {detail::dirAxisX(m),detail::dirAxisY(m)};}
inline uint32_t buttons(Direction d,bool focus,bool shoot) {
    return (d.x<0?kLeft:d.x>0?kRight:0)|(d.y<0?kUp:d.y>0?kDown:0)|
        (focus?kFocus:0)|(shoot?kShot:0);
}
inline Vec advance(Vec p,uint32_t m,float speed) {
    Vec v=velocity(dir(m),speed);
    return {std::clamp(p.x+v.x,8.f,376.f),std::clamp(p.y+v.y,16.f,432.f)};
}
struct Route {
    std::vector<Vec> xy;
    capture::Track tape;
    int firstChange=-1;
    float fast=4;
    void step(int f,uint32_t m,bool follow) {
        auto actual=tape.get(f);
        auto next=advance(xy[f],m,actual ? ((m&kFocus)?actual->slow:actual->fast):(m&kFocus)?fast*.5f:fast);
        if(follow) if(auto a=tape.get(f+1)) next=a->player;
        xy[f+1]=next;
    }
    void rebuild(const edit::Keys& k,int shot,int changed=-1) {
        fast=shot>=2 ? 5.f:4.f;
        firstChange=changed;
        xy.assign(k.size()+1,Vec{192,384});
        if(auto a=tape.get(0)) xy.front()=a->player;
        for(int i=0;i<int(k.size());++i) step(i,k[i],changed<0 || i<changed);
    }
    bool measured(int f) const {return (firstChange<0 || f<=firstChange) && tape.get(f);}
};
struct Impact {
    int index=-1,object=-1,matches=0;
    char type='?';
    float distance=1e6f,speed=0;
    unsigned flags=0;
};
inline float boxDistance(Vec at,const Enemy& e) {
    float x=std::abs(e.p.x-at.x)-e.size.x/3.f,y=std::abs(e.p.y-at.y)-e.size.y/3.f;
    return std::hypot(std::max(x,0.f),std::max(y,0.f))+std::min(std::max(x,y),0.f);
}
inline float distance(Vec at,const Frame& f) {
    float d=1e6f;
    for(auto& b:f.bullets) if(b.state==1) d=std::min(d,std::hypot(at.x-b.p.x,at.y-b.p.y)-b.radius);
    for(auto& l:f.lasers) if(l.phase==1) {
        auto [a,b]=laserSegment(l,0);d=std::min(d,pointSegmentDistance(at,a,b)-l.width*.25f);
    }
    for(auto& e:f.enemies) if(e.collidable && e.life>0) d=std::min(d,boxDistance(at,e));
    return d;
}
// A dump contains geometry and a category, not an engine collision ID.
inline Impact impact(const capture::Recording& r) {
    if(r.empty() || !r.hit.frame) return {};
    const auto& c=r.hit.cause;
    auto last=int(r.frames.size())-1;
    for(int i=last;i>=std::max(0,last-1);--i) {
        const auto& f=r.frames[i];
        if(f.frame>r.hit.frame || r.hit.frame-f.frame>3) continue;
        Vec p=r.frames.back().player;
        Vec old=i==last && i>0 ? r.frames[i-1].player:f.player;
        Impact h;
        auto consider=[&](char t,int idx,float d,float speed,unsigned flags) {
            if(d>2.f) return;
            ++h.matches;
            if(d<h.distance) h={i,idx,h.matches,t,d,speed,flags};
        };
        for(int j=0;j<int(f.bullets.size());++j) {
            const auto& b=f.bullets[j];
            if(b.state!=1 || (c!="unknown" && c!="bullet" && c!="reaim" && c!="accel")) continue;
            if((c=="reaim" && !(b.exFlags&128)) || (c=="accel" && !(b.exFlags&16))) continue;
            Vec after{b.p.x+b.v.x,b.p.y+b.v.y};
            float d=pointSegmentDistance({},subtract(b.p,old),subtract(after,p))-b.radius-f.radius;
            consider('B',j,d,std::hypot(b.v.x,b.v.y),b.exFlags);
        }
        for(int j=0;j<int(f.lasers.size());++j) {
            auto& l=f.lasers[j]; if(l.phase!=1 || (c!="unknown" && c!="blade" && c!="trail" && c!="laser")) continue;
            auto [a,b]=laserSegment(l,0);
            consider('L',j,segmentDistance(a,b,old,p)-l.width*.25f-f.radius,l.speed,unsigned(l.phase));
        }
        for(int j=0;j<int(f.enemies.size());++j) {
            auto& e=f.enemies[j]; if(!e.collidable || e.life<=0 || (c!="unknown" && c!="body")) continue;
            consider('E',j,boxDistance(p,e)-f.radius,std::hypot(e.v.x,e.v.y),unsigned(e.boss)+2+4*unsigned(e.damageable));
        }
        if(h.object>=0) return h;
    }
    return {};
}
inline int firstUnsafe(const capture::Recording& r) {
    for(int i=0;i<int(r.frames.size());++i) {
        auto& f=r.frames[i];
        if(f.autoMove && f.safeFrames==0) return i;
    }
    for(int i=0;i<int(r.recomputed.size());++i)
        if(r.recomputed[i].valid && !r.recomputed[i].safeFrames) return i;
    return -1;
}
inline int phaseJump(const capture::Recording& r,int from,int step) {
    for(int i=from+step;i>=0 && i<int(r.frames.size());i+=step)
        if(i==0 || capture::change(r.frames[i-1],r.frames[i])) return i;
    return from;
}
inline uint32_t botKeys(AutoPilot& bot,const Frame& fr,Vec p,navigation::Decision& route,float pad=0) {
    auto s=blackbox_player::toState(fr);
    s.player=p; s.radius+=pad;
    const auto now=double(fr.frame)/60.;
    route=bot.decide(s,obstacles(s.bullets,s.enemies),now,true,false,false,true,false,true);
    return buttons(route.direction,route.focus,bot.entry.canFire(s,now,true));
}

inline float swept(const Frame& f,Vec a,Vec b) {
    float d=std::min(distance(b,f)-f.radius,laserClearance(a,b,f.radius,f.lasers,0));
    for(auto& shot:f.bullets) if(shot.state==1) {
        Vec end{shot.p.x+shot.v.x,shot.p.y+shot.v.y};
        d=std::min(d,pointSegmentDistance({},subtract(shot.p,a),subtract(end,b))-shot.radius-f.radius);
    }
    return d;
}
struct Branch {
    std::string id,parent;
    int stage=0,frame=0;
    int64_t score=-1;
    fs::path file;
};
struct Tree {
    fs::path folder;
    std::vector<Branch> nodes;
    std::string current="root";
    void scan(const Replay& r,const fs::path& base) {
        if(base.empty() || r.stages.empty()) return;
        folder=base/"Branches"/(r.filePath.stem().wstring()+L"_"+std::to_wstring(r.totalScore)+L"_"+std::to_wstring(r.stages.front().rngSeed));
        nodes.clear(); current="root";
        std::error_code ec;
        for(auto& item:fs::directory_iterator(folder,ec)) {
            if(item.path().extension()!=L".node" || !item.is_regular_file(ec)) continue;
            Branch b;
            std::ifstream in(item.path());
            if(!(in>>b.id>>b.parent>>b.stage>>b.frame) || b.id.size()>44 || b.id.find_first_not_of("0123456789_")!=std::string::npos ||
               b.stage<1 || b.stage>7 || b.frame<0 || b.frame>=600000) continue;
            b.file=folder/(b.id+".rpy");
            if(!fs::is_regular_file(b.file,ec)) continue;
            int64_t score;
            if(std::ifstream(folder/(b.id+".score"))>>score && score>=0 && score<=UINT32_MAX) b.score=score;
            nodes.push_back(std::move(b));
        }
        std::sort(nodes.begin(),nodes.end(),[](auto& a,auto& b){return a.id<b.id;});
    }
    fs::path fork(edit::Document& d,const Replay& r,int stage,int frame) {
        if(folder.empty()) throw std::runtime_error("Nie wybrano katalogu wariantów.");
        FILETIME ft; GetSystemTimeAsFileTime(&ft);
        auto id=std::to_string((uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime);
        auto p=edit::writeUnique(folder,id,L".rpy",d.encode(r));
        id=p.stem().string();
        auto info=id+" "+current+" "+std::to_string(stage)+" "+std::to_string(frame)+"\n";
        edit::writeUnique(folder,id,L".node",{info.begin(),info.end()});
        nodes.push_back({id,current,stage,frame,-1,p});
        current=id; d.unsaved=false;
        return p;
    }
    void result(size_t index,const Replay& scored) {
        auto& b=nodes.at(index);
        auto copy=parseFile(b.file);
        if(scored.stages.size()!=copy.stages.size() || scored.shot!=copy.shot || scored.difficultyOrSpell!=copy.difficultyOrSpell ||
           scored.mode!=copy.mode || scored.totalScore==copy.totalScore)
            throw std::runtime_error("Potrzebny nowy wynik tego samego przebiegu, bez odziedziczonego wyniku.");
        for(size_t i=0;i<copy.stages.size();++i)
            if(scored.stages[i].stageNumber!=copy.stages[i].stageNumber ||
               scored.stages[i].rngSeed!=copy.stages[i].rngSeed || edit::expand(scored.stages[i])!=edit::expand(copy.stages[i]))
                throw std::runtime_error("Klawisze, plansza lub ziarno przebiegu nie są zgodne.");
        auto text=std::to_string(scored.totalScore);
        edit::writeUnique(folder,b.id,L".score",{text.begin(),text.end()});
        b.score=scored.totalScore;
    }
};

struct Player {
    edit::Document doc;
    Tree tree;
    Route a,b;
    std::array<capture::Track,8> tapes,ghostTapes;
    int idx=0,f=0,lo=0,hi=0,tempo=2,width=120,start=0,panel=0;
    int take=0,forkAt=-1,contact=-1;
    uint32_t liveKeys=0;
    edit::Stats liveStats;
    std::vector<edit::Event> events;
    float accum=0;
    bool loop=false;
    bool playing=false,follow=true,grid=true,poc=true,hits=true,heat=false,bot=false,ghost=true;
    std::optional<edit::Stroke> stroke;
    std::string message;
    edit::Keys before;
    AutoPilot pilot;
    navigation::Decision decision;
    int predicted=-1;
    uint32_t choice=0;
    float marginPad=0,weight=1;
    static constexpr float speeds[5]={.25f,.5f,1.f,2.f,4.f};
    edit::Track& track(){return doc.tracks.at(idx);}
    int n(){return int(track().keys.size());}
    void rebuild(const Replay& r,const Replay* other) {
        int stage=track().number;
        a.tape=tapes[stage];
        events=track().stats.events;
        if(a.tape.rec) {
            auto& frames=a.tape.rec->frames;
            for(size_t i=1;i<frames.size();++i) {
                auto& now=frames[i];auto& prev=frames[i-1];
                int at=int(now.frame)+a.tape.offset;
                if(at<0 || at>=n()) continue;
                if(now.playerState==2 && prev.playerState!=2)
                    events.push_back({at,now.frame==prev.frame+1 ? "Miss (REC)":"Miss (luka REC)"});
                if(capture::change(prev,now)) events.push_back({at,capture::label(now)+"  p"+std::to_string(now.extraPhase)});
            }
            std::stable_sort(events.begin(),events.end(),[](auto& lhs,auto& rhs){return lhs.frame<rhs.frame;});
        }
        a.rebuild(track().keys,r.shot,track().firstChange);
        b={};
        if(other) for(auto& st:other->stages) if(st.stageNumber==stage) {
            b.tape=ghostTapes[stage]; b.rebuild(edit::expand(st),other->shot); break;
        }
        predicted=-1; pilot={}; pilot.turnWeight=weight;
    }
    void select(int i,const Replay& r,const Replay* other) {
        idx=i; f=start=lo=0; hi=std::max(0,n()-1); accum=0; forkAt=-1;
        take=0; contact=-1; playing=false; follow=true; stroke.reset(); before.clear();message.clear();
        rebuild(r,other);
    }
    void init(const Replay& r,Source src,const Replay* other,const fs::path& dir) {
        doc.init(r,std::move(src));
        tree.scan(r,dir);
        select(0,r,other);
    }
    void restore(const Replay& root,const Replay* other,const Branch* branch) {
        auto input=branch ? parseFile(branch->file):root;
        if(input.stages.size()!=root.stages.size()) throw std::runtime_error("Niezgodny wariant.");
        for(size_t i=0;i<input.stages.size();++i)
            if(input.stages[i].stageNumber!=root.stages[i].stageNumber || input.stages[i].totalFrames!=root.stages[i].totalFrames)
                throw std::runtime_error("Niezgodna długość wariantu.");
        int sel=0;
        for(size_t i=0;i<doc.tracks.size();++i) {
            auto& t=doc.tracks[i]; t.keys=edit::expand(input.stages[i]); t.refresh();
            if(branch && t.number==branch->stage) sel=int(i);
        }
        std::snprintf(doc.name,sizeof(doc.name),"%.8s",input.playerName.c_str());
        std::snprintf(doc.date,sizeof(doc.date),"%.8s",input.date.c_str());
        doc.past.clear(); doc.future.clear(); ++doc.serial; doc.unsaved=false;
        tree.current=branch ? branch->id:"root";
        select(sel,root,other); seek(branch?branch->frame:0);
    }
    void seek(int to) {f=std::clamp(to,0,std::max(0,n()-1));playing=false;accum=0;follow=true;}
    void toggle() {
        if(loop && (f<lo || f>=hi)) f=lo;
        else if(!loop && f+1>=n()) f=0;
        playing=!playing; accum=0; follow=true;
    }
    void predict() {
        if(predicted==f) return;
        auto fr=a.tape.get(f);
        if(!fr) {predicted=-1;return;}
        if(predicted!=f-1 || predicted<0) {pilot={};pilot.turnWeight=weight;}
        choice=botKeys(pilot,*fr,a.xy[f],decision,marginPad);
        predicted=f;
    }
    void beginTake(int mode) {
        if(mode==2 && !a.tape.get(f)) {message="Do sterowania botem podłącz SREC lub ślad z tej klatki.";return;}
        forkAt=f; take=mode; before=track().keys;
        contact=-1; liveKeys=0;liveStats={};
        stroke.reset(); playing=follow=true; accum=0; predicted=-1; message.clear();
        a.firstChange=a.firstChange>=0 ? std::min(a.firstChange,f):f;
    }
    void endTake(const Replay& r,const Replay* other) {
        if(take) {doc.commit(idx,std::move(before));take=0;rebuild(r,other);}
        playing=false; accum=0;
    }
    void tick(float dt,uint32_t mask,const Replay& r,const Replay* other) {
        if(!playing || !n()) return;
        accum+=std::clamp(dt,0.f,.25f)*60*speeds[tempo];
        while(playing && accum>=1) {
            --accum;
            if(take) {
                if(take==2) {
                    predict();
                    if(predicted!=f) {message="Brakuje klatki w nagraniu. Bot zatrzymany.";endTake(r,other);break;}
                    mask=choice;
                }
                auto& key=track().keys[f];
                key=(key&~edit::padMask)|(mask&edit::padMask);
                a.step(f,key,false);
                liveKeys=key;
                if(contact<0) if(auto fr=a.tape.get(f))
                    if(swept(*fr,a.xy[f],a.xy[f+1])<=0) contact=f;
            }
            if(loop && !take && (f>=hi || f<lo)) f=lo;
            else if(f+1<n()) ++f;
            else {endTake(r,other);break;}
        }
        if(take) {
            auto& k=track().keys;
            int first=std::max(0,f-3600),change=std::max(0,first-3);
            uint32_t prev=change?k[change-1]:0;
            liveStats={};
            for(int i=change;i<f;++i) {
                auto u=dir(prev),v=dir(k[i]);
                if(i>=first) {
                    ++liveStats.frames;
                    liveStats.actions+=std::popcount(k[i]&~prev&edit::padMask);
                    liveStats.shift+=int((k[i]&kFocus)!=0);
                    liveStats.turns+=(u.x*v.x<0 || u.y*v.y<0) && i-change<=2;
                }
                if(u!=v) change=i;
                prev=k[i];
            }
        }
    }
};
} // namespace deck
