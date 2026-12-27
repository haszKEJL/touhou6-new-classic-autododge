#pragma once
#include <algorithm>
#include <bit>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace replay {
// Touhou 6 New Classic T6RP input bitmask.
inline constexpr uint32_t kShot  = 0x0001u;
inline constexpr uint32_t kBomb  = 0x0002u;
inline constexpr uint32_t kFocus = 0x0004u;
inline constexpr uint32_t kUp    = 0x0010u;
inline constexpr uint32_t kDown  = 0x0020u;
inline constexpr uint32_t kLeft  = 0x0040u;
inline constexpr uint32_t kRight = 0x0080u;
inline constexpr uint32_t kSkip  = 0x0100u;
inline constexpr uint32_t kMenu  = 0x0200u;
inline constexpr uint32_t kEndSentinel = 9999999u;
inline constexpr uint32_t kChecksumSeed = 0x2f10a329u;

struct InputRecord {
    uint32_t frame=0;
    uint32_t keys=0;
    uint32_t aux=0;
};

enum class GapKind { Pause, Death, TimeStop };

struct GapEvent {
    uint32_t startFrame=0;
    uint32_t endFrame=0;
    uint32_t length=0;
    GapKind kind=GapKind::Pause;
};

struct BombEvent {
    uint32_t frame=0;
    bool dialoguePulse=false;
};

struct StageData {
    uint32_t actions=0;
    float apm() const { return totalFrames ? actions*3600.f/totalFrames:0.f; }
    int stageNumber=0; // 1..6 story, 7 Extra
    uint32_t endScore=0;
    uint32_t rngSeed=0;
    int startPower=0;
    int startLives=0;
    int startBombs=0;
    int rank=0;
    uint32_t totalFrames=0;
    uint32_t focusFrames=0;
    uint32_t shootFrames=0;
    int deathCount=0;
    int timeStopCount=0;
    int pauseCount=0;
    int bombPresses=0;
    int dialoguePulses=0;
    int quickReversals=0;
    float focusRatio=0.f;
    float reversalsPerMinute=0.f;
    std::vector<InputRecord> records;
    std::vector<GapEvent> gaps;
    std::vector<BombEvent> bombs;
};

struct Replay {
    std::string fileName;
    std::filesystem::path filePath;
    uint16_t version=0;
    uint8_t mode=0; // 0=standard/extra, 3=spell practice
    uint8_t shot=0; // 0=ReimuA, 1=ReimuB, 2=MarisaA, 3=MarisaB
    uint32_t difficultyOrSpell=0;
    std::string date;
    std::string playerName;
    std::string buildTag;
    uint32_t totalScore=0;
    uint32_t checksumStored=0;
    uint32_t checksumExpected=0;
    bool checksumValid=false;
    float slowRate=0.f;
    std::vector<StageData> stages;

    bool isSpellPractice() const { return mode==3; }
    int difficulty() const { return isSpellPractice() ? -1:int(difficultyOrSpell); }
    int spellId() const { return isSpellPractice() ? int(difficultyOrSpell):-1; }
    int totalDeaths() const {
        int sum=0; for(const auto& s:stages) sum+=s.deathCount; return sum;
    }
    int totalTimeStops() const {
        int sum=0; for(const auto& s:stages) sum+=s.timeStopCount; return sum;
    }
    int totalPauses() const {
        int sum=0; for(const auto& s:stages) sum+=s.pauseCount; return sum;
    }
    int totalBombPresses() const {
        int sum=0; for(const auto& s:stages) sum+=s.bombPresses; return sum;
    }
    int totalDialoguePulses() const {
        int sum=0; for(const auto& s:stages) sum+=s.dialoguePulses; return sum;
    }
    uint32_t totalFrames() const {
        uint32_t sum=0; for(const auto& s:stages) sum+=s.totalFrames; return sum;
    }
    float overallFocusRatio() const {
        double num=0, den=0;
        for(const auto& s:stages) { num+=s.focusFrames; den+=s.totalFrames; }
        return den>0 ? float(num/den):0.f;
    }
    float apm() const {
        uint64_t n=0;
        for(const auto& s:stages) n+=s.actions;
        auto f=totalFrames();
        return f ? float(n)*3600.f/f:0.f;
    }
    float overallReversalsPerMin() const {
        double num=0, den=0;
        for(const auto& s:stages) { num+=s.quickReversals; den+=s.totalFrames; }
        return den>0 ? float(num*3600.0/den):0.f;
    }
};

