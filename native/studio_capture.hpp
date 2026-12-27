#pragma once
#include "game_reader.hpp"
#include "blackbox_player.hpp"
#include "replay_edit.hpp"
#include <atomic>
#include <mutex>
#include <deque>
#include <thread>
#include <memory>

namespace capture {
namespace fs=std::filesystem;
using Frame=blackbox::FrameRecord;
using Recording=blackbox_player::Recording;
struct Card {
    int start=0,end=0,id=-1,phase=0,misses=0;
    bool partial=false;
    std::string name;
};
inline std::string storyCard(int stage,const Frame& f) {
    constexpr std::string_view prefix="ST_ECLDATA";
    auto key=std::string_view(f.spellKey);
    std::string suffix;
    if(key.starts_with(prefix) && key.size()>prefix.size()+1 && key[prefix.size()+1]=='_') {
        int n=key[prefix.size()]-'0';
        if(n>=1 && n<=6) {
            stage=n;
            auto tag=key.substr(prefix.size()+2);
            if(tag.size()<=40 && tag.find_first_not_of("SUB0123456789_")==std::string_view::npos)
                suffix=" / "+std::string(tag);
        }
    }
    if(stage<1 || stage>6 || f.spell<0) return {};
    return "Stage "+std::to_string(stage)+" / #"+std::to_string(f.spell)+suffix;
}
inline std::string label(const Frame& f) {
    if(!f.cardName.empty()) return f.cardName;
    if(auto name=storyCard(0,f);!name.empty()) return name;
    if(!f.spellKey.empty()) return f.spellKey;
    if(f.spell>=0) return "Spell #"+std::to_string(f.spell);
    return f.dialogue ? "Dialog":"Stage";
}
inline bool change(const Frame& a,const Frame& b) {
    return a.spell!=b.spell || a.extraPhase!=b.extraPhase || a.spellKey!=b.spellKey ||
           a.dialogue!=b.dialogue || a.frame>b.frame;
}
inline std::vector<Card> analyze(const Recording& r) {
    std::vector<Card> out;
    for(size_t i=0;i<r.frames.size();++i) {
        auto& f=r.frames[i];
        if(!i || change(r.frames[i-1],f)) {
            if(i && r.frames[i-1].frame<f.frame) {
                if(r.frames[i-1].frame+1!=f.frame) out.back().partial=true;
                out.back().end=int(f.frame);
            }
            out.push_back({int(f.frame),int(f.frame)+1,f.spell,f.extraPhase,0,i==0,label(f)});
        }
        auto& c=out.back();
        c.end=int(f.frame)+1;
        if(i && r.frames[i-1].frame+1!=f.frame) c.partial=true;
        if(i && f.playerState==2 && r.frames[i-1].playerState!=2) ++c.misses;
    }
    if(!out.empty()) out.back().partial=true;
    return out;
}
struct Track {
    std::shared_ptr<const Recording> rec;
    std::vector<std::shared_ptr<const Recording>> runs;
    int selected=0;
    std::vector<Card> cards;
    int offset=0; // source frame + offset = input timeline frame
    const Frame* get(int f) const {
        if(!rec || f<offset) return nullptr;
        auto& v=rec->frames;
        auto it=std::lower_bound(v.begin(),v.end(),uint32_t(f-offset),[](const auto& a,uint32_t b){return a.frame<b;});
        return it!=v.end() && it->frame==uint32_t(f-offset) ? &*it:nullptr;
    }
    void attach(std::shared_ptr<const Recording> r) {
        if(!r || r->empty()) throw std::runtime_error("Brak klatek w pliku.");
        for(size_t i=0;i<r->frames.size();++i) {
            if(r->frames[i].frame>10000000 || (i && r->frames[i].frame<=r->frames[i-1].frame))
                throw std::runtime_error("Wybierz zapis jednej planszy z rosnącymi numerami klatek.");
        }
        cards=analyze(*r);
        rec=std::move(r); offset=0;
    }
    void select(int run) {
        attach(runs.at(run)); selected=run;
    }
    // A trace may contain attempts separated by a menu or a frame counter reset.
    void importRuns(std::shared_ptr<Recording> r) {
        if(!r || r->empty()) throw std::runtime_error("Brak klatek w pliku.");
        Track next;
        std::shared_ptr<Recording> part;
        int longest=0;
        for(auto& f:r->frames) {
            if(f.scene!=2) {part.reset();continue;}
            if(!part || f.frame<=part->frames.back().frame) {
                if(next.runs.size()>=2048) throw std::runtime_error("Zbyt wiele zmian planszy w śladzie.");
                part=std::make_shared<Recording>();
                part->fileName=r->fileName;part->filePath=r->filePath;
                next.runs.push_back(part);
            }
            part->frames.push_back(std::move(f));
            if(part->frames.size()>next.runs[longest]->frames.size()) longest=int(next.runs.size()-1);
        }
        if(next.runs.empty()) throw std::runtime_error("Brak aktywnej planszy w śladzie.");
        next.select(longest);
        *this=std::move(next);
    }
};

// SREC1 is a Windows little-endian numeric stream. No addresses, image data or executable payloads.
inline constexpr uint32_t magic=0x31435253;
struct Header {
    uint32_t frame;
    Vec pos;
    float fast,slow,radius;
    int32_t spell,diff,power,bombs,phase;
    uint32_t playerState,dialog,shots,beams,enemies,keyLen;
};
struct Target { Vec p,v,size; int32_t hp,flags,drop; };
static_assert(sizeof(Header)==68 && sizeof(Target)==36 && sizeof(blackbox::CompactBullet)==28 && sizeof(Laser)==64);

struct Writer {
    std::ofstream out;
    fs::path file;
    int count=0;
    void open(const fs::path& dir,int stage) {
        auto stem=L"stage"+std::to_wstring(stage)+L"_"+std::to_wstring(GetTickCount64());
        std::vector<uint8_t> header(8);
        std::memcpy(header.data(),&magic,4);
        std::memcpy(header.data()+4,&stage,4);
        file=edit::writeUnique(dir,stem,L".srec",header);
        out.open(file,std::ios::binary|std::ios::app);
        if(!out) throw std::runtime_error("Nie można nagrać planszy.");
    }
    template<class T> void put(const T& t) { out.write(reinterpret_cast<const char*>(&t),sizeof(t)); }
    void append(const State& s,int phase) {
        Header h{s.simulationFrame,s.player,s.fast,s.slow,s.radius,s.spell,s.difficulty,s.power,s.bombs,
                 phase,s.playerState,uint32_t(s.dialogue),uint32_t(s.bullets.size()),uint32_t(s.lasers.size()),
                 uint32_t(s.enemies.size()),uint32_t(s.spellKey.size())};
        put(h); out.write(s.spellKey.data(),h.keyLen);
        for(auto& b:s.bullets) put(blackbox::CompactBullet{b.p,b.v,b.radius,b.age,b.state,b.exFlags});
        for(auto& l:s.lasers) put(l);
        for(auto& e:s.enemies) put(Target{e.p,e.v,e.size,e.life,e.boss+2*e.collidable+4*e.damageable,e.itemDrop});
        if(++count%120==0) out.flush();
        if(!out) throw std::runtime_error("Błąd zapisu nagrania.");
    }
    void finish() {
        out.close();
        if(!out) throw std::runtime_error("Niepełny zapis nagrania.");
    }
};
inline std::shared_ptr<Recording> read(const fs::path& p,int stage) {
    if(fs::file_size(p)>480ull*1024*1024) throw std::runtime_error("Limit zapisu to 480 MB na planszę.");
    auto ext=p.extension().wstring();std::transform(ext.begin(),ext.end(),ext.begin(),::towlower);
    if(ext!=L".srec") return std::make_shared<Recording>(blackbox_player::loadFile(p));
    std::ifstream in(p,std::ios::binary);
    auto take=[&](auto& t) {
        if(!in.read(reinterpret_cast<char*>(&t),sizeof(t))) throw std::runtime_error("Niepełny plik SREC.");
    };
    uint32_t m=0; int num=0;
    take(m); take(num);
    if(m!=magic || num!=stage) throw std::runtime_error("Nieprawidłowy SREC lub inna plansza.");
    auto r=std::make_shared<Recording>(); r->filePath=p;
    auto u=p.filename().u8string(); r->fileName.assign(u.begin(),u.end());
    auto check=[](bool ok){if(!ok) throw std::runtime_error("Błędne dane klatki SREC.");};
    auto vec=[](Vec v){return finite(v) && std::abs(v.x)<1e6f && std::abs(v.y)<1e6f;};
    while(in.peek()!=EOF) {
        Header h{}; take(h);
        check(h.frame<=10000000 && h.shots<=640 && h.beams<=64 && h.enemies<=256 && h.keyLen<=128 &&
              h.fast>0 && h.fast<=10 && h.slow>0 && h.slow<=h.fast && h.radius>0 && h.radius<=10 &&
              vec(h.pos) && h.spell>=-1 && h.spell<10000 && h.power>=0 && h.power<=128 && r->frames.size()<120000);
        Frame f; f.frame=h.frame; f.scene=2; f.player=h.pos; f.playerState=h.playerState;
        f.fast=h.fast; f.slow=h.slow; f.radius=h.radius; f.power=h.power; f.difficulty=h.diff;
        f.bombs=h.bombs; f.spell=h.spell; f.extraPhase=h.phase; f.dialogue=h.dialog!=0;
        f.spellKey.resize(h.keyLen);
        check(bool(in.read(f.spellKey.data(),h.keyLen)));
        if(auto prof=extraProfile(f.spellKey)) f.cardName=prof->name;
        else f.cardName=storyCard(num,f);
        f.bullets.resize(h.shots); f.lasers.resize(h.beams); f.enemies.reserve(h.enemies);
        for(auto& b:f.bullets) {
            take(b);
            check(vec(b.p) && vec(b.v) && b.radius>0 && b.radius<=128 && b.age>=-1 && b.age<=1000000 && b.state<=4);
        }
        for(auto& l:f.lasers) {
            take(l);
            check(l.slot<64 && l.phase>=0 && l.phase<=2 && vec(l.origin) && vec(l.drift) &&
                  std::abs(l.angle)<1e6f && std::abs(l.turn)<1.f && l.width>=0 && l.width<=1024 &&
                  std::abs(l.start)<=100000 && std::abs(l.end)<=100000 && std::abs(l.speed)<=100 &&
                  l.maxLength>=0 && l.maxLength<=100000 && l.startTime>=0 && l.startTime<=10000000 &&
                  l.timer>=0 && l.timer<=10000000 && l.duration>=0 && l.duration<=10000000);
        }
        for(unsigned j=0;j<h.enemies;++j) {
            Target e{}; take(e); check(vec(e.p) && vec(e.v) && vec(e.size));
            f.enemies.push_back({e.p,e.v,e.size,e.hp,bool(e.flags&1),bool(e.flags&4),bool(e.flags&2),e.drop});
        }
        r->frames.push_back(std::move(f));
    }
    return r;
}

inline std::shared_ptr<Recording> openRecording(const fs::path& file) {
    auto ext=file.extension().wstring();std::transform(ext.begin(),ext.end(),ext.begin(),::towlower);
    int stage=0;
    if(ext==L".srec") {
        std::ifstream in(file,std::ios::binary);
        uint32_t type=0;
        if(!in.read(reinterpret_cast<char*>(&type),4) || type!=magic ||
           !in.read(reinterpret_cast<char*>(&stage),4) || stage<1 || stage>7)
            throw std::runtime_error("Nieprawidłowy nagłówek SREC.");
    }
    auto r=read(file,stage);
    if(!r || r->empty()) throw std::runtime_error("Brak klatek w pliku.");
    return r;
}
// Keep the last twenty seconds of one stage. A paused viewer holds immutable
// samples even as the acquisition thread advances or the game restarts.
struct Sample {
    State state;
    int phase;
    int number() const {return int(state.simulationFrame);}
    Frame compact() const {
        auto& s=state;
        Frame f; f.frame=s.simulationFrame; f.scene=s.scene; f.player=s.player; f.playerState=s.playerState;
        f.fast=s.fast; f.slow=s.slow; f.radius=s.radius; f.power=s.power; f.difficulty=s.difficulty;
        f.bombs=s.bombs; f.spell=s.spell; f.extraPhase=phase; f.dialogue=s.dialogue; f.spellKey=s.spellKey;
        if(auto prof=extraProfile(f.spellKey)) f.cardName=prof->name;
        f.enemies=s.enemies; f.lasers=s.lasers; f.bullets.reserve(s.bullets.size());
        for(auto& b:s.bullets) f.bullets.push_back({b.p,b.v,b.radius,b.age,b.state,b.exFlags});
        return f;
    }
};
using SamplePtr=std::shared_ptr<const Sample>;
struct Recent {
    std::deque<SamplePtr> frames;
    bool empty() const {return frames.empty();}
    int first() const {return frames.front()->number();}
    int last() const {return frames.back()->number();}
    void push(State s,int phase) {
        int f=int(s.simulationFrame);
        if(!empty() && f<=last()) frames.clear();
        while(!empty() && first()<f-1200) frames.pop_front();
        frames.push_back(std::make_shared<const Sample>(Sample{std::move(s),phase}));
    }
    Recent tailClip() const {
        auto part=*this;
        while(part.frames.size()>1 && part.first()<=part.last()-600) part.frames.pop_front();
        return part;
    }
    std::shared_ptr<Recording> recording() const {
        auto r=std::make_shared<Recording>(); r->fileName="Bufor Studio";
        r->frames.reserve(frames.size());
        for(auto& f:frames) r->frames.push_back(f->compact());
        return r;
    }
};
struct Review {
    Recent frozen;
    int index=0,tempo=2;
    double clock=0;
    bool playing=false;
    bool active() const {return !frozen.empty();}
    SamplePtr current() const {return active()?frozen.frames.at(index):nullptr;}
    void seek(int to) {
        if(!active()) return;
        auto& v=frozen.frames;
        auto it=std::upper_bound(v.begin(),v.end(),to,[](int t,auto& a){return t<a->number();});
        index=std::max(0,int(it-v.begin())-1);
        clock=current()->number(); playing=false;
    }
    void freeze(Recent r) {
        frozen=std::move(r);
        playing=false;
        if(active()) seek(frozen.last());
    }
    void step(int n) {
        if(active()) seek(frozen.frames[std::clamp(index+n,0,int(frozen.frames.size())-1)]->number());
    }
    void toggle() {
        if(!active()) return;
        if(!playing && current()->number()==frozen.last()) seek(frozen.first());
        playing=!playing;
    }
    void tick(float dt,float speed) {
        if(!playing || !active()) return;
        clock+=double(std::clamp(dt,0.f,.25f))*60*speed;
        while(index+1<int(frozen.frames.size()) && frozen.frames[index+1]->number()<=clock) ++index;
        if(current()->number()==frozen.last()) playing=false;
    }
};
struct Snapshot {
    SamplePtr latest;
    std::string status;
    int first=0,count=0,missed=0;
    fs::path file;
};
class Live {
    mutable std::mutex guard;
    Snapshot data;
    Recent history;
    std::deque<std::pair<int,Recent>> deaths;
    std::jthread worker;
    void run(std::stop_token token,const fs::path& folder,int stage,bool record) {
        try {
            DWORD pid=findGame();
            if(!pid) throw std::runtime_error("Uruchom th06nc.exe i spróbuj ponownie.");
            Game game(pid); LaserTracker lasers; ExtraStrategy extra;
            Writer w;
            uint32_t prev=0; int missed=0;
            bool began=false;
            while(!token.stop_requested() && game.live()) {
                auto frame=game.read<uint32_t>(game.layout.simulationFrame);
                if(began && frame==prev && game.read<int>(game.layout.scene)==2) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(2)); continue;
                }
                if(game.read<int>(game.layout.scene)!=2) {
                    if(began && record) break;
                    began=false;extra.reset();lasers={};
                    {std::lock_guard lock(guard);data.latest.reset();history.frames.clear();data.status="Czekam na planszę w grze...";}
                    std::this_thread::sleep_for(std::chrono::milliseconds(45)); continue;
                }
                State s=sample(game,false);
                if(s.scene!=2 || (began && s.simulationFrame<prev)) {
                    if(began && record) break;
                    began=false; extra.reset(); lasers={};
                    {std::lock_guard lock(guard); data.latest.reset();history.frames.clear(); data.status="Czekam na planszę w grze...";}
                    std::this_thread::sleep_for(std::chrono::milliseconds(45)); continue;
                }
                if(!std::isfinite(s.fast) || !std::isfinite(s.slow) || !std::isfinite(s.radius) ||
                   s.simulationFrame>10000000 || s.fast<=0 || s.slow<=0 || s.fast>10 || s.slow>s.fast || s.radius<=0 || s.radius>10 ||
                   !finite(s.player) || s.power>128 || s.simulationFrame!=game.read<uint32_t>(game.layout.simulationFrame)) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(2)); continue;
                }
                if(began && s.simulationFrame==prev) continue;
                if(began && s.simulationFrame>prev+1) missed+=int(s.simulationFrame-prev-1);
                prev=s.simulationFrame; began=true;
                lasers.update(s.lasers,prev);
                extra.update(s.spellKey,prev,s.player,s.bullets,s.lasers,s.enemies);
                if(record) {
                    if(!w.out.is_open()) w.open(folder,stage);
                    w.append(s,extra.phase);
                }
                {
                    std::lock_guard lock(guard);
                    bool hit=autoClips && s.playerState==2 && data.latest && data.latest->state.playerState!=2;
                    history.push(std::move(s),extra.phase);
                    if(hit && deaths.size()<4) {
                        deaths.emplace_back(stage,history.tailClip());
                    }
                    data.latest=history.frames.back(); data.first=history.first();
                    data.status=record ? "Nagrywanie":"Podgląd"; data.missed=missed;
                    data.file=w.file; data.count=w.count;
                }
                if(w.count>=120000 || (record && w.out.tellp()>=478ll*1024*1024)) break;
                std::this_thread::sleep_for(std::chrono::milliseconds(record?2:10));
            }
            if(w.out.is_open()) w.finish();
            std::lock_guard lock(guard);
            data.status=w.count ? "Zapis zakończony":"Rozłączono";
        } catch(const std::exception& e) {
            std::lock_guard lock(guard); data.status=e.what();
        }
        running=false;
    }
public:
    std::atomic_bool running{false},autoClips{false};
    std::pair<int,Recent> nextDeath() {
        std::lock_guard lock(guard);
        if(deaths.empty()) return {};
        auto d=std::move(deaths.front());deaths.pop_front();return d;
    }
    int number=0;
    void start(fs::path folder,int stage,bool record) {
        if(running) return;
        if(worker.joinable()) worker.join();
        number=stage; data={}; history.frames.clear(); data.status="Łączenie..."; running=true;
        try {worker=std::jthread([this,folder,stage,record](std::stop_token token){run(token,folder,stage,record);});}
        catch(...) {running=false;data.status="Rozłączono";throw;}
    }
    void stop(){ if(worker.joinable()) {worker.request_stop();worker.join();} }
    ~Live(){stop();}
    Snapshot peek() const {std::lock_guard lock(guard);return data;}
    Recent freeze() const {std::lock_guard lock(guard);return history;}
};
} // namespace capture
