#pragma once
// Included after AppState. All input here is local to the Studio window.
namespace studio {
namespace fs=std::filesystem;
constexpr ImVec4 mint{.44f,.92f,.82f,1},plum{.81f,.68f,1,1},amber{1,.76f,.40f,1};
template<class F> void attempt(std::string& msg,F fn) {
    try {fn();} catch(const std::exception& e){msg=e.what();}
}
inline bool option(const char* label,bool selected,float width=0) {
    if(selected) ImGui::PushStyleColor(ImGuiCol_Button,ImVec4{.34f,.23f,.59f,1});
    bool pressed=ImGui::Button(label,{width,0});
    if(selected) ImGui::PopStyleColor();
    return pressed;
}
inline void drawLog(AppState& app) {
    if(!ImGui::CollapsingHeader("overlay.log  /  ostatnie wpisy")) return;
    if(ImGui::GetTime()-app.logUpdated>=1) {
        app.logUpdated=ImGui::GetTime();
        std::ifstream in(app.stateDir/L"overlay.log",std::ios::binary|std::ios::ate);
        app.logText.clear();
        if(in) {
            auto size=std::streamoff(in.tellg());
            in.seekg(std::max<std::streamoff>(0,size-32768));
            std::string s; if(size>32768) std::getline(in,s);
            std::vector<std::string> lines;
            while(std::getline(in,s)) lines.push_back(s);
            for(auto i=lines.rbegin();i!=lines.rend() && i-lines.rbegin()<100;++i) app.logText+=*i+"\n";
        } else app.logText="Brak overlay.log";
    }
    ImGui::BeginChild("log",{0,162},true,ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::TextUnformatted(app.logText.c_str());
    ImGui::EndChild();
}
inline void pad(uint32_t mask,const char* name,ImU32 accent) {
    auto o=ImGui::GetCursorScreenPos();auto* dl=ImGui::GetWindowDrawList();
    float width=std::max(32.f,(ImGui::GetContentRegionAvail().x-42)/7.f);
    ImGui::Dummy({0,24});
    dl->AddText({o.x,o.y+3},accent,name);
    constexpr const char* labels[]={"↑","↓","←","→","Z","X","Shift"};
    for(int i=0;i<7;++i) {
        bool on=(mask&edit::lanes[i])!=0;
        float x=o.x+40+i*width;
        dl->AddRectFilled({x,o.y},{x+width-4,o.y+24},on?accent:board::lineColor,4);
        float offset=std::max(0.f,(width-4-ImGui::CalcTextSize(labels[i]).x)*.5f);
        dl->AddText({x+offset,o.y+3},on?board::dark:board::white,labels[i]);
    }
}
inline void drawGhost(board::View v,const tas::Report& r,int current) {
    auto paint=[&](const std::vector<Vec>& path,ImU32 color,float radius) {
        if(path.empty()) return;
        int n=int(path.size())-1;
        int stride=1+n/600;
        for(int i=0;i<n;i+=stride) v.line(path[i],path[std::min(n,i+stride)],(color&0xffffff)|0x59000000,1.1f);
        int last=std::clamp(current,0,n);
        for(int i=std::max(1,last-35);i<=last;++i) v.line(path[i-1],path[i],color,2);
        v.circle(path[last],radius,color,false);
        v.circle(path.back(),2.5f,color);
    };
    paint(r.originalPath,board::gold,8);
    paint(r.bestPath,board::aqua,5);
    v.text({8,411},"A / SIM",board::gold);v.text({90,411},"TAS",board::aqua);
}
inline void preview(AppState& app) {
    auto& p=app.player;auto& u=app.tools;
    auto& t=p.track();
    auto fr=p.a.tape.get(p.f);
    if(p.bot && fr) p.predict();
    auto avail=ImGui::GetContentRegionAvail();
    bool split=u.split && !p.b.xy.empty();
    int count=split?2:1;
    float sc=std::max(.23f,std::min(avail.x/(384.f*count),(avail.y-(u.cinema?35.f:176.f))/448.f));
    auto left=ImGui::GetCursorScreenPos();left.x+=(avail.x-384*sc*count)*.5f;
    ImGui::Dummy({0,448*sc});
    for(int col=0;col<count;col++) {
    auto o=left;o.x+=384*sc*col;
    ImVec2 end{o.x+384*sc,o.y+448*sc};
    if(ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(o,end)) {
        auto m=ImGui::GetMousePos();float w=ImGui::GetIO().MouseWheel;
        float z=u.zoom;u.zoom=std::clamp(z*std::pow(1.25f,w),1.f,8.f);
        u.center.x+=(m.x-o.x-192*sc)/sc*(1/z-1/u.zoom);
        u.center.y+=(m.y-o.y-224*sc)/sc*(1/z-1/u.zoom);
        if(ImGui::IsMouseDragging(0)) {auto d=ImGui::GetIO().MouseDelta;u.center.x-=d.x/(sc*u.zoom);u.center.y-=d.y/(sc*u.zoom);}
    }
    u.center.x=std::clamp(u.center.x,192/u.zoom,384-192/u.zoom);
    u.center.y=std::clamp(u.center.y,224/u.zoom,448-224/u.zoom);
    board::View v{ImGui::GetWindowDrawList(),{o.x+sc*(192-u.center.x*u.zoom),o.y+sc*(224-u.center.y*u.zoom)},sc*u.zoom};
    v.dl->PushClipRect(o,end,true);
    auto layer=u.options(p);layer.ghost&=!split;
    if(col) {board::playback(v,p.b,p.a,p.f,layer);fr=p.b.tape.get(p.f);}
    else board::playback(v,p.a,p.b,p.f,layer);
    if(!col && app.tasGhost) {
        auto r=app.tasJob.snapshot();
        if(r && app.matches(*r) && p.f>=r->startFrame && p.f<=r->endFrame) drawGhost(v,*r,p.f-r->startFrame);
    }
    if(!col && p.bot && p.predicted==p.f) {
        auto& path=p.decision.path;
        for(int j=1;j<path.count;++j) v.line(path.points[j-1],path.points[j],board::gold,2);
    }
    v.dl->PopClipRect();
    v.dl->AddRect(o,end,IM_COL32(79,71,112,255));
    if(split)v.dl->AddText({o.x+4,end.y-21},board::white,col?"B":"A");
    if(ImGui::IsMouseHoveringRect(o,end))board::inspect(v,fr);
    }
    if(u.cinema) {ImGui::Text("S%d   %s   f %d   |   %.2fx   |   Esc",t.number,replay::formatClock(p.f).c_str(),p.f,deck::Player::speeds[p.tempo]);return;}
    if(auto frame=p.a.tape.get(p.f)) {
        float closestShot=1e6f;
        for(auto& b:frame->bullets) if(b.state==1) closestShot=std::min(closestShot,std::hypot(b.p.x-p.a.xy[p.f].x,b.p.y-p.a.xy[p.f].y)-b.radius-frame->radius);
        if(closestShot<1e5f) ImGui::Text("Najbliższy pocisk   %.2f px",closestShot);
    }
    pad(p.take ? p.liveKeys:t.keys[p.f],p.take?"SIM":"A",board::aqua);
    if(p.bot && p.predicted==p.f) pad(p.choice,"Bot",board::gold);
    auto s=p.take ? p.liveStats:t.stats.recent(p.f);
    ImGui::Text("APM %.0f   |   zwroty/min %.1f   |   Shift %.0f%%",s.apm(),s.rate(),s.focus());
    ImGui::TextDisabled("Ostatnie %.1f s   |   x %.1f   y %.1f",s.frames/60.f,p.a.xy[p.f].x,p.a.xy[p.f].y);
    if(p.bot && p.predicted==p.f) ImGui::Text("Bot 1CC   safe %d   margines %.1f",p.decision.safeFrames,p.decision.margin);
    if(!p.a.measured(p.f)) ImGui::TextColored(amber,"SIM  /  pozycja przybliżona");
    else ImGui::TextColored(mint,"REC  /  pozycja z nagrania");
    if(!p.a.tape.rec) ImGui::TextDisabled("Pociski i karty   >   Karty i duch   >   Nagranie A");
    if(p.contact>=0) ImGui::TextColored(amber,"Pierwszy kontakt w próbie   f %d",p.contact);
    if(p.ghost && p.f<int(p.b.xy.size())) ImGui::TextColored(plum,"B   %s",p.b.measured(p.f)?"nagranie":"przybliżony duch");
}

inline void undo(AppState& app,bool redo) {
    auto& p=app.player;
    int idx=p.idx,f=p.f;
    if(!p.doc.history(redo,idx,f)) return;
    if(idx!=p.idx) p.select(idx,*app.replayA,app.other());
    else p.rebuild(*app.replayA,app.other());
    p.seek(f);p.stroke.reset();p.contact=p.forkAt=-1;
}
inline void afterEdit(AppState& app) {
    auto& p=app.player;
    p.playing=false;p.contact=p.forkAt=-1;
    p.rebuild(*app.replayA,app.other());
    p.message="Zmieniono klawisze. Wynik i przebieg gry mogą się zmienić.";
}
inline void piano(AppState& app) {
    auto& p=app.player; auto& k=p.track().keys;
    int n=p.n(),visible=std::min(n,p.width);
    if(!visible) return;
    if(p.follow && !p.stroke) p.start=std::clamp(p.f-visible/3,0,n-visible);
    p.start=std::clamp(p.start,0,n-visible);
    ImGui::TextColored(plum,"Piano roll");
    ImGui::SameLine();ImGui::SetNextItemWidth(145);
    if(ImGui::SliderInt("##zoom",&p.width,16,360,"%d f",ImGuiSliderFlags_AlwaysClamp)) p.follow=true;
    ImGui::SameLine();ImGui::SetNextItemWidth(-1);
    if(ImGui::SliderInt("##pan",&p.start,0,n-visible,"od %d f",ImGuiSliderFlags_AlwaysClamp)) {p.follow=false;p.playing=false;}
    constexpr float left=53,row=22,head=23;
    float w=std::max(130.f,ImGui::GetContentRegionAvail().x),cell=(w-left)/visible;
    auto o=ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##piano",{w,head+7*row});
    auto* dl=ImGui::GetWindowDrawList();
    auto mouse=ImGui::GetMousePos();
    auto col=[&](int f){return o.x+left+cell*(f-p.start);};
    app.pianoOrigin={o.x+left,o.y+head};
    app.pianoCell=cell;
    if(!ImGui::IsMousePosValid(&mouse)) {p.stroke.reset();mouse=o;}
    auto frame=p.start+int(std::clamp(std::floor((mouse.x-o.x-left)/cell),0.f,float(visible-1)));
    int line=int(std::clamp(std::floor((mouse.y-o.y-head)/row),-1.f,7.f));
    auto& io=ImGui::GetIO();
    bool hover=ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && mouse.x>=o.x+left;
    if(hover && !p.take) {
        if(line>=0 && line<7) ImGui::SetTooltip("f %d   0x%03X",frame,k[frame]);
        if(ImGui::IsMouseClicked(0)) {
            p.playing=false;p.follow=false;
            edit::Stroke s; s.anchor=frame;
            if(line<0 || io.KeyShift) {s.mode=edit::Gesture::Select;p.f=frame;}
            else if(line<7) {
                s.mask=edit::lanes[line];
                if(k[frame]&s.mask) {
                    auto [a,b]=edit::runAt(k,frame,s.mask);
                    s.begin=a;s.end=b;
                    bool edgeL=mouse.x-col(a)<std::min(5.f,(b-a)*cell*.26f);
                    bool edgeR=col(b)-mouse.x<std::min(5.f,(b-a)*cell*.26f);
                    s.mode=io.KeyCtrl ? edit::Gesture::Right : edgeL?edit::Gesture::Left:edgeR?edit::Gesture::Right:edit::Gesture::Move;
                }
            }
            p.stroke=s;
        }
        if(ImGui::IsMouseClicked(1) && line>=0 && line<7) {
            auto bit=edit::lanes[line];
            auto [a,b]=edit::runAt(k,frame,bit);
            if(p.doc.apply(p.idx,[&](auto& keys){for(int i=a;i<b;++i) keys[i]&=~bit;})) afterEdit(app);
        }
    }
    if(p.stroke) {
        if(io.AppFocusLost || ImGui::IsKeyPressed(ImGuiKey_Escape,false)) p.stroke.reset();
        else {
            auto [a,b]=p.stroke->range(frame,n);
            if(p.stroke->mode==edit::Gesture::Select) {
                p.f=frame;
                if(frame!=p.stroke->anchor || io.KeyShift) {p.lo=a;p.hi=b-1;}
            }
            if(!ImGui::IsMouseDown(0)) {
                if(p.doc.apply(p.idx,[&](auto& keys){p.stroke->apply(keys,frame);})) afterEdit(app);
                p.stroke.reset();
            }
        }
    }
    constexpr const char* names[]={"↑","↓","←","→","Z","X","Shift"};
    constexpr ImU32 colors[]={board::aqua,board::aqua,IM_COL32(108,186,255,255),IM_COL32(108,186,255,255),board::violet,board::danger,board::gold};
    auto bottom=o.y+head+7*row;
    dl->AddRectFilled(o,{o.x+w,bottom},board::dark,4);
    for(int y=0;y<7;++y) {
        float basis=o.y+head+y*row;
        dl->AddText({o.x+7,basis+2},colors[y],names[y]);
        dl->AddLine({o.x,basis},{o.x+w,basis},board::lineColor);
    }
    dl->PushClipRect({o.x+left,o.y},{o.x+w,bottom},true);
    dl->AddRectFilled({col(p.lo),o.y},{col(p.hi+1),bottom},IM_COL32(136,103,198,26));
    int stride=cell>10?5:cell>5?10:cell>2?30:60;
    for(int i=p.start;i<p.start+visible;++i) {
        if(i%stride==0) {
            dl->AddLine({col(i),o.y},{col(i),bottom},IM_COL32(70,63,97,170));
            dl->AddText({col(i)+2,o.y+2},IM_COL32(170,165,200,255),std::to_string(i).c_str());
        } else if(cell>=9) dl->AddLine({col(i),o.y+head},{col(i),bottom},board::lineColor);
    }
    for(int y=0;y<7;++y) {
        float top=o.y+head+y*row+3;
        for(int i=p.start;i<p.start+visible;) {
            if(!(k[i]&edit::lanes[y])) {++i;continue;}
            int a=i;
            while(i<p.start+visible && (k[i]&edit::lanes[y])) ++i;
            dl->AddRectFilled({col(a),top},{col(i)-.4f,top+row-6},colors[y],2);
        }
        if(p.stroke && p.stroke->mask==edit::lanes[y]) {
            auto [a,b]=p.stroke->range(frame,n);
            dl->AddRect({col(a),top-1},{col(b),top+row-5},board::white,2,0,2);
        }
    }
    dl->AddLine({col(p.f)+cell*.5f,o.y},{col(p.f)+cell*.5f,bottom},board::white,1.8f);
    dl->PopClipRect();
    ImGui::TextDisabled("LPM rysuj lub przesuń   |   krawędź zmienia długość   |   PPM usuń   |   Shift + przeciągnij zaznacza");
}

inline void rangeControls(deck::Player& p) {
    auto n=p.n();
    if(ImGui::Button("Od")) {p.lo=p.f;p.hi=std::max(p.hi,p.lo);}
    ImGui::SameLine(); ImGui::SetNextItemWidth(108);
    if(ImGui::InputInt("##lo",&p.lo)) {p.lo=std::clamp(p.lo,0,n-1);p.hi=std::max(p.hi,p.lo);}
    ImGui::SameLine();
    if(ImGui::Button("Do")) {p.hi=p.f;p.lo=std::min(p.lo,p.hi);}
    ImGui::SameLine(); ImGui::SetNextItemWidth(108);
    if(ImGui::InputInt("##hi",&p.hi)) {p.hi=std::clamp(p.hi,0,n-1);p.lo=std::min(p.lo,p.hi);}
    ImGui::SameLine();
    if(ImGui::Button("Cała plansza")) {p.lo=0;p.hi=n-1;}
    ImGui::SameLine();
    if(ImGui::Button("10 s wstecz")) {p.hi=p.f;p.lo=std::max(0,p.f-599);}
    ImGui::SameLine();ImGui::TextDisabled("%.2f s",(p.hi-p.lo+1)/60.f);
}
inline void editTools(AppState& app) {
    auto& p=app.player;auto& doc=p.doc;
    piano(app);
    ImGui::BeginDisabled(p.take!=0);
    if(ImGui::Button("Kopiuj")) doc.copy(p.idx,p.lo,p.hi+1);
    ImGui::SameLine();ImGui::BeginDisabled(doc.clipboard.empty());
    if(ImGui::Button("Wklej od kursora")) {doc.paste(p.idx,p.f);afterEdit(app);}
    ImGui::EndDisabled();
    ImGui::SameLine();ImGui::BeginDisabled(doc.past.empty());
    if(ImGui::Button("Cofnij  Ctrl+Z")) undo(app,false);
    ImGui::EndDisabled(); ImGui::SameLine();ImGui::BeginDisabled(doc.future.empty());
    if(ImGui::Button("Ponów  Ctrl+Y")) undo(app,true);
    ImGui::EndDisabled();
    ImGui::TextDisabled("W zaznaczeniu");
    for(auto [label,tool]:{std::pair{"Dialog 0x303",edit::Tool::Dialogue},{"Usuń bomby",edit::Tool::Bomb},
                           {"Wygładź zygzaki",edit::Tool::Smooth},{"Wyczyść pad",edit::Tool::Clear}}) {
        ImGui::SameLine();
        if(ImGui::Button(label)) {
            if(doc.apply(p.idx,[&](auto& k){edit::filter(k,p.lo,p.hi+1,tool);})) afterEdit(app);
            else p.message="W tym zakresie nie ma takich zmian.";
        }
    }
    ImGui::SetNextItemWidth(109);
    if(ImGui::InputText("Gracz",doc.name,sizeof(doc.name))) doc.unsaved=true;
    ImGui::SameLine();ImGui::SetNextItemWidth(100);
    if(ImGui::InputText("MM/DD/RR",doc.date,sizeof(doc.date))) doc.unsaved=true;
    ImGui::SameLine();
    auto save=[&](int only){attempt(p.message,[&]{p.message=pathUtf8(doc.save(*app.replayA,app.destination(),only));});};
    if(ImGui::Button("Zapisz kopię .rpy")) save(-1);
    ImGui::SameLine();
    if(ImGui::Button("Tylko plansza")) save(p.idx);
    ImGui::EndDisabled();
}
} // namespace studio