struct StageComparison {
    int stageNumber=0;
    bool inA=false, inB=false;
    int64_t scoreDelta=0;
    int deathDelta=0;
    int bombDelta=0;
    int frameDelta=0;
    float focusDeltaPct=0.f;
};

struct Comparison {
    int64_t scoreDelta=0;
    int deathDelta=0;
    int bombDelta=0;
    int timeStopDelta=0;
    int pauseDelta=0;
    float slowDelta=0.f;
    float focusDeltaPct=0.f;
    float reversalsDelta=0.f;
    int64_t frameDelta=0;
    std::vector<StageComparison> stages;
};

inline const char* shotName(uint8_t shot) {
    switch(shot) {
        case 0: return "Reimu A";
        case 1: return "Reimu B";
        case 2: return "Marisa A";
        case 3: return "Marisa B";
        default: return "Unknown";
    }
}

inline const char* difficultyName(int diff,bool spellPractice=false,int spellId=-1) {
    if(spellPractice) return spellId==122 ? "Spell: Laevateinn":"Spell Practice";
    switch(diff) {
        case 0: return "Easy";
        case 1: return "Normal";
        case 2: return "Hard";
        case 3: return "Lunatic";
        case 4: return "Extra";
        default: return "Unknown";
    }
}

inline const char* stageName(int stage) {
    switch(stage) {
        case 1: return "Stage 1 (Rumia)";
        case 2: return "Stage 2 (Cirno)";
        case 3: return "Stage 3 (Meiling)";
        case 4: return "Stage 4 (Patchouli)";
        case 5: return "Stage 5 (Sakuya)";
        case 6: return "Stage 6 (Remilia)";
        case 7: return "Extra (Flandre)";
        default: return "Stage";
    }
}

inline const char* gapLabel(GapKind kind,int language=0) {
    if(language==1) {
        if(kind==GapKind::Death) return "Miss";
        if(kind==GapKind::TimeStop) return "Stop czasu";
        return "Pauza";
    }
    if(language==2) {
        if(kind==GapKind::Death) return "Потеря жизни";
        if(kind==GapKind::TimeStop) return "Стоп времени";
        return "Пауза";
    }
    if(kind==GapKind::Death) return "Miss";
    if(kind==GapKind::TimeStop) return "Time stop";
    return "Pause";
}

inline std::string formatClock(uint32_t frames) {
    uint32_t totalSec=frames/60;
    uint32_t mins=totalSec/60;
    uint32_t secs=totalSec%60;
    uint32_t hundredths=((frames%60)*100)/60;
    char buf[32]{};
    std::snprintf(buf,sizeof(buf),"%u:%02u.%02u",mins,secs,hundredths);
    return buf;
}

inline std::string formatNumber(int64_t value) {
    bool neg=value<0;
    uint64_t mag=neg ? uint64_t(-(value+1))+1u:uint64_t(value);
    std::string raw=std::to_string(mag);
    std::string out;
    out.reserve(raw.size()+raw.size()/3+1);
    if(neg) out.push_back('-');
    for(size_t i=0;i<raw.size();++i) {
        if(i>0 && (raw.size()-i)%3==0) out.push_back(' ');
        out.push_back(raw[i]);
    }
    return out;
}

