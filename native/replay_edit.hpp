#pragma once
#include "replay.hpp"
#include <windows.h>
#include <chrono>
#include <deque>
#include <optional>
#include <utility>

namespace edit {
using namespace replay;
using Keys=std::vector<uint32_t>;
namespace fs=std::filesystem;
constexpr uint32_t lanes[]={kUp,kDown,kLeft,kRight,kShot,kBomb,kFocus};
constexpr uint32_t padMask=kUp|kDown|kLeft|kRight|kShot|kBomb|kFocus;

struct Stats {
    int frames=0,actions=0,turns=0,shift=0;
    float apm() const { return frames ? 3600.f*actions/frames:0; }
    float rate() const { return frames ? 3600.f*turns/frames:0; }
    float focus() const { return frames ? shift*100.f/frames:0; }
};
struct Event { int frame; std::string label; };
struct Analysis {
    Stats all;
    std::vector<Stats> bins;
    std::vector<Event> events;
    std::vector<Stats> prefix;
    Stats recent(int f) const {
        if(prefix.empty()) return {};
        const auto& a=prefix.at(size_t(std::max(0,f+1-3600)));
        const auto& b=prefix.at(size_t(f+1));
        return {b.frames-a.frames,b.actions-a.actions,b.turns-a.turns,b.shift-a.shift};
    }
    void rebuild(const Keys& k,int stage) {
        all={}; events.clear(); bins.assign((k.size()+1799)/1800,{});
        prefix.assign(k.size()+1,{});
        int change=0,zero=-1;
        uint32_t prev=0;
        for(int i=0;i<int(k.size());++i) {
            uint32_t m=k[i];
            auto x=detail::dirAxisX(m), y=detail::dirAxisY(m);
            auto px=detail::dirAxisX(prev), py=detail::dirAxisY(prev);
            bool turn=(x*px<0 || y*py<0) && i-change<=2;
            if(x!=px || y!=py) change=i;
            for(Stats* s:{&all,&bins[i/1800]}) {
                ++s->frames;
                s->actions+=std::popcount(m&~prev&padMask);
                s->turns+=turn;
                s->shift+=(m&kFocus)!=0;
            }
            prefix[i+1]=all;
            if(!m && zero<0) zero=i;
            if(m && zero>=0) {
                int n=i-zero;
                if(n>=45) events.push_back({zero,n>=60 && n<=62 ? "Miss ?" :
                    stage==5 && n>=70 && n<=170 ? "Stop czasu ?":"Pauza ?"});
                zero=-1;
            }
            if((m&~prev&kBomb) && (m&0x300u)!=0x300u) events.push_back({i,"Bomb X"});
            prev=m;
        }
    }
};

inline Keys expand(const StageData& s) {
    if(s.totalFrames>600000) throw std::runtime_error("Plansza przekracza limit 600 000 klatek.");
    Keys k(s.totalFrames);
    size_t r=0;
    uint32_t m=0;
    for(uint32_t f=0;f<s.totalFrames;++f) {
        while(r<s.records.size() && s.records[r].frame<=f) m=s.records[r++].keys;
        k[f]=m;
    }
    return k;
}
struct Track {
    Keys original,keys;
    int number=0,firstChange=-1;
    Analysis stats;
    void refresh() {
        auto it=std::mismatch(keys.begin(),keys.end(),original.begin()).first;
        firstChange=it==keys.end() ? -1:int(it-keys.begin());
        stats.rebuild(keys,number);
    }
};
enum class Tool { Dialogue, Bomb, Smooth, Clear };
inline void filter(Keys& k,int begin,int end,Tool mode) {
    if(begin<0 || end>int(k.size()) || begin>=end) return;
    if(mode==Tool::Smooth) {
        auto prev=k[begin];
        for(int i=begin;i<end;++i) {
            auto here=k[i];
            if(i && i+1<int(k.size())) {
                if(i==begin) prev=k[i-1];
                for(auto axis:{kLeft|kRight,kUp|kDown}) {
                    uint32_t a=prev&axis,b=here&axis,c=k[i+1]&axis;
                    if(a && b && a==c && a!=b && (a|b)==axis && !(a&b)) k[i]=(k[i]&~axis)|a;
                }
            }
            prev=here;
        }
        return;
    }
    for(int i=begin;i<end;++i) {
        bool dialog=(k[i]&0x303u)==0x303u;
        if(mode==Tool::Dialogue && dialog) k[i]&=~0x303u;
        if(mode==Tool::Bomb && !dialog) k[i]&=~kBomb;
        if(mode==Tool::Clear) k[i]&=~padMask;
    }
}
inline std::pair<int,int> runAt(const Keys& k,int f,uint32_t bit) {
    if(f<0 || f>=int(k.size()) || !(k[f]&bit)) return {f,f};
    int a=f,b=f+1;
    while(a && (k[a-1]&bit)) --a;
    while(b<int(k.size()) && (k[b]&bit)) ++b;
    return {a,b};
}
enum class Gesture { Draw,Erase,Move,Left,Right,Select };
struct Stroke {
    Gesture mode=Gesture::Draw;
    int anchor=0,begin=0,end=0;
    uint32_t mask=0;
    std::pair<int,int> range(int f,int n) const {
        int a=std::min(anchor,f),b=std::max(anchor,f)+1;
        if(mode==Gesture::Move) {
            a=std::clamp(begin+f-anchor,0,n-(end-begin)); b=a+end-begin;
        } else if(mode==Gesture::Left) { a=std::min(f,end-1); b=end; }
        else if(mode==Gesture::Right) { a=begin; b=std::max(begin+1,f+1); }
        return {a,b};
    }
    void apply(Keys& k,int f) const {
        if(!mask || k.empty() || mode==Gesture::Select) return;
        auto [a,b]=range(std::clamp(f,0,int(k.size())-1),int(k.size()));
        for(int i=begin;i<end;++i) k.at(i)&=~mask;
        for(int i=a;i<b;++i) {
            if(mode==Gesture::Erase) k.at(i)&=~mask;
            else k.at(i)|=mask;
        }
    }
};

inline bool validDate(const char* d) {
    if(std::strlen(d)!=8) return false;
    std::vector<uint8_t> b(d,d+9);
    if(!detail::isValidDate(b,0)) return false;
    const auto num=[&](int i){return (d[i]-'0')*10+d[i+1]-'0';};
    return std::chrono::year_month_day(std::chrono::year(2000+num(6)),
           std::chrono::month(unsigned(num(0))),std::chrono::day(unsigned(num(3)))).ok();
}
inline fs::path writeUnique(const fs::path& dir,const fs::path& stem,const std::wstring& ext,
                            const std::vector<uint8_t>& data) {
    if(dir.empty() || stem.has_parent_path()) throw std::runtime_error("Nieprawidłowy folder.");
    fs::create_directories(dir);
    for(int i=1;i<=9999;++i) {
        auto p=dir/(stem.wstring()+(i==1 ? L"":L"_"+std::to_wstring(i))+ext);
        HANDLE h=CreateFileW(p.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(h==INVALID_HANDLE_VALUE) {
            auto e=GetLastError();
            if(e==ERROR_FILE_EXISTS || e==ERROR_ALREADY_EXISTS) continue;
            throw std::runtime_error("Nie można utworzyć pliku w tym folderze.");
        }
        DWORD wrote=0;
        bool ok=WriteFile(h,data.data(),DWORD(data.size()),&wrote,nullptr) && wrote==data.size() && FlushFileBuffers(h);
        ok=CloseHandle(h) && ok;
        if(ok) return p;
        DeleteFileW(p.c_str());
        throw std::runtime_error("Niepełny zapis. Sprawdź wolne miejsce.");
    }
    throw std::runtime_error("Brakuje wolnej nazwy pliku.");
}

struct Revision { int index=0,at=0; Keys before,after; };
struct Document {
    Source src;
    std::vector<Track> tracks;
    char name[9]{},date[9]{};
    std::string initialName,initialDate;
    std::deque<Revision> past,future;
    Keys clipboard;
    uint64_t serial=0;
    bool unsaved=false;
    void init(const Replay& r,Source source) {
        src=std::move(source);
        std::snprintf(name,sizeof(name),"%.8s",r.playerName.c_str());
        std::snprintf(date,sizeof(date),"%.8s",r.date.c_str());
        initialName=name; initialDate=date;
        size_t count=0;
        for(auto& s:r.stages) {
            if((count+=s.totalFrames)>1200000) throw std::runtime_error("Za długa powtórka do edycji.");
            Track t;
            t.number=s.stageNumber; t.keys=expand(s); t.original=t.keys; t.refresh();
            tracks.push_back(std::move(t));
        }
    }
    bool commit(int index,Keys before) {
        auto& t=tracks.at(index);
        if(before.size()!=t.keys.size()) throw std::runtime_error("Nieprawidłowa długość ścieżki.");
        int n=int(before.size()),a=0;
        while(a<n && before[a]==t.keys[a]) ++a;
        if(a==n) return false;
        while(n>a && before[n-1]==t.keys[n-1]) --n;
        past.push_back({index,a,Keys(before.begin()+a,before.begin()+n),Keys(t.keys.begin()+a,t.keys.begin()+n)});
        size_t used=0;
        for(auto& p:past) used+=p.before.size();
        while(past.size()>100 || used>4000000) { used-=past.front().before.size(); past.pop_front(); }
        future.clear(); t.refresh(); ++serial; unsaved=true; return true;
    }
    template<class F> bool apply(int index,F fn) {
        auto& k=tracks.at(index).keys;
        auto before=k; fn(k);
        return commit(index,std::move(before));
    }
    bool history(bool redo,int& index,int& at) {
        auto& from=redo ? future:past; auto& to=redo ? past:future;
        if(from.empty()) return false;
        auto change=std::move(from.back()); from.pop_back();
        index=change.index; at=change.at;
        auto& t=tracks.at(index);
        auto& bytes=redo ? change.after:change.before;
        std::copy(bytes.begin(),bytes.end(),t.keys.begin()+at);
        t.refresh(); to.push_back(std::move(change)); ++serial; unsaved=true;
        return true;
    }
    void copy(int idx,int a,int b) {
        auto& k=tracks.at(idx).keys;
        if(a>=0 && a<b && b<=int(k.size())) clipboard.assign(k.begin()+a,k.begin()+b);
    }
    void paste(int idx,int at) {
        apply(idx,[&](Keys& k) {
            for(int i=0;i<int(clipboard.size()) && i+at<int(k.size());++i)
                k.at(i+at)=(k.at(i+at)&~padMask)|(clipboard[i]&padMask);
        });
    }
    std::vector<uint8_t> encode(const Replay& r,int only=-1) const {
        if(src.bytes.empty() || tracks.size()!=r.stages.size()) throw std::runtime_error("Brak danych źródłowych.");
        if(!validDate(date)) throw std::runtime_error("Wpisz poprawną datę MM/DD/RR.");
        const size_t table=r.version<0x0200 ? 64:96;
        const auto off=[&](size_t i)->size_t{
            return i==tracks.size() ? src.bytes.size():detail::readLE<uint64_t>(src.bytes,table+8*(tracks.at(i).number-1));
        };
        std::vector<uint8_t> out(src.bytes.begin(),src.bytes.begin()+off(0));
        std::fill_n(out.begin()+table,56,0);
        if(initialName!=name) {
            for(auto p=name;*p;++p) if(*p<32 || *p>126) throw std::runtime_error("Nazwa gracza wymaga znaków ASCII.");
            std::fill_n(out.begin()+29,9,0);
            std::memcpy(&out[29],name,std::strlen(name));
        }
        if(initialDate!=date) std::memcpy(&out[20],date,9);
        if(only>=0) std::memcpy(&out[40],&r.stages.at(only).endScore,4);
        for(size_t i=0;i<tracks.size();++i) {
            if(only>=0 && int(i)!=only) continue;
            const auto& track=tracks[i]; const auto& s=r.stages[i];
            const uint64_t offset=out.size();
            std::memcpy(&out[table+8*(track.number-1)],&offset,8);
            auto begin=src.bytes.begin()+off(i),end=src.bytes.begin()+off(i+1);
            if(track.keys==track.original) {
                out.insert(out.end(),begin,end);
                continue;
            }
            out.insert(out.end(),begin,begin+32);
            auto push=[&](uint32_t f,uint32_t m,uint32_t prev){
                for(auto v:{f,m,prev}) {
                    size_t pos=out.size(); out.resize(pos+4); std::memcpy(&out[pos],&v,4);
                }
            };
            uint32_t prev=0;
            size_t ri=0;
            for(uint32_t f=0;f<track.keys.size();++f) {
                uint32_t m=track.keys[f];
                // Preserve auxiliary game data outside edited transitions.
                bool keep=m==track.original[f] && (!f || prev==track.original[f-1]);
                while(ri<s.records.size() && s.records[ri].frame==f) {
                    auto rec=s.records[ri++];
                    if(keep) push(f,rec.keys,rec.aux);
                }
                if(!keep && m!=prev) push(f,m,prev);
                prev=m;
            }
            while(ri<s.records.size()) {
                auto rec=s.records[ri++];
                push(rec.frame,rec.keys,prev==track.original.back()?rec.aux:prev);
            }
            out.insert(out.end(),end-12,end); // includes sentinel and version-specific trailing fields
        }
        auto bytes=encodePayload(out,src.key);
        auto check=parseBytes(bytes);
        if(!check.checksumValid) throw std::runtime_error("Błąd sumy kontrolnej kopii (0x0C..0x0F).");
        if(check.stages.size()!=(only<0?tracks.size():1) || check.version!=r.version || check.date!=date)
            throw std::runtime_error("Błąd kontroli kopii.");
        for(size_t j=0;j<check.stages.size();++j) {
            const auto& t=tracks[only<0 ? j:size_t(only)];
            if(check.stages[j].stageNumber!=t.number || expand(check.stages[j])!=t.keys)
                throw std::runtime_error("Niezgodność klawiszy po zapisie.");
        }
        return bytes;
    }
    fs::path save(const Replay& r,const fs::path& dir,int only=-1) {
        auto suffix=only<0 ? L"_edit":L"_stage"+std::to_wstring(tracks.at(only).number);
        auto p=writeUnique(dir,r.filePath.stem().wstring()+suffix,L".rpy",encode(r,only));
        if(only<0) unsaved=false;
        return p;
    }
};
} // namespace edit
