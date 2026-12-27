#pragma once
#include "studio_player.hpp"
#include "imgui.h"
namespace board {
using capture::Frame;
constexpr auto aqua=IM_COL32(92,235,213,255),violet=IM_COL32(190,147,255,255),
    gold=IM_COL32(255,199,92,255),danger=IM_COL32(255,60,74,255),white=IM_COL32(248,248,255,255),
    dark=IM_COL32(10,11,23,255),lineColor=IM_COL32(39,39,60,255);
struct Layer {bool grid=true,poc=true,hits=true,heat=false,ghost=true;
    ImU32 bullet=IM_COL32(249,125,203,255),beam=IM_COL32(217,76,151,255),enemy=aqua;int forecast=0;};
inline Layer options(const deck::Player& p) {return {p.grid,p.poc,p.hits,p.heat,p.ghost};}

struct View {
    ImDrawList* dl;
    ImVec2 origin;
    float scale;
    ImVec2 pos(Vec p) const {return {origin.x+p.x*scale,origin.y+p.y*scale};}
    void rect(Vec a,Vec b,ImU32 c){dl->AddRectFilled(pos(a),pos(b),c);}
    void line(Vec a,Vec b,ImU32 c,float w=1){dl->AddLine(pos(a),pos(b),c,std::max(1.f,w*scale));}
    void circle(Vec p,float r,ImU32 c,bool fill=true){
        if(fill) dl->AddCircleFilled(pos(p),std::max(1.f,r*scale),c,16);
        else dl->AddCircle(pos(p),std::max(1.f,r*scale),c,16,1.3f);
    }
    void text(Vec at,const char* s,ImU32 c){dl->AddText(pos(at),c,s);}
};
template<class Canvas> void heatmap(Canvas& g,const Frame& f,int horizon=18) {
    constexpr int w=24,h=28;
    float field[h][w]{};
    auto mark=[&](Vec p,float r,float strength) {
        if(p.x < -r-24 || p.x>408+r || p.y < -r-24 || p.y>472+r) return;
        int dx=int(std::clamp(r,0.f,512.f)/16)+2;
        for(int y=std::max(0,int(p.y/16)-dx);y<=std::min(h-1,int(p.y/16)+dx);++y)
            for(int x=std::max(0,int(p.x/16)-dx);x<=std::min(w-1,int(p.x/16)+dx);++x) {
                float d=std::hypot(p.x-(x*16+8),p.y-(y*16+8))-r;
                field[y][x]=std::max(field[y][x],strength*std::clamp((24.f-d)/19.f,0.f,1.f));
            }
    };
    for(int t=0;t<=horizon;t+=3) {
        float s=1.f-t/32.f;
        for(auto& b:f.bullets) if(b.state==1 || t>=3) mark({b.p.x+b.v.x*t,b.p.y+b.v.y*t},b.radius+f.radius,s);
        for(auto& e:f.enemies) if(e.collidable && e.life>0) mark({e.p.x+e.v.x*t,e.p.y+e.v.y*t},
            std::clamp(std::max(e.size.x,e.size.y)/3,1.f,64.f),s);
        for(auto& l:f.lasers) {
            auto [start,stop]=laserWindow(l);
            if(t<start || t>=stop) continue;
            auto [a,b]=laserSegment(l,float(t));
            for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
                float d=pointSegmentDistance({x*16.f+8,y*16.f+8},a,b)-l.width*.25f-f.radius;
                field[y][x]=std::max(field[y][x],s*std::clamp((22.f-d)/18.f,0.f,1.f));
            }
        }
    }
    for(int y=0;y<h;++y) for(int x=0;x<w;++x) if(float v=field[y][x];v>.05f)
        g.rect({x*16.f,y*16.f},{x*16.f+16,y*16.f+16},IM_COL32(int(15+136*v),int(16+24*v),int(33+30*v),255));
}
inline void forecastControl(int& n) {
    constexpr int frames[]{0,10,30,60};
    int i=n==60?3:n==30?2:n==10?1:0;
    ImGui::SetNextItemWidth(90);
    if(ImGui::Combo("Prognoza",&i,"Wył.\0+10 f\0+30 f\0+60 f\0")) n=frames[i];
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Stała prędkość pocisku, aktualny obrót lasera. Złoto oznacza zapowiedź wiązki.");
}
template<class Canvas> void forecast(Canvas& g,const Frame& f,int n) {
    if(n<=0) return;
    for(const auto& b:f.bullets) {
        if(b.state==0 || b.state>=5) continue;
        // SREC1 contains current velocity, but no future re-aim or acceleration parameters.
        Vec stop{b.p.x+n*b.v.x,b.p.y+n*b.v.y};
        g.line(b.p,stop,b.exFlags ? IM_COL32(241,178,101,108):IM_COL32(129,201,255,109),.85f);
        if(stop.x>=0 && stop.y>=0 && stop.x<384 && stop.y<448)
            g.line({stop.x-1.6f,stop.y},{stop.x+1.6f,stop.y},IM_COL32(147,232,255,225),2);
    }
    for(const auto& laser:f.lasers) {
        auto [from,until]=laserWindow(laser);
        if(from>n || until<=from) continue;
        auto at=[&](float t,ImU32 c) {
            auto [a,b]=laserSegment(laser,t);
            g.line(a,b,c,1.5f);
        };
        if(laser.phase==0) at(from,gold);
        float end=std::min(float(n),until-1);
        for(float t=from+5;t<end;t+=5) at(t,IM_COL32(255,132,88,65));
        if(end>from) at(end,IM_COL32(255,120,88,205));
    }
}
template<class Canvas> void scene(Canvas& g,const Frame* fr,const Layer& opt) {
    g.rect({0,0},{384,448},dark);
    if(fr && opt.heat) heatmap(g,*fr);
    if(opt.grid) {
        for(float x=32;x<384;x+=32) g.line({x,0},{x,448},lineColor);
        for(float y=32;y<448;y+=32) g.line({0,y},{384,y},lineColor);
    }
    if(opt.poc) {
        for(float x=0;x<384;x+=16) g.line({x,128},{x+10,128},gold);
        g.text({6,109},"POC 128",gold);
    }
    if(!fr) return;
    forecast(g,*fr,opt.forecast);
    for(auto& e:fr->enemies) {
        auto p=e.p;
        g.circle(p,e.boss?7:4,opt.enemy);
        if(opt.hits && e.collidable) {
            auto a=subtract(p,{e.size.x/3,e.size.y/3});
            auto b=Vec{p.x+e.size.x/3,p.y+e.size.y/3};
            g.line(a,{b.x,a.y},danger); g.line({b.x,a.y},b,danger);
            g.line(b,{a.x,b.y},danger); g.line({a.x,b.y},a,danger);
        }
    }
    for(auto& l:fr->lasers) if(l.phase<2) {
        auto [a,b]=laserSegment(l,0);
        g.line(a,b,l.phase==0?gold:opt.beam,opt.hits ? std::max(l.width*.5f,1.f):1.f);
        if(opt.hits && l.phase==1) g.line(a,b,white);
    }
    for(auto& b:fr->bullets) {
        ImU32 color=b.state!=1?gold:opt.bullet;
        g.circle(b.p,opt.hits?b.radius:1.75f,color,!opt.hits);
    }
}
template<class Canvas> void playback(Canvas& g,const deck::Route& a,const deck::Route& b,int f,const Layer& opt) {
    auto fr=a.tape.get(f);
    scene(g,fr,opt);
    auto trail=[&](const deck::Route& r,ImU32 color,bool ghost) {
        if(f>=int(r.xy.size())) return;
        for(int j=std::max(1,f-45);j<=f;++j) g.line(r.xy[j-1],r.xy[j],color,2);
        auto p=r.xy[f];
        g.circle(p,ghost?8:6,color,false);
        g.circle(p,ghost?4:2.5f,ghost?color:white);
    };
    if(opt.ghost) trail(b,IM_COL32(159,132,255,155),true);
    trail(a,aqua,false);
    g.text({8,7},a.measured(f)?"REC":fr?"SIM + REC":"SIM",a.measured(f)?aqua:gold);
    if(opt.ghost && f<int(b.xy.size())) g.text({8,28},b.measured(f)?"B  REC":"B  SIM",violet);
    if(fr && (fr->spell>=0 || fr->dialogue)) {
        auto title=capture::label(*fr)+"   p"+std::to_string(fr->extraPhase);
        g.text({85,7},title.c_str(),white);
    }
}
inline void inspect(const View& v,const Frame* fr) {
    auto m=ImGui::GetMousePos();
    Vec p{(m.x-v.origin.x)/v.scale,(m.y-v.origin.y)/v.scale};
    if(p.x<0||p.y<0||p.x>384||p.y>448 || !ImGui::IsWindowHovered()) return;
    auto d=fr?deck::distance(p,*fr):1e6f;
    if(d<1e5f) ImGui::SetTooltip("X %.1f   Y %.1f  |  do hitboxa %.1f px",p.x,p.y,d);
    else ImGui::SetTooltip("X %.1f   Y %.1f",p.x,p.y);
}
inline void highlight(View g,const Frame& fr,const deck::Impact& h) {
    if(h.object<0) return;
    if(h.type=='B') {
        auto& b=fr.bullets.at(h.object);
        g.circle(b.p,b.radius,danger); g.circle(b.p,b.radius+6,danger,false);
        g.line(b.p,{b.p.x+5*b.v.x,b.p.y+5*b.v.y},danger,2);
    } else if(h.type=='L') {
        auto& l=fr.lasers.at(h.object);
        auto [a,b]=laserSegment(l,0); g.line(a,b,danger,l.width*.5f+3);
    } else if(h.type=='E') {
        auto& e=fr.enemies.at(h.object);
        Vec half{e.size.x/3,e.size.y/3};
        g.dl->AddRect(g.pos(subtract(e.p,half)),g.pos({e.p.x+half.x,e.p.y+half.y}),danger,0,0,3.f);
    }
}
} // namespace board