namespace detail {
template<class T> inline T readLE(const std::vector<uint8_t>& buf,size_t off) {
    if(off>buf.size() || sizeof(T)>buf.size()-off) throw std::runtime_error("Truncated replay data.");
    T v{}; std::memcpy(&v,buf.data()+off,sizeof(v)); return v;
}
inline bool isDigitByte(uint8_t c) { return c>='0' && c<='9'; }
inline bool isValidDate(const std::vector<uint8_t>& dec,size_t off) {
    if(off+9>dec.size()) return false;
    if(dec[off+2]!='/' || dec[off+5]!='/' || dec[off+8]!=0) return false;
    if(!isDigitByte(dec[off]) || !isDigitByte(dec[off+1]) || !isDigitByte(dec[off+3]) ||
       !isDigitByte(dec[off+4]) || !isDigitByte(dec[off+6]) || !isDigitByte(dec[off+7])) return false;
    int month=(dec[off]-'0')*10+(dec[off+1]-'0');
    int day=(dec[off+3]-'0')*10+(dec[off+4]-'0');
    return month>=1 && month<=12 && day>=1 && day<=31;
}
inline void decryptPayload(std::vector<uint8_t>& buf,size_t start,uint8_t key,size_t end) {
    uint8_t k=key;
    const size_t limit=std::min(end,buf.size());
    for(size_t i=start;i<limit;++i) {
        buf[i]=uint8_t((buf[i]-k)&0xffu);
        k=uint8_t((k+7u)&0xffu);
    }
}
inline std::string sanitizeAscii(const std::vector<uint8_t>& buf,size_t off,size_t len) {
    std::string out;
    const size_t end=std::min(buf.size(),off+len);
    for(size_t i=off;i<end && buf[i]!=0;++i) {
        uint8_t c=buf[i];
        out.push_back((c>=32 && c<127) ? char(c):'?');
    }
    while(!out.empty() && out.back()==' ') out.pop_back();
    return out;
}
inline int dirAxisX(uint32_t keys) { return int((keys&kRight)!=0)-int((keys&kLeft)!=0); }
inline int dirAxisY(uint32_t keys) { return int((keys&kDown)!=0)-int((keys&kUp)!=0); }
} // namespace detail

inline uint32_t checksum(const std::vector<uint8_t>& dec) {
    uint32_t sum=kChecksumSeed;
    for(size_t i=0x12u;i<dec.size();++i) sum+=uint32_t(dec[i]);
    return sum;
}
inline std::vector<uint8_t> encodePayload(const std::vector<uint8_t>& plain,uint8_t key18) {
    std::vector<uint8_t> out=plain;
    if(out.size()>=0x13u) {
        out[0x12u]=key18;
        const uint32_t sum=checksum(out);
        std::memcpy(out.data()+0x0Cu,&sum,4);
    }
    uint8_t k=key18;
    for(size_t i=0x13u;i<out.size();++i) {
        out[i]=uint8_t((out[i]+k)&0xffu);
        k=uint8_t((k+7u)&0xffu);
    }
    return out;
}

