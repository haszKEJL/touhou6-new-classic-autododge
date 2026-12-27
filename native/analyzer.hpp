#pragma once
#include "studio_analysis.hpp"
#include "studio_tas.hpp"
#include <map>
#include <set>
namespace analyzer {
namespace fs=std::filesystem;
struct Decision {
    Direction d{};bool slow=false;
    int clear=0;
    float margin=1e6f,score=0;
    std::vector<Vec> xy;
};
inline std::vector<Decision> branches(const deck::Route& r,int start,int n) {
    std::vector<Decision> out;
    for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x) for(bool slow:{false,true}) {
        if(!x && !y && slow) continue;
        Decision v;v.d={x,y};v.slow=slow;v.xy.push_back(r.xy.at(start));
        for(int i=0;i<n;++i) {
            auto f=r.tape.get(start+i);if(!f || f->dialogue) break;
            auto p=v.xy.back(),q=deck::advance(p,deck::buttons(v.d,slow,false),slow?f->slow:f->fast);
            v.xy.push_back(q);
            v.margin=std::min(v.margin,deck::swept(*f,p,q));
            if(v.margin<=0) break;
            ++v.clear;
        }
        v.score=v.clear*100+std::clamp(v.margin,-30.f,40.f)-(x||y?1.f:0.f);
        out.push_back(std::move(v));
    }
    std::stable_sort(out.begin(),out.end(),[](auto& a,auto& b){return a.score>b.score;});
    return out;
}
inline int lead(const deck::Route& r,int hit,int end) {
    if(hit<0) return -1;
    for(int j=hit;j>=std::max(0,hit-45);--j) {
        auto f=r.tape.get(j);
        if(!f || f->dialogue) break;
        if(f->playerState==2) continue;
        if(branches(r,j,end-j+1).front().clear==end-j+1) return hit-j;
    }
    return -1;
}
struct Record {
    int frames=0,deaths=0,close=0;
    int policy() const {return deaths || close*10>frames?1:2;}
};
struct Atlas {
    int files=0,errors=0;
    std::vector<Vec> deaths;
    std::map<std::pair<int,int>,Record> cards;
    void scan(const fs::path& root,std::stop_token token={}) {
        *this={};
        for(auto& entry:fs::recursive_directory_iterator(root,fs::directory_options::skip_permission_denied)) {
            if(token.stop_requested()) return;
            if(!entry.is_regular_file() || entry.is_symlink()) continue;
            auto p=entry.path();auto name=p.filename().wstring();
            bool binary=p.extension()==L".srec",death=name.starts_with(L"death_");
            if(!binary && !(p.extension()==L".txt" && (death || name.starts_with(L"trace")))) continue;
            try {
                auto r=capture::openRecording(p);
                int st=0;
                if(binary) {std::ifstream in(p,std::ios::binary);in.seekg(4);in.read((char*)&st,4);}
                ++files;bool prev=false,found=false;
                for(auto& f:r->frames) {
                    bool hit=f.playerState==2 && !prev;prev=f.playerState==2;
                    if(hit) {deaths.push_back(f.player);found=true;}
                    if(st && f.spell>=0 && !f.dialogue) {
                        auto& row=cards[{st,f.spell}];++row.frames;row.deaths+=hit;
                        row.close+=deck::distance(f.player,f)-f.radius<6;
                    }
                }
                if(death && !found) deaths.push_back(r->frames.back().player);
            } catch(const std::exception&) {++errors;}
        }
    }
    int save(const fs::path& config) const {
        int n=0;
        for(auto& [key,v]:cards) if(v.frames>=60) {
            auto id=std::to_wstring(key.first)+L"_"+std::to_wstring(key.second);
            if(!WritePrivateProfileStringW(L"CardProfiles",id.c_str(),v.policy()==1?L"1":L"2",config.c_str()))
                throw std::runtime_error("Błąd zapisu profilu");
            ++n;
        }
        return n;
    }
};
struct Batch {
    edit::Keys keys;
    int fixed=0,tried=0,before=0,after=0;
    static int collisions(const deck::Route& r,int lo,int hi) {
        int n=0;
        for(int i=lo;i<=hi;i++) if(auto f=r.tape.get(i);f && !f->dialogue && deck::swept(*f,r.xy[i],r.xy[i+1])<=0) ++n;
        return n;
    }
    void run(deck::Route r,edit::Keys k,int lo,int hi,std::stop_token token={}) {
        *this={};keys=k;
        before=collisions(r,lo,hi);after=before;
        for(int i=lo;i<=hi && !token.stop_requested();i++) {
            auto f=r.tape.get(i);
            if(!f || f->dialogue || deck::swept(*f,r.xy[i],r.xy[i+1])>0) continue;
            int a=i,b=i;
            while(a>lo && i-a<35 && r.tape.get(a-1) && !r.tape.get(a-1)->dialogue) --a;
            while(b<hi && b-i<15 && r.tape.get(b+1) && !r.tape.get(b+1)->dialogue) ++b;
            if(a==b) continue;
            training::Sample sample;
            for(int j=a;j<=b;j++) sample.push_back(*r.tape.get(j));
            ++tried;
            auto rep=tas::optimize(sample,r.xy[a],edit::Keys(keys.begin()+a,keys.begin()+b+1),0,a,{tas::Goal::Safety,20,2.f,1234,3},nullptr,token);
            if(token.stop_requested()) return;
            if(rep.improved && rep.best.survived) {
                auto test=r;auto candidate=keys;
                std::copy(rep.bestKeys.begin(),rep.bestKeys.end(),candidate.begin()+a);
                int first=a;
                while(first<=b && candidate[first]==keys[first]) ++first;
                for(int j=first;j<=hi;++j) test.step(j,candidate[j],false);
                int score=collisions(test,lo,hi);
                if(score<after) {after=score;keys.swap(candidate);r=std::move(test);++fixed;}
            }
            i=b;
        }
    }
};
struct Lab {
    Atlas atlas;
    Batch batch;
    std::string message;
    std::vector<Decision> tree;
    int at=-1,hit=-1,leadFrames=-1,idx=-1,offset=0,lo=0,hi=0;
    std::weak_ptr<const capture::Recording> tape;
    uint64_t serial=0;
    bool ready=false;
    std::atomic_bool busy=false;
    std::jthread worker;
    bool matches(deck::Player& p) const {
        return idx==p.idx && serial==p.doc.serial && tape.lock()==p.a.tape.rec && offset==p.a.tape.offset;
    }
    void bind(deck::Player& p) {
        tape=p.a.tape.rec;idx=p.idx;offset=p.a.tape.offset;serial=p.doc.serial;at=-1;ready=false;
    }
    template<class F> void launch(F fn) {
        message.clear();busy=true;
        try {worker=std::jthread([this,fn=std::move(fn)](std::stop_token t) mutable {
            try {fn(t);if(t.stop_requested()) {ready=false;message="Przerwano.";}}
            catch(const std::exception& e){message=e.what();ready=false;}
            busy=false;
        });} catch(...) {busy=false;throw;}
    }
};
}
