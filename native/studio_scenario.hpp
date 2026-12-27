#pragma once
#include "studio_training.hpp"

namespace scenario {
struct Source {
    bool laser=false,follow=true;
    Vec pos{192,90};
    int start=0,length=480,period=40,count=20,warning=50;
    float speed=2.7f,angle=0,spin=.35f,size=4;
    static Source beam() {
        Source e;e.laser=true;e.start=100;e.length=200;e.angle=30;e.spin=.4f;e.size=18;
        return e;
    }
};
struct Pattern {
    int length=600;
    Vec spawn{192,384},boss{192,90};
    float amplitude=76;
    int period=360;
    bool enabled=true;
    std::vector<Source> parts{Source{},Source::beam()};
    Vec bossAt(int t) const {
        return {std::clamp(boss.x+amplitude*std::sin(6.283185307f*t/period),8.f,376.f),boss.y};
    }
    void validate() const {
        auto check=[](bool pass){if(!pass)throw std::runtime_error("Nieprawidłowe dane scenariusza.");};
        auto xy=[&](Vec p){check(p.x>=8 && p.x<=376 && p.y>=16 && p.y<=432);};
        xy(spawn);xy(boss);
        check(length>=60 && length<=7200 && period>=60 && period<=1800 && amplitude>=0 && amplitude<=180 && parts.size()<=16);
        for(auto& e:parts) {
            xy(e.pos);
            check(e.start>=0 && e.start<length && e.length>=1 && e.length<=length-e.start &&
                  e.period>=5 && e.period<=300 && e.count>=1 && e.count<=64 &&
                  e.warning>=0 && e.warning<e.length && e.speed>=.5f && e.speed<=12 &&
                  e.angle>=-360 && e.angle<=360 && e.spin>=-4 && e.spin<=4 && e.size>=1 && e.size<=48);
        }
    }
    capture::Frame at(int t) const {
        capture::Frame f;
        f.frame=t+1;f.scene=2;f.fast=4;f.slow=2;f.radius=1.25f;f.difficulty=3;f.power=128;f.player=spawn;
        if(enabled) f.enemies.push_back({bossAt(t),subtract(bossAt(t+1),bossAt(t)),{42,42},3000,true,true,true});
        constexpr float rad=.01745329252f;
        for(unsigned id=0;id<parts.size();++id) {
            const auto& e=parts[id];
            int elapsed=t-e.start;
            if(elapsed<0) continue;
            auto origin=[&](int i){return e.follow && enabled?bossAt(i):e.pos;};
            if(e.laser) {
                if(elapsed>=e.length) continue;
                Laser l;l.slot=id;l.angle=(e.angle+elapsed*e.spin)*rad;l.turn=e.spin*rad;
                l.origin=origin(t);l.drift=subtract(origin(t+1),l.origin);l.width=e.size;
                l.end=l.maxLength=640;l.phase=elapsed<e.warning?0:1;l.startTime=e.warning;
                l.duration=e.length-e.warning-1;l.timer=l.phase?elapsed-e.warning:elapsed;
                f.lasers.push_back(l);
                continue;
            }
            // Reconstruct only rings close enough to intersect the playfield.
            for(int j=std::min(e.length-1,elapsed)/e.period;j>=0 && f.bullets.size()<640;--j) {
                int age=elapsed-j*e.period;
                if(age*e.speed>680) break;
                Vec center=origin(t-age);
                for(int k=0;k<e.count && f.bullets.size()<640;++k) {
                    float a=rad*(360.f*k/e.count+e.angle+e.spin*(elapsed-age));
                    Vec v{std::cos(a)*e.speed,std::sin(a)*e.speed};
                    Vec pos{center.x+age*v.x,center.y+age*v.y};
                    if(pos.x>=-e.size && pos.x<=384+e.size && pos.y>=-e.size && pos.y<=448+e.size)
                        f.bullets.push_back({pos,v,e.size,age,1,0});
                }
            }
        }
        return f;
    }
    std::string encode() const {
        validate();
        std::ostringstream s;
        s<<std::setprecision(9)<<"SCARLET1 "<<length<<" "<<spawn.x<<" "<<spawn.y<<" "
         <<enabled<<" "<<boss.x<<" "<<boss.y<<" "<<amplitude<<" "<<period<<" "<<parts.size()<<"\n";
        for(auto& e:parts) s<<e.laser<<" "<<e.follow<<" "<<e.pos.x<<" "<<e.pos.y<<" "<<e.start<<" "<<e.length
            <<" "<<e.period<<" "<<e.count<<" "<<e.warning<<" "<<e.speed<<" "<<e.angle<<" "<<e.spin<<" "<<e.size<<"\n";
        return s.str();
    }
    std::filesystem::path save(const std::filesystem::path& dir) const {
        auto data=encode();return edit::writeUnique(dir,L"Trening",L".scn",std::vector<uint8_t>(data.begin(),data.end()));
    }
    static Pattern load(const std::filesystem::path& path) {
        Pattern p;std::string magic;size_t n=0;
        std::ifstream in(path);
        if(!in || std::filesystem::file_size(path)>16384 ||
           !(in>>magic>>p.length>>p.spawn.x>>p.spawn.y>>p.enabled>>p.boss.x>>p.boss.y>>p.amplitude>>p.period>>n) ||
           magic!="SCARLET1" || n>16) throw std::runtime_error("Nie rozpoznano pliku SCN.");
        p.parts.resize(n);
        for(auto& e:p.parts) if(!(in>>e.laser>>e.follow>>e.pos.x>>e.pos.y>>e.start>>e.length>>e.period>>e.count>>
            e.warning>>e.speed>>e.angle>>e.spin>>e.size)) throw std::runtime_error("Niepełny zapis SCN.");
        if(in>>magic) throw std::runtime_error("Nieznany fragment SCN.");
        p.validate();return p;
    }
};
struct Editor {
    Pattern pattern;
    int selected=0,place=0,cursor=0;
    bool retry=false;
    int retries=0;
    bool running=false,bot=false,hit=false,finished=false;
    Vec pos=pattern.spawn;
    float margin=10000,clock=0;
    AutoPilot pilot;
    std::string status;
    void reset() {
        pos=pattern.spawn;cursor=0;clock=0;margin=10000;hit=finished=running=false;
        pilot=AutoPilot{};
    }
    void start(bool automatic) {reset();bot=automatic;running=true;}
    void step(uint32_t keys) {
        if(!running) return;
        auto f=pattern.at(cursor);
        navigation::Decision move;
        if(bot) keys=deck::botKeys(pilot,f,pos,move);
        auto next=deck::advance(pos,keys,keys&replay::kFocus?f.slow:f.fast);
        margin=std::min(margin,deck::swept(f,pos,next));
        pos=next;
        hit=margin<=0;finished=!hit && cursor+1==pattern.length;
        if(hit && retry) {++retries;start(bot);return;}
        if(hit || finished) running=false;
        else ++cursor;
    }
};
}