struct Source {
    std::vector<uint8_t> bytes;
    uint8_t key=0;
};
inline Replay parseBytes(const std::vector<uint8_t>& raw,const std::string& fileName={},Source* source=nullptr) {
    if(raw.size()<120) throw std::runtime_error("Replay file is too small.");
    if(std::memcmp(raw.data(),"T6RP",4)!=0) throw std::runtime_error("Invalid replay magic (expected T6RP).");
    const uint16_t version=detail::readLE<uint16_t>(raw,4);
    if(version!=0x010fu && version!=0x0200u)
        throw std::runtime_error("Unsupported T6RP replay version (expected New Classic 0x010f or 0x0200).");
    const size_t stageTableOff=version<0x0200u ? 64u:96u;
    const size_t minHeader=stageTableOff+7u*8u;
    if(raw.size()<minHeader) throw std::runtime_error("Truncated T6RP replay header.");

    // Offset 0x12 holds the rolling key seed for bytes 0x13..end (verified in th06nc.exe).
    uint8_t key18=raw[0x12u];
    std::vector<uint8_t> probe(raw.begin(),raw.begin()+std::min(raw.size(),size_t(40)));
    detail::decryptPayload(probe,0x13u,key18,probe.size());
    if(!detail::isValidDate(probe,20)) {
        bool found=false;
        for(int candidate=0;candidate<256;++candidate) {
            std::vector<uint8_t> test(raw.begin(),raw.begin()+std::min(raw.size(),size_t(40)));
            detail::decryptPayload(test,0x13u,uint8_t(candidate),test.size());
            if(detail::isValidDate(test,20)) { key18=uint8_t(candidate); found=true; break; }
        }
        if(!found) throw std::runtime_error("Cannot decrypt T6RP replay header (date check failed).");
    }

    std::vector<uint8_t> dec=raw;
    detail::decryptPayload(dec,0x13u,key18,dec.size());

    Replay r;
    r.fileName=fileName;
    r.version=version;
    r.checksumStored=detail::readLE<uint32_t>(raw,0x0Cu);
    r.checksumExpected=checksum(dec);
    r.checksumValid=(r.checksumStored==r.checksumExpected);
    r.mode=dec[6];
    r.shot=dec[7];
    r.difficultyOrSpell=detail::readLE<uint32_t>(dec,8);
    r.date=detail::sanitizeAscii(dec,20,9);
    r.playerName=detail::sanitizeAscii(dec,29,9);
    r.totalScore=detail::readLE<uint32_t>(dec,40);
    float slow=detail::readLE<float>(dec,52);
    r.slowRate=std::isfinite(slow) && slow>=0.f && slow<=100.f ? slow:0.f;
    if(version>=0x0200u) r.buildTag=detail::sanitizeAscii(dec,72,8);

    std::array<std::pair<int,size_t>,7> active{};
    size_t activeCount=0;
    for(int i=0;i<7;++i) {
        uint64_t off=detail::readLE<uint64_t>(dec,stageTableOff+size_t(i)*8u);
        if(!off) continue;
        if(off<minHeader || off>dec.size()-32u) throw std::runtime_error("Invalid stage offset in replay.");
        if(activeCount>0 && off<=active[activeCount-1].second)
            throw std::runtime_error("Non-increasing stage offsets in replay.");
        active[activeCount++]={i+1,size_t(off)};
    }
    if(activeCount==0) throw std::runtime_error("Replay contains no stage segments.");

    for(size_t idx=0;idx<activeCount;++idx) {
        const int stageNum=active[idx].first;
        const size_t off=active[idx].second;
        const size_t endOff=idx+1<activeCount ? active[idx+1].second:dec.size();
        if(endOff<off+44u) throw std::runtime_error("Truncated stage segment in replay.");
        const size_t streamBytes=endOff-(off+32u);
        if(streamBytes%12u!=0) throw std::runtime_error("Misaligned 12-byte input stream in replay.");
        const size_t recordCount=streamBytes/12u;

        StageData st;
        st.stageNumber=stageNum;
        st.endScore=detail::readLE<uint32_t>(dec,off+0);
        st.rngSeed=detail::readLE<uint32_t>(dec,off+8);
        st.startPower=int(dec[off+12]);
        st.startLives=int(dec[off+13]);
        st.startBombs=int(dec[off+14]);
        st.rank=int(dec[off+15]);

        const size_t streamOff=off+32u;
        const uint32_t sentinel=detail::readLE<uint32_t>(dec,endOff-12u);
        if(sentinel!=kEndSentinel) throw std::runtime_error("Replay stage segment missing end sentinel.");

        st.records.reserve(recordCount-1);
        uint32_t prevFrame=0, prevKeys=0;
        int prevX=0, prevY=0;
        uint32_t lastDirChangeFrame=0;
        bool hasPrev=false;
        for(size_t ri=0;ri+1<recordCount;++ri) {
            InputRecord rec;
            rec.frame=detail::readLE<uint32_t>(dec,streamOff+ri*12u);
            rec.keys=detail::readLE<uint32_t>(dec,streamOff+ri*12u+4u);
            rec.aux=detail::readLE<uint32_t>(dec,streamOff+ri*12u+8u);
            if(rec.frame>=kEndSentinel || (hasPrev && rec.frame<prevFrame))
                throw std::runtime_error("Invalid frame sequence.");
            st.actions+=std::popcount((rec.keys&~prevKeys)&(kUp|kDown|kLeft|kRight|kFocus|kShot|kBomb));
            if(hasPrev && rec.frame>=prevFrame) {
                const uint32_t span=rec.frame-prevFrame;
                if(prevKeys&kFocus) st.focusFrames+=span;
                if(prevKeys&kShot) st.shootFrames+=span;
                if(prevKeys==0 && span>=45u) {
                    GapKind kind=GapKind::Pause;
                    if(span>=60u && span<=62u) { kind=GapKind::Death; ++st.deathCount; }
                    else if(stageNum==5 && span>=70u && span<=170u) { kind=GapKind::TimeStop; ++st.timeStopCount; }
                    else ++st.pauseCount;
                    st.gaps.push_back({prevFrame,rec.frame,span,kind});
                }
            }
            if((rec.keys&kBomb) && !(prevKeys&kBomb)) {
                bool dialogue=(rec.keys&(kSkip|kMenu))==(kSkip|kMenu);
                st.bombs.push_back({rec.frame,dialogue});
                if(dialogue) ++st.dialoguePulses;
                else ++st.bombPresses;
            }
            const int dx=detail::dirAxisX(rec.keys);
            const int dy=detail::dirAxisY(rec.keys);
            if(hasPrev) {
                const bool xFlip=(dx!=0 && prevX!=0 && dx==-prevX);
                const bool yFlip=(dy!=0 && prevY!=0 && dy==-prevY);
                if((xFlip || yFlip) && rec.frame>=lastDirChangeFrame && rec.frame-lastDirChangeFrame<=2u)
                    ++st.quickReversals;
                if(dx!=prevX || dy!=prevY) lastDirChangeFrame=rec.frame;
            }
            prevFrame=rec.frame;
            prevKeys=rec.keys;
            prevX=dx;
            prevY=dy;
            hasPrev=true;
            st.records.push_back(rec);
        }
        st.totalFrames=prevFrame;
        if(st.totalFrames>0) {
            st.focusRatio=float(double(st.focusFrames)/double(st.totalFrames));
            st.reversalsPerMinute=float(double(st.quickReversals)*3600.0/double(st.totalFrames));
        }
        r.stages.push_back(std::move(st));
    }
    if(source) *source={std::move(dec),key18};
    return r;
}

