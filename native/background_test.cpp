// Paired test. No input is sent to Windows. Both pilots start from the same
// measured position, then advance independently through the same captured field.
#include "studio_training.hpp"
#include "controls.hpp"
#include <iostream>
struct PilotRun {
    AutoPilot pilot;
    Vec pos{};
    int frames=0,shoot=0;
    bool alive=true;
    float clearance=10000;
    uint32_t step(const capture::Frame& f,bool background) {
        navigation::Decision move;
        auto keys=deck::botKeys(pilot,f,pos,move);
        if(background) {
            auto d=move.direction;
            auto bits=(d.x<0?1u:d.x>0?4u:0u)|(d.y<0?2u:d.y>0?8u:0u)|
                      (keys&replay::kShot?16u:0u)|(move.focus?32u:0u);
            controls::setVirtualKeys(bits,255);
            uint8_t dik[256],vk[256];std::memset(dik,128,256);std::memset(vk,128,256);
            controls::applyDirectInputKeys(dik,false);controls::applyVirtualKeys(vk,false);
            for(size_t i=0;i<8;i++) if(vk[controls::laneVk[i]]!=dik[controls::laneDik[i]])
                throw std::runtime_error("Key mapping disagreement");
            keys=deck::buttons({int(!!dik[0xcd])-int(!!dik[0xcb]),int(!!dik[0xd0])-int(!!dik[0xc8])},
                               dik[0x2a]!=0,dik[0x2c]!=0);
        }
        auto to=deck::advance(pos,keys,(keys&replay::kFocus)?f.slow:f.fast);
        clearance=std::min(clearance,deck::swept(f,pos,to));
        if(clearance<=0) alive=false;
        if(alive) ++frames;
        shoot+=(keys&replay::kShot)!=0;
        pos=to;return keys;
    }
};
int main(int argc,char** argv) try {
    int samples=0,passed[2]{},frames[2]{},shots[2]{},actions=0,diffs=0;
    auto compare=[&](auto& v,size_t start,size_t n) {
        PilotRun a,b;a.pos=b.pos=v[start].player;
        for(size_t i=0;i<n;++i) {
            const auto& f=v[start+i];
            auto x=a.step(f,false),y=b.step(f,true);
            ++actions;
            if(x!=y || a.clearance!=b.clearance || a.alive!=b.alive) ++diffs;
            if(!a.alive && !b.alive) break;
        }
        ++samples;passed[0]+=a.alive;passed[1]+=b.alive;
        frames[0]+=a.frames;frames[1]+=b.frames;shots[0]+=a.shoot;shots[1]+=b.shoot;
    };
    for(int file=1;file<argc;++file) {
        auto r=blackbox_player::loadFile(argv[file]);
        auto& v=r.frames;
        for(size_t i=0;i<v.size();) {
            size_t start=i;
            while(i<v.size() && i-start<120 && v[i].scene==2 && !v[i].dialogue && v[i].playerState==0 &&
                v[i].fast>0 && v[i].slow>0 && (i==start || v[i].frame==v[i-1].frame+1)) ++i;
            if(i-start>=20) compare(v,start,i-start);
            if(i==start) ++i;
        }
    }
    if(argc==1) for(int i=0;i<8;++i) {
        training::Sample v; for(int t=0;t<120;++t) v.push_back(training::wave(i,t));
        compare(v,0,v.size());
    }
    std::cout<<"pairs="<<samples<<" passed="<<passed[0]<<"/"<<passed[1]<<" frames="<<frames[0]<<"/"<<frames[1]
             <<" shot="<<shots[0]<<"/"<<shots[1]<<" decisions="<<actions<<" differences="<<diffs<<"\n";
    return !samples || diffs;
} catch(const std::exception& e){std::cerr<<e.what();return 1;}
