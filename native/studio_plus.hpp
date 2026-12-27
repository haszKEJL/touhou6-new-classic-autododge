#pragma once
#include <iomanip>
#include <sstream>
#include <cctype>
namespace plus {
namespace fs=std::filesystem;
inline void replace(const fs::path& path,const std::string& data) {
    fs::create_directories(path.parent_path());
    auto tmp=path;tmp+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
    std::ofstream out(tmp,std::ios::binary);
    out.write(data.data(),data.size());out.close();
    if(!out || !MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Nie można zapisać ustawień Studio.");
}
inline std::string id(const replay::Replay& r) {
    uint64_t n=0;
    for(auto c:r.filePath.wstring()) n=n*131+unsigned(c);
    for(auto& s:r.stages)n=n*131+s.rngSeed+s.totalFrames;
    return std::to_string(n)+"_"+std::to_string(r.totalScore);
}
struct Mark {int stage=0,f=0,color=0;std::string note;};
struct Item {
    fs::path path;
    std::string name,date,key;
    int hits=0,bombs=0,rating=0;
    bool star=false;
    unsigned score=0;
    std::vector<Vec> thumb;
    fs::file_time_type time;
};
struct Sync {int offset=0,first=-1,used=0;float fit=0;bool valid=false;};
inline Sync align(const capture::Track& tape,const edit::Keys& k,int base=0) {
    Sync out;
    if(!tape.rec) return out;
    auto& v=tape.rec->frames;
    std::vector<int> moving;
    for(int i=1;i<int(v.size());++i) {
        auto& a=v[i-1];auto& b=v[i];
        if(a.frame+1!=b.frame || a.dialogue || a.playerState==2 || b.playerState==2) continue;
        float d=std::hypot(b.player.x-a.player.x,b.player.y-a.player.y);
        if(d>0.4f && d<=a.fast+.3f) moving.push_back(i);
    }
    if(moving.size()<12) return out;
    auto err=[&](int i,int offset){
        auto& a=v[i-1];auto& b=v[i];
        int j=int(a.frame)+offset;
        if(j<0 || j>=int(k.size())) return 10.f;
        auto pos=deck::advance(a.player,k[j],k[j]&replay::kFocus?a.slow:a.fast);
        return std::hypot(b.player.x-pos.x,b.player.y-pos.y);
    };
    float best=-1,second=-1;
    for(int delta=0;delta<=600;++delta) for(int sign:{1,-1}) {
        if(!delta && sign<0) continue;
        int offset=base+delta*sign,good=0,n=0;
        for(size_t j=0;j<moving.size();j+=1+moving.size()/600) {
            good+=err(moving[j],offset)<.55f;++n;
        }
        float score=float(good)/n;
        if(score>best) {second=best;best=score;out.offset=offset;out.used=n;}
        else second=std::max(second,score);
    }
    // For detached clips whose start is far from the cursor, shortlist offsets
    // using movement samples, then rescore only the strongest candidates.
    if(best<.9f || best-second<=.005f) {
        int lower=-int(v[moving.front()-1].frame),upper=int(k.size())-1-int(v[moving.back()-1].frame);
        std::vector<std::pair<int,int>> shortlist;
        for(int off=lower;off<=upper;++off) {
            if(std::abs(off-base)<=600) continue;
            int votes=0;
            for(int j=0;j<20;++j) votes+=err(moving[j*moving.size()/20],off)<.55f;
            if(votes>=12) shortlist.emplace_back(votes,off);
        }
        std::sort(shortlist.rbegin(),shortlist.rend());
        for(size_t a=0;a<std::min<size_t>(128,shortlist.size());++a) {
            int off=shortlist[a].second,good=0,n=0;
            for(size_t j=0;j<moving.size();j+=1+moving.size()/600) {good+=err(moving[j],off)<.55f;++n;}
            float score=float(good)/n;
            if(score>best) {second=best;best=score;out.offset=off;out.used=n;}
            else second=std::max(second,score);
        }
    }
    out.fit=best;out.valid=best>=.6f && best-second>.005f;
    return out;
}
inline int drift(const capture::Track& tape,const edit::Keys& k) {
    if(!tape.rec) return -1;
    auto& v=tape.rec->frames;
    int run=0;
    for(size_t i=1;i<v.size();++i) {
        auto& a=v[i-1];auto& b=v[i];int j=int(a.frame)+tape.offset;
        if(j<0 || j>=int(k.size()) || a.frame+1!=b.frame || a.dialogue || b.dialogue || a.playerState!=0 || b.playerState!=0) {run=0;continue;}
        auto xy=deck::advance(a.player,k[j],k[j]&replay::kFocus?a.slow:a.fast);
        if(std::hypot(b.player.x-xy.x,b.player.y-xy.y)>.8f) ++run;else run=0;
        if(run>=3) return j-2;
    }
    return -1;
}
struct Tools {
    fs::path root,project;
    std::vector<Mark> marks;
    char note[160]{},query[90]{};
    int color=0,profile=0,sort=0,shortcuts=0;
    bool library=false,stars=false,cinema=false,split=false,full=false;
    float zoom=1,ratio=.32f;
    Vec center{192,224};
    board::Layer style;
    std::vector<Item> items;
    std::vector<Vec> deaths;
    int unused=0,unknown=0,invalid=0;
    std::vector<std::pair<fs::path,int>> bombHits;
    std::map<std::string,std::pair<int,int>> cardStats;
    int skippedCaptures=0;
    fs::path cardIndex(const fs::path& path) const {
        uint64_t id=0;for(auto c:path.wstring()) id=id*131+c;
        return root/"Cards"/(std::to_string(id)+".txt");
    }
    void indexRecordings() {
        skippedCaptures=0;
        if(root.empty()) return;
        std::error_code ec;
        for(auto& file:fs::directory_iterator(root.parent_path()/"ReplayEdit"/"Recordings",ec)) try {
            auto path=file.path();auto ext=path.extension().wstring();
            std::transform(ext.begin(),ext.end(),ext.begin(),::towlower);
            if(ext!=L".srec" || !file.is_regular_file()) continue;
            auto index=cardIndex(path);
            auto stamp=std::to_string(file.last_write_time().time_since_epoch().count())+"_"+std::to_string(file.file_size());
            std::string previous;std::ifstream(fs::path(index.wstring()+L".stamp"))>>previous;
            if(previous==stamp && fs::exists(index)) continue;
            capture::Track tape;tape.attach(capture::openRecording(path));storeCards(path,tape);
            replace(index.wstring()+L".stamp",stamp);
        } catch(const std::exception&){++skippedCaptures;}
    }
    void storeCards(const fs::path& path,const capture::Track& tape) {
        std::ostringstream s;
        size_t i=0;
        while(i<tape.cards.size()) {
            auto c=tape.cards[i++];
            while(i<tape.cards.size() && tape.cards[i].id==c.id && tape.cards[i].name==c.name) {
                auto& b=tape.cards[i++];c.partial|=b.partial;c.misses+=b.misses;
            }
            if(c.id>=0 && !c.partial) s<<std::quoted(c.name)<<" "<<c.misses<<"\n";
        }
        replace(cardIndex(path),s.str());
    }
    double next=0;
    std::string saved,notice;
    int driftAt=-1,driftOffset=0,driftStage=-1,driftScans=0;
    uint64_t driftSerial=0;
    std::weak_ptr<const capture::Recording> driftRecording;
    void updateDrift(const capture::Track& tape,deck::Player& player) {
        if(driftRecording.lock()==tape.rec && driftStage==player.idx &&
           driftOffset==tape.offset && driftSerial==player.doc.serial) return;
        driftRecording=tape.rec;driftOffset=tape.offset;driftStage=player.idx;
        driftSerial=player.doc.serial;++driftScans;
        driftAt=drift(tape,player.track().keys);
    }
    float fit=-1;
    void open(const replay::Replay& r,const fs::path& dir) {
        root=dir/L"Studio";project=root/id(r);
        marks.clear();saved.clear();notice.clear();fit=-1;driftAt=-1;driftRecording.reset();driftStage=-1;
        std::ifstream in(project/"notes");
        Mark m;
        while(marks.size()<5000 && in>>m.stage>>m.f>>m.color>>std::quoted(m.note))
            if(m.color>=0 && m.color<4 && m.f>=0 && m.f<600000) marks.push_back(m);
    }
    void saveNotes() {
        std::ostringstream s;
        for(auto& m:marks) s<<m.stage<<" "<<m.f<<" "<<m.color<<" "<<std::quoted(m.note)<<"\n";
        replace(project/"notes",s.str());
    }
    void autosave(deck::Player& p,const replay::Replay& r) {
        if(p.take || !p.doc.unsaved || project.empty()) return;
        auto& d=p.doc;
        std::string key=std::to_string(d.serial)+" "+d.name+" "+d.date+" "+p.tree.current;
        if(key==saved) return;
        auto bytes=d.encode(r);
        replace(project/"autosave.rpy",std::string(bytes.begin(),bytes.end()));
        saved=key;
    }
    void recover(deck::Player& p,const replay::Replay& r,const replay::Replay* b) {
        deck::Branch tmp;tmp.id="root";tmp.file=project/"autosave.rpy";tmp.stage=p.track().number;tmp.frame=p.f;
        p.restore(r,b,&tmp);p.doc.unsaved=true;saved.clear();
    }
    board::Layer options(const deck::Player& p) const {
        auto l=board::options(p);l.bullet=style.bullet;l.beam=style.beam;l.enemy=style.enemy;l.forecast=style.forecast;return l;
    }
    void preset(deck::Player& p,bool write) {
        auto path=root/("profile"+std::to_string(profile));
        if(write) {
            auto l=options(p);
            std::ostringstream s;
            s<<l.grid<<" "<<l.poc<<" "<<l.hits<<" "<<l.heat<<" "<<l.ghost<<" "<<l.bullet<<" "<<l.beam<<" "<<l.enemy
             <<" "<<p.bot<<" "<<split<<" "<<ratio<<" "<<zoom<<" "<<shortcuts<<" "<<p.width<<" "<<p.tempo;
            replace(path,s.str());return;
        }
        bool bot,dual;float w,z;int keys,width,tempo;board::Layer l;
        if(!(std::ifstream(path)>>l.grid>>l.poc>>l.hits>>l.heat>>l.ghost>>l.bullet>>l.beam>>l.enemy>>bot>>dual>>w>>z>>keys>>width>>tempo)
           || !(w>=.25f && w<=.6f && z>=1 && z<=8) || tempo<0 || tempo>4 || width<16 || width>360 || keys<0 || keys>1)
            throw std::runtime_error("Brak poprawnego profilu.");
        style=l;p.grid=l.grid;p.poc=l.poc;p.hits=l.hits;p.heat=l.heat;p.ghost=l.ghost;p.bot=bot;
        split=dual;ratio=w;zoom=z;shortcuts=keys;p.width=width;p.tempo=tempo;
    }
    void load(const std::vector<fs::path>& files,const std::vector<fs::path>& traces) {
        items.clear();deaths.clear();bombHits.clear();unused=unknown=invalid=0;
        indexRecordings();
        cardStats.clear();std::error_code ec;
        for(auto& file:fs::directory_iterator(root/"Cards",ec)) {
            if(file.path().extension()!=L".txt" || !file.is_regular_file(ec)) continue;
            std::ifstream in(file.path());std::string label;int misses;
            while(in>>std::quoted(label)>>misses) {
                auto& row=cardStats[label];row.first+=misses==0;++row.second;
            }
        }
        for(auto& path:files) try {
            auto r=replay::parseFile(path);
            Item it;it.path=path;it.key=id(r);it.name=r.fileName+"   "+r.playerName;
            it.time=fs::last_write_time(path);it.date=r.date;it.score=r.totalScore;it.hits=r.totalDeaths();it.bombs=r.totalBombPresses();
            std::ifstream(root/it.key/"rating")>>it.star>>it.rating;
            auto& stage=r.stages.front();
            auto k=edit::expand(stage);
            Vec pos{192,384};float speed=r.shot>=2?5:4;
            for(size_t i=0;i<k.size();++i) {
                pos=deck::advance(pos,k[i],k[i]&replay::kFocus?speed/2:speed);
                if(i%(1+k.size()/90)==0) it.thumb.push_back(pos);
            }
            items.push_back(std::move(it));
        } catch(const std::exception&){++invalid;}
        for(auto& path:traces) try {
            if(!path.filename().wstring().starts_with(L"death_")) continue;
            auto r=blackbox_player::loadFile(path);
            if(r.frames.empty()) continue;
            auto& f=r.frames.back();deaths.push_back(f.player);
            if(r.frames.size()<2) ++unknown;
            else if(r.frames[r.frames.size()-2].bombs>0) {
                ++unused;bombHits.emplace_back(path,r.frames[r.frames.size()-2].bombs);
            }
        } catch(const std::exception&){++invalid;}
    }
};
}