inline Replay parseFile(const std::filesystem::path& path,Source* source=nullptr) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if(!in) throw std::runtime_error("Cannot open replay file: "+path.string());
    const auto sz=in.tellg();
    if(sz<120 || sz>64*1024*1024) throw std::runtime_error("Invalid replay file size.");
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    in.seekg(0);
    in.read(reinterpret_cast<char*>(buf.data()),sz);
    if(!in) throw std::runtime_error("Incomplete replay file read.");
    auto utf=path.filename().u8string();
    Replay r=parseBytes(buf,std::string(utf.begin(),utf.end()),source);
    r.filePath=path;
    return r;
}

inline Comparison compare(const Replay& a,const Replay& b) {
    Comparison c;
    c.scoreDelta=int64_t(b.totalScore)-int64_t(a.totalScore);
    c.deathDelta=b.totalDeaths()-a.totalDeaths();
    c.bombDelta=b.totalBombPresses()-a.totalBombPresses();
    c.timeStopDelta=b.totalTimeStops()-a.totalTimeStops();
    c.pauseDelta=b.totalPauses()-a.totalPauses();
    c.slowDelta=b.slowRate-a.slowRate;
    c.focusDeltaPct=(b.overallFocusRatio()-a.overallFocusRatio())*100.f;
    c.reversalsDelta=b.overallReversalsPerMin()-a.overallReversalsPerMin();
    c.frameDelta=int64_t(b.totalFrames())-int64_t(a.totalFrames());
    for(int num=1;num<=7;++num) {
        const StageData* sa=nullptr;
        const StageData* sb=nullptr;
        for(const auto& s:a.stages) if(s.stageNumber==num) sa=&s;
        for(const auto& s:b.stages) if(s.stageNumber==num) sb=&s;
        if(!sa && !sb) continue;
        StageComparison sc;
        sc.stageNumber=num;
        sc.inA=sa!=nullptr; sc.inB=sb!=nullptr;
        if(sa && sb) {
            sc.scoreDelta=int64_t(sb->endScore)-int64_t(sa->endScore);
            sc.deathDelta=sb->deathCount-sa->deathCount;
            sc.bombDelta=sb->bombPresses-sa->bombPresses;
            sc.frameDelta=int64_t(sb->totalFrames)-int64_t(sa->totalFrames);
            sc.focusDeltaPct=(sb->focusRatio-sa->focusRatio)*100.f;
        }
        c.stages.push_back(sc);
    }
    return c;
}

inline std::vector<std::filesystem::path> listReplays(const std::filesystem::path& replayDir) {
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    if(replayDir.empty() || !std::filesystem::is_directory(replayDir,ec)) return files;
    for(const auto& entry:std::filesystem::directory_iterator(replayDir,ec)) {
        if(ec || !entry.is_regular_file(ec)) continue;
        auto ext=entry.path().extension().string();
        std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char ch){ return char(std::tolower(ch)); });
        if(ext==".rpy") files.push_back(entry.path());
    }
    std::sort(files.begin(),files.end(),[](const auto& a,const auto& b){
        return a.filename().string()>b.filename().string();
    });
    return files;
}

inline std::string formatReport(const Replay& r,const Replay* other=nullptr) {
    std::ostringstream out;
    out<<"Replay: "<<(r.fileName.empty() ? "(memory)":r.fileName)
       <<"  ver=0x"<<std::hex<<r.version<<std::dec
       <<"  "<<shotName(r.shot)<<"  "<<difficultyName(r.difficulty(),r.isSpellPractice(),r.spellId())<<'\n';
    out<<"Date: "<<r.date<<"  Score: "<<formatNumber(r.totalScore)
       <<"  Slow: "<<std::fixed<<std::setprecision(2)<<r.slowRate<<"%"
       <<"  Miss: "<<r.totalDeaths()<<"  TimeStop: "<<r.totalTimeStops()
       <<"  Pause: "<<r.totalPauses()<<"  BombInputs: "<<r.totalBombPresses()
       <<"  DialogueX: "<<r.totalDialoguePulses()
       <<"  Focus: "<<std::setprecision(1)<<(r.overallFocusRatio()*100.f)<<"%"
       <<"  APM: "<<r.apm()<<"  Rev/min: "<<r.overallReversalsPerMin()<<'\n';
    if(!r.buildTag.empty()) out<<"BuildTag: "<<r.buildTag<<'\n';
    for(const auto& s:r.stages) {
        out<<"  "<<stageName(s.stageNumber)
           <<"  score="<<formatNumber(s.endScore)
           <<"  start(P="<<s.startPower<<" L="<<s.startLives<<" B="<<s.startBombs<<")"
           <<"  len="<<formatClock(s.totalFrames)<<" ("<<s.totalFrames<<"f)"
           <<"  miss="<<s.deathCount<<" ts="<<s.timeStopCount<<" pause="<<s.pauseCount
           <<"  x="<<s.bombPresses<<" dlg="<<s.dialoguePulses
           <<"  focus="<<std::setprecision(1)<<(s.focusRatio*100.f)<<"%"
           <<"  APM="<<s.apm()<<" shift_s="<<s.focusFrames/60.f<<"  rev/m="<<s.reversalsPerMinute<<'\n';
        for(const auto& g:s.gaps) {
            out<<"    gap "<<gapLabel(g.kind,0)<<": f="<<g.startFrame<<".."<<g.endFrame
               <<" ("<<g.length<<"f, "<<formatClock(g.startFrame)<<")\n";
        }
    }
    if(other) {
        auto c=compare(r,*other);
        out<<"\nCompare A ("<<r.fileName<<") -> B ("<<other->fileName<<"):\n"
           <<"  Score delta: "<<(c.scoreDelta>=0 ? "+":"")<<formatNumber(c.scoreDelta)<<'\n'
           <<"  Miss delta: "<<(c.deathDelta>=0 ? "+":"")<<c.deathDelta<<'\n'
           <<"  Bomb input delta: "<<(c.bombDelta>=0 ? "+":"")<<c.bombDelta<<'\n'
           <<"  Slow delta: "<<std::setprecision(2)<<(c.slowDelta>=0 ? "+":"")<<c.slowDelta<<"%\n"
           <<"  Focus delta: "<<std::setprecision(1)<<(c.focusDeltaPct>=0 ? "+":"")<<c.focusDeltaPct<<" pp\n"
           <<"  Reversals/min delta: "<<(c.reversalsDelta>=0 ? "+":"")<<c.reversalsDelta<<'\n';
    }
    return out.str();
}
} // namespace replay
