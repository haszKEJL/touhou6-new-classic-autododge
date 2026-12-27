#pragma once
#include "studio_panels.hpp"
#include "studio_scenario_ui.hpp"
#include "studio_analysis_ui.hpp"
namespace studio {
inline void useReview(AppState& app) {
    auto& p=app.player;
    auto& r=app.review;
    if(!app.replayA || !r.active() || p.doc.tracks.empty() || p.track().number!=app.live.number)
        throw std::runtime_error("Wybierz w Replay Edit tę samą planszę z powtórki A.");
    int pos=r.current()->number()+app.liveOffset;
    if(pos<0 || pos>=p.n()) throw std::runtime_error("Dopasuj przesunięcie nagrania do powtórki.");
    capture::Track t;
    t.attach(r.frozen.recording());
    t.offset=app.liveOffset;
    p.tapes[p.track().number]=std::move(t);
    p.rebuild(*app.replayA,app.other());
    p.contact=-1; p.seek(pos);
    p.lo=std::max(0,r.frozen.first()+app.liveOffset);
    p.hi=std::min(p.n()-1,r.frozen.last()+app.liveOffset);
    r.playing=false;
    app.selectedStageIdx=p.idx;p.panel=3;app.tab=3;
    p.message="Dołączono bufor do A w pamięci Studio. Pełne nagranie możesz dołączyć po zatrzymaniu zapisu.";
}
inline capture::SamplePtr reviewBar(AppState& app,const capture::Snapshot& snap,float dt) {
    auto& r=app.review;
    auto& io=ImGui::GetIO();
    if(!snap.latest && !r.active()) return {};
    auto freeze=[&]{if(!r.active()) r.freeze(app.live.freeze());};
    if(ImGui::Button(!r.active()?"Pauza podglądu":r.playing?"Pauza":"Odtwórz",{128,0}) ||
       (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Space,false))) {
        if(r.active()) r.toggle();else freeze();
    }
    ImGui::SameLine();ImGui::SetNextItemWidth(82);
    ImGui::Combo("##liveTempo",&r.tempo,"0.25x\0" "0.5x\0" "1x\0" "2x\0" "4x\0");
    ImGui::SameLine();
    if(ImGui::Button("-2 s")) {freeze();if(r.active()) r.seek(r.current()->number()-120);}
    if(!io.WantTextInput) {
        int step=int(ImGui::IsKeyPressed(ImGuiKey_RightArrow))-int(ImGui::IsKeyPressed(ImGuiKey_LeftArrow));
        if(step) {freeze();r.step(step*(io.KeyShift?10:1));}
    }
    ImGui::SameLine();ImGui::SetNextItemWidth(std::max(128.f,ImGui::GetContentRegionAvail().x-298));
    int first=r.active()?r.frozen.first():snap.first,last=r.active()?r.frozen.last():snap.latest->number();
    int pos=r.active()?r.current()->number():last;
    if(ImGui::SliderInt("##history",&pos,first,last,"f %d",ImGuiSliderFlags_AlwaysClamp)) {freeze();r.seek(pos);}
    ImGui::SameLine();
    ImGui::BeginDisabled(!r.active());
    if(ImGui::Button(app.live.running?"Wróć na żywo":"Ostatnia klatka")) r.freeze({});
    ImGui::SameLine();
    if(ImGui::Button("Bufor do A")) attempt(app.liveMessage,[&]{useReview(app);});
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Zastąp nagranie A tej planszy w edytorze ostatnimi 20 s. Plik na dysku pozostaje bez zmian.");
    ImGui::EndDisabled();
    if(r.active()) {
        r.tick(dt,deck::Player::speeds[r.tempo]);
        ImGui::TextColored(amber,"Bufor   %.2f s   |   Pauza i przewijanie dotyczą tylko podglądu. Gra i nagrywanie działają niezależnie.",(last-first)/60.f);
        return r.current();
    }
    return snap.latest;
}
inline void drawLive(AppState& app,float dt) {
    auto& live=app.live;
    ImGui::BeginChild("monitor",{0,0},true);
    ImGui::TextColored(mint,"th06nc.exe   /   tylko odczyt");
    ImGui::TextWrapped("Wybierz numer planszy. Włącz nagrywanie przed startem planszy, a następnie odtwórz ją w grze. Studio zapisuje obiekty i pozycje, bez obrazu ani dźwięku. Po zmianie planszy rozpocznij następne nagranie.");
    ImGui::BeginDisabled(live.running);
    ImGui::SetNextItemWidth(230);
    if(ImGui::BeginCombo("##number",replay::stageName(app.liveStage))) {
        for(int i=1;i<=7;++i) if(ImGui::Selectable(replay::stageName(i),i==app.liveStage)) app.liveStage=i;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if(ImGui::Button("Połącz")) attempt(app.liveMessage,[&]{app.liveMessage.clear();app.review.freeze({});live.start({},app.liveStage,false);});
    ImGui::SameLine();
    if(ImGui::Button("Nagraj .srec")) attempt(app.liveMessage,[&]{
        app.liveMessage.clear();app.review.freeze({});live.start(app.destination()/L"Recordings",app.liveStage,true);
    });
    ImGui::EndDisabled(); ImGui::SameLine();
    ImGui::BeginDisabled(!live.running);
    if(ImGui::Button("Zatrzymaj")) live.stop();
    ImGui::EndDisabled();
    auto snap=live.peek();
    bool enable=live.autoClips;
    ImGui::SameLine();
    if(ImGui::Checkbox("MP4 po trafieniu (10 s)",&enable)) live.autoClips=enable;
    ImGui::SameLine();ImGui::TextColored(live.running?mint:amber,"%s",snap.status.empty()?"Rozłączono":snap.status.c_str());
    if(!snap.file.empty()) {
        ImGui::TextWrapped("%s",pathUtf8(snap.file).c_str());
        if(ImGui::IsItemClicked()) ImGui::SetClipboardText(pathUtf8(snap.file).c_str());
        ImGui::Text("Zapisano %d klatek   |   pominięto %d",snap.count,snap.missed);
        if(!live.running && app.replayA) {
            for(int i=0;i<2;++i) {
                if(i) ImGui::SameLine();
                ImGui::BeginDisabled(i && !app.replayB);
                if(ImGui::Button(i?"Dołącz do B":"Dołącz do A"))
                    attempt(app.liveMessage,[&]{
                        auto& p=app.player;
                        auto& r=i ? *app.replayB:*app.replayA;
                        if(std::none_of(r.stages.begin(),r.stages.end(),[&](auto& st){return st.stageNumber==live.number;}))
                            throw std::runtime_error("Brakuje tej planszy w docelowej powtórce.");
                        for(int j=0;j<int(p.doc.tracks.size());++j) if(p.doc.tracks[j].number==live.number) {
                            p.select(j,*app.replayA,app.other()); attach(app,snap.file,i!=0);
                            auto& t=i?p.ghostTapes[live.number]:p.tapes[live.number];
                            if(app.liveOffset) {t.offset=app.liveOffset;p.rebuild(*app.replayA,app.other());}
                            app.selectedStageIdx=j;p.panel=2;app.tab=3;return;
                        }
                        throw std::runtime_error("Brakuje tej planszy w powtórce A.");
                    });
                ImGui::EndDisabled();
            }
        }
    }
    auto display=reviewBar(app,snap,dt);
    if(!app.liveMessage.empty()) ImGui::TextWrapped("%s",app.liveMessage.c_str());
    if(live.autoClips) ImGui::TextWrapped("%s",app.clip.info().c_str());
    ImGui::Separator();
    if(display) {
        auto& s=display->state;
        auto& p=app.player;
        bool linked=app.replayA && !p.doc.tracks.empty() && p.track().number==live.number;
        int pos=int(s.simulationFrame)+app.liveOffset;
        bool onTimeline=linked && pos>=0 && pos<p.n();
        bool ghost=onTimeline && app.liveGhost && pos<int(p.b.xy.size());
        ImGui::BeginChild("objects",{400,0},true);
        auto fr=display->compact();
        float zoom=std::clamp((ImGui::GetContentRegionAvail().y-(onTimeline && app.livePad?94:16))/448.f,.55f,.97f);
        auto o=ImGui::GetCursorScreenPos();
        board::View v{ImGui::GetWindowDrawList(),{o.x+(375-384*zoom)/2,o.y},zoom};
        v.dl->PushClipRect(v.origin,v.pos({384,448}),true);
        auto layer=app.tools.style;layer.heat=app.showDanger;
        board::scene(v,&fr,layer);
        if(ghost) {
            for(int j=std::max(1,pos-45);j<=pos;++j) v.line(p.b.xy[j-1],p.b.xy[j],IM_COL32(178,140,255,162),2);
            v.circle(p.b.xy[pos],8,board::violet,false);
            v.circle(p.b.xy[pos],4,IM_COL32(183,153,243,156));
        }
        v.circle(s.player,6,board::aqua,false);v.circle(s.player,2.5f,board::white);board::inspect(v,&fr);
        v.dl->PopClipRect();ImGui::Dummy({0,448*zoom});
        if(onTimeline && app.livePad) {
            auto stats=p.track().stats.recent(pos);
            pad(p.track().keys[pos],"A",board::aqua);
            ImGui::Text("A   f %d   |   APM %.1f   |   zwroty/min %.1f",pos,stats.apm(),stats.rate());
            ImGui::TextDisabled("Klawisze z pliku A   |   Shift %.1f%%",stats.focus());
        }
        ImGui::EndChild();ImGui::SameLine();
        ImGui::BeginChild("fields",{0,0},true);
        ImGui::TextColored(plum,"%s   /   f %u   scene %d",app.review.active()?"BUFOR":live.running?"LIVE":"Ostatnia próbka",s.simulationFrame,s.scene);
        ImGui::Text("player  (%.2f, %.2f)   radius %.2f   state %u   fast %.2f   slow %.2f",s.player.x,s.player.y,s.radius,s.playerState,s.fast,s.slow);
        ImGui::Text("spellId %d   spellState %d   p%d   %s",s.spell,s.spellState,display->phase,s.spellKey.c_str());
        ImGui::Text("power %d   bombs %d   bullets %zu   lasers %zu   enemies %zu",s.power,s.bombs,s.bullets.size(),s.lasers.size(),s.enemies.size());
        ImGui::Checkbox("Mapa zagrożeń +18 f",&app.showDanger);
        ImGui::SameLine();board::forecastControl(app.tools.style.forecast);
        if(linked) {
            ImGui::Checkbox("Pad z A",&app.livePad);
            ImGui::SameLine();ImGui::Checkbox("Duch B",&app.liveGhost);
            ImGui::SameLine();ImGui::SetNextItemWidth(130);
            if(ImGui::InputInt("Przesunięcie",&app.liveOffset)) app.liveOffset=std::clamp(app.liveOffset,-10000000,10000000);
            if(ghost) ImGui::TextColored(plum,"B   %s",p.b.measured(pos)?"nagranie pozycji":"przybliżona trasa z klawiszy");
            if(!onTimeline) ImGui::TextDisabled("Poza osią A. Dopasuj przesunięcie.");
        } else ImGui::TextDisabled("Dla pada i ducha wybierz tę samą planszę w Replay Edit.");
        if(ImGui::CollapsingHeader("bullets",ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGuiListClipper list; list.Begin(int(s.bullets.size()));
            while(list.Step()) for(int i=list.DisplayStart;i<list.DisplayEnd;++i) {
                auto& b=s.bullets[i];
                ImGui::Text("[%d]  %.1f, %.1f   v %.2f, %.2f   r %.2f   age %d   state %u   flags %04X",i,b.p.x,b.p.y,b.v.x,b.v.y,b.radius,b.age,unsigned(b.state),unsigned(b.exFlags));
            }
        }
        if(ImGui::CollapsingHeader("lasers",ImGuiTreeNodeFlags_DefaultOpen)) for(auto& l:s.lasers)
            ImGui::Text("[%u]  %.1f, %.1f   angle %.3f   turn %.3f   w %.1f   speed %.2f   p%d",l.slot,l.origin.x,l.origin.y,l.angle,l.turn,l.width,l.speed,l.phase);
        if(ImGui::CollapsingHeader("enemies",ImGuiTreeNodeFlags_DefaultOpen)) for(auto& e:s.enemies)
            ImGui::Text("%.1f, %.1f   v %.2f, %.2f   hp %d   boss %d   damage %d   contact %d",e.p.x,e.p.y,e.v.x,e.v.y,e.life,e.boss,e.damageable,e.collidable);
        ImGui::EndChild();
    }
    ImGui::EndChild();
}
inline void drawRouteTuner(AppState& app) {
    auto& job=app.routeTuner;
    ImGui::TextColored(mint,"Automatyczny stroiciel tras Extra   /   na podstawie nagrań .srec");
    ImGui::TextWrapped("Analizuje zebrane nagrania wybranej karty Extra z ReplayEdit\\Recordings (oraz aktualnie podłączonego nagrania A) i proponuje bezpieczne punkty trasy do zapisu w settings.ini.");
    ImGui::BeginDisabled(job.live!=0);
    ImGui::SetNextItemWidth(260);
    if(ImGui::BeginCombo("##tuneCard",extraProfiles[size_t(std::clamp(app.tuneCard,0,int(extraProfiles.size())-1))].name.data())) {
        for(int i=0;i<int(extraProfiles.size());++i)
            if(ImGui::Selectable(extraProfiles[size_t(i)].name.data(),app.tuneCard==i)) app.tuneCard=i;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if(ImGui::Button("Analizuj .srec")) attempt(app.routeTuneMessage,[&]{
        app.routeTuneMessage.clear();
        std::shared_ptr<const capture::Recording> attached;
        if(app.replayA && !app.player.doc.tracks.empty() && app.player.track().number==7 && app.player.a.tape.rec)
            attached=app.player.a.tape.rec;
        job.start(app.tuneCard,app.destination()/L"Recordings",attached);
    });
    ImGui::EndDisabled();
    if(job.live) {
        ImGui::SameLine();
        if(ImGui::SmallButton("Przerwij")) job.cancel();
        ImGui::ProgressBar(float(job.done)/std::max(1,job.total),{-1,12});
    }
    auto fail=job.failure();
    if(!fail.empty()) ImGui::TextColored(amber,"%s",fail.c_str());
    if(!app.routeTuneMessage.empty()) ImGui::TextWrapped("%s",app.routeTuneMessage.c_str());
    auto rep=job.snapshot();
    if(!job.live && rep.cardIndex>=0 && !rep.valid) {
        ImGui::TextColored(amber,"Brak klatek karty %s w %d plikach .srec. Nagraj tę kartę w zakładce Na żywo.",rep.cardName.c_str(),rep.filesScanned);
        return;
    }
    if(!rep.valid) return;
    ImGui::Text("Pliki: %d (pasujące %d)   |   odcinki: %d   |   klatki: %d   |   strefa R=%d px",
                rep.filesScanned,rep.matchingFiles,rep.segments,rep.frames,rep.radius);
    auto o=ImGui::GetCursorScreenPos();
    auto* dl=ImGui::GetWindowDrawList();
    const float sc=0.62f;
    board::View v{dl,o,sc};
    v.rect({0,0},{384,448},board::dark);
    for(float x=64;x<384;x+=64) v.line({x,0},{x,448},board::lineColor);
    for(float y=64;y<448;y+=64) v.line({0,y},{384,y},board::lineColor);
    for(size_t i=0;i<rep.waypoints.size();++i) {
        const auto& wp=rep.waypoints[i];
        if(i) v.line(rep.waypoints[i-1].point,wp.point,board::violet,2.f);
        v.circle(wp.point,float(rep.radius),board::aqua,false);
        v.circle(wp.point,3.5f,i?board::aqua:board::gold,true);
    }
    dl->AddRect(o,{o.x+384*sc,o.y+448*sc},IM_COL32(79,71,112,255));
    ImGui::Dummy({384*sc+12,448*sc+4});
    ImGui::SameLine();
    ImGui::BeginGroup();
    if(ImGui::BeginTable("routeCmp",4,ImGuiTableFlags_Borders|ImGuiTableFlags_RowBg,{std::max(340.f,ImGui::GetContentRegionAvail().x),0})) {
        for(auto h:{"Wariant","Przeżyte","Klatki","Śr. min. odstęp"}) ImGui::TableSetupColumn(h);
        ImGui::TableHeadersRow();
        auto row=[&](const char* label,const route_tuner::Metrics& m) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(label);
            ImGui::TableNextColumn(); ImGui::Text("%d / %d",m.passed,m.segments);
            ImGui::TableNextColumn(); ImGui::Text("%d / %d",m.frames,m.totalFrames);
            ImGui::TableNextColumn(); ImGui::Text("%.2f px",m.avgClearance);
        };
        row("Bez trasy",rep.baseline);
        row("Z proponowaną trasą",rep.tuned);
        ImGui::EndTable();
    }
    if(ImGui::Button("Zapisz trasę do settings.ini")) attempt(app.routeTuneMessage,[&]{
        route_tuner::saveToIni(app.stateDir/L"settings.ini",rep);
        app.routeTuneMessage="Zapisano trasę dla "+rep.cardName+". W grze wybierz Insert > Widok > Trasa > Przeładuj trasy.";
    });
    if(ImGui::BeginTable("routePts",4,ImGuiTableFlags_Borders|ImGuiTableFlags_RowBg|ImGuiTableFlags_ScrollY,{std::max(340.f,ImGui::GetContentRegionAvail().x),185})) {
        for(auto h:{"#","X","Y","Min odstęp"}) ImGui::TableSetupColumn(h);
        ImGui::TableHeadersRow();
        for(size_t i=0;i<rep.waypoints.size();++i) {
            const auto& wp=rep.waypoints[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::Text("%zu",i+1);
            ImGui::TableNextColumn(); ImGui::Text("%.0f",wp.point.x);
            ImGui::TableNextColumn(); ImGui::Text("%.0f",wp.point.y);
            ImGui::TableNextColumn(); ImGui::Text("%.2f px",wp.minClearance);
        }
        ImGui::EndTable();
    }
    ImGui::EndGroup();
}
inline void drawTasOptimizer(AppState& app) {
    auto& job=app.tasJob;
    auto& p=app.player;
    ImGui::TextColored(mint,"Optymalizator wejść   /   TAS Optimizer (symulacja w Studio)");
    ImGui::TextWrapped("Zakres Od..Do z powtórki A. Ataki i przeciwnicy pozostają zgodni z nagraniem. Wynik strzelania liczy klatki z celem w linii strzału, bez symulacji obrażeń.");
    bool ready=app.replayA && !p.doc.tracks.empty() && p.a.tape.rec && p.hi>p.lo;
    if(!ready) {
        ImGui::TextColored(amber,"Otwórz powtórkę A, podłącz nagranie .srec w Karty i duch oraz ustaw zakres Od..Do (co najmniej 2 klatki).");
        return;
    }
    const int span=p.hi-p.lo+1;
    ImGui::Text("Zakres: S%d   f %d .. %d   (%d klatek, %.2f s)   |   cała karta lub fragment",
                p.track().number,p.lo,p.hi,span,span/60.f);
    ImGui::BeginDisabled(job.live!=0);
    ImGui::SetNextItemWidth(220);
    ImGui::Combo("Cel",&app.tasGoal,"Maks. margines\0Czas ostrzału celu\0");
    ImGui::SameLine();ImGui::SetNextItemWidth(160);
    ImGui::SliderInt("Iteracje",&app.tasIters,10,200,"%d",ImGuiSliderFlags_AlwaysClamp);
    if(app.tasGoal==1) {
        ImGui::SameLine();ImGui::SetNextItemWidth(160);
        ImGui::SliderFloat("Min. odstęp",&app.tasMargin,0.5f,6.f,"%.1f px",ImGuiSliderFlags_AlwaysClamp);
    }
    ImGui::SetNextItemWidth(154);ImGui::SliderInt("Wątki",&app.tasThreads,1,8,"%d",ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine();
    ImGui::BeginDisabled(span<2 || p.lo<0 || p.hi>=p.n());
    if(ImGui::Button("Uruchom TAS")) attempt(app.tasMessage,[&]{
        training::Sample seg;
        seg.reserve(size_t(span));
        for(int f=p.lo;f<=p.hi;++f) {
            auto* fr=p.a.tape.get(f);
            if(!fr) throw std::runtime_error("Brakuje klatki "+std::to_string(f)+" w nagraniu A. Skróć zakres Od..Do.");
            if(fr->dialogue) throw std::runtime_error("Zakres zawiera dialog (f "+std::to_string(f)+"). Wybierz fragment walki.");
            seg.push_back(*fr);
        }
        edit::Keys orig(p.track().keys.begin()+p.lo,p.track().keys.begin()+p.hi+1);
        tas::Options opt{app.tasGoal==1?tas::Goal::Speed:tas::Goal::Safety,app.tasIters,app.tasMargin};
        opt.threads=app.tasThreads;
        app.tasInput=p.a.tape.rec;app.tasOffset=p.a.tape.offset;app.tasSerial=p.doc.serial;
        app.tasCursor=0;app.tasGhost=true;
        app.tasMessage.clear();
        job.start(std::move(seg),p.a.xy[size_t(p.lo)],std::move(orig),p.idx,p.lo,opt);
    });
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    if(job.live) {
        ImGui::SameLine();
        if(ImGui::SmallButton("Przerwij")) job.cancel();
        ImGui::ProgressBar(float(job.done)/std::max(1,job.total),{-1,12});
    }
    auto fail=job.failure();
    if(!fail.empty()) ImGui::TextColored(amber,"%s",fail.c_str());
    if(!app.tasMessage.empty()) ImGui::TextWrapped("%s",app.tasMessage.c_str());
    const auto result=job.snapshot();
    if(!result) return;
    const auto& rep=*result;
    if(!app.matches(rep)) {ImGui::TextColored(amber,"Zmieniono źródło lub klawisze. Uruchom TAS ponownie.");return;}
    ImGui::Text("Wynik f %d .. %d    |    %d wątków",rep.startFrame,rep.endFrame,rep.workers);
    if(!rep.history.empty()) {
        float loV=rep.history.front(), hiV=rep.history.back();
        for(float v:rep.history) { loV=std::min(loV,v); hiV=std::max(hiV,v); }
        ImGui::PlotLines("Zbieżność",rep.history.data(),int(rep.history.size()),0,nullptr,loV,std::max(loV+1.f,hiV),{360,54});
    }
    if(ImGui::BeginTable("tasCmp",5,ImGuiTableFlags_Borders|ImGuiTableFlags_RowBg)) {
        for(auto h:{"Wariant","Przeżyte","Min. odstęp","Śr. odstęp","Klatki na celu (Z)"}) ImGui::TableSetupColumn(h);
        ImGui::TableHeadersRow();
        auto row=[&](const char* name,const tas::Eval& e) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(name);
            ImGui::TableNextColumn(); ImGui::Text("%d / %d",e.frames,e.total);
            ImGui::TableNextColumn(); ImGui::Text("%.2f px",e.minClearance);
            ImGui::TableNextColumn(); ImGui::Text("%.2f px",e.meanClearance);
            ImGui::TableNextColumn(); ImGui::Text("%d",e.hitsOnTarget);
        };
        row("Oryginał",rep.baseline);
        row("TAS",rep.best);
        ImGui::EndTable();
    }
    ImGui::Checkbox("Duch TAS w Replay Edit",&app.tasGhost);ImGui::SameLine();
    if(ImGui::Button("Pokaż na osi A")) {
        p.seek(rep.startFrame+app.tasCursor);
        app.selectedStageIdx=p.idx;app.tab=3;app.tasGhost=true;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(job.live!=0 || !rep.improved || rep.stage!=p.idx);
    if(ImGui::Button("Zastosuj do A")) {
        bool applied=p.doc.apply(rep.stage,[&](auto& keys){
            for(size_t i=0;i<rep.bestKeys.size() && size_t(rep.startFrame)+i<keys.size();++i)
                keys[size_t(rep.startFrame)+i]=rep.bestKeys[i];
        });
        if(applied) {
            afterEdit(app);
            app.selectedStageIdx=p.idx;
            p.seek(rep.startFrame);
            p.panel=0;
            app.tab=3;
            p.message="Zastosowano sekwencję TAS (cofniesz przez Ctrl+Z). Suma 0x0C..0x0F przeliczy się przy zapisie.";
        }
    }
    ImGui::EndDisabled();
    if(!rep.improved) ImGui::TextDisabled("Nie znaleziono lepszej sekwencji niż oryginał.");
    ImGui::SetNextItemWidth(360);
    ImGui::SliderInt("Klatka w zakresie",&app.tasCursor,0,rep.endFrame-rep.startFrame,"%d",ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine();ImGui::TextColored(amber,"Oryginał");ImGui::SameLine();ImGui::TextColored(mint,"TAS");
    float zoom=std::clamp((ImGui::GetContentRegionAvail().y-12)/448.f,.52f,1.f);
    auto origin=ImGui::GetCursorScreenPos();
    ImGui::Dummy({384*zoom,448*zoom});
    board::View v{ImGui::GetWindowDrawList(),origin,zoom};
    v.dl->PushClipRect(origin,v.pos({384,448}),true);
    board::scene(v,p.a.tape.get(rep.startFrame+app.tasCursor),app.tools.options(p));
    drawGhost(v,rep,app.tasCursor);
    v.dl->PopClipRect();
}
inline void drawTraining(AppState& app) {
    auto& job=app.training;
    ImGui::BeginChild("training",{0,0},true);
    if(option("Symulator i Auto-Tuner",app.trainTab==0)) app.trainTab=0;
    ImGui::SameLine();
    if(option("Stroiciel tras Extra",app.trainTab==1)) app.trainTab=1;
    ImGui::SameLine();
    if(option("TAS Optimizer",app.trainTab==2)) app.trainTab=2;
    ImGui::SameLine();if(option("Scenariusze",app.trainTab==3)) app.trainTab=3;
    ImGui::SameLine();if(option("Porównaj silniki",app.trainTab==4)) app.trainTab=4;
    ImGui::SameLine();if(option("Autoplay w tle",app.trainTab==5)) app.trainTab=5;
    if(option("Uniki, ryzyko i DPS",app.trainTab==6)) app.trainTab=6;
    ImGui::SameLine();if(option("4 powtórki",app.trainTab==7)) app.trainTab=7;
    ImGui::SameLine();if(option("Analyzer / TAS",app.trainTab==8)) app.trainTab=8;
    if(app.trainTab==8) {app.editor.running=false;drawAnalyzer(app);ImGui::EndChild();return;}
    if(app.trainTab!=3) app.editor.running=false;
    if(app.trainTab==6 || app.trainTab==7) {
        ImGui::Separator();
        if(app.trainTab==6) drawAnalysis34(app); else drawFour(app);
        ImGui::EndChild();return;
    }
    ImGui::Separator();
    if(app.trainTab==5) {
        ImGui::TextColored(mint,"Autoplay   /   ostatnia sesja nakładki");
        if(ImGui::GetTime()>=app.meterAt) {
            app.hasMeter=app.meter.read(app.stateDir/L"Studio"/L"autoplay.txt");
            app.meterAt=ImGui::GetTime()+1;
        }
        ImGui::TextWrapped("Włącz F5. Powtórz tę samą kartę z tymi samymi ustawieniami na pierwszym planie i w tle. Licznik pomija dialogi, pauzę i odrodzenie. Nowe uruchomienie nakładki zeruje wszystkie wiersze.");
        if(!app.hasMeter) ImGui::TextColored(amber,"Czekam na dane z nakładki Scarlet Assist Analyzer.");
        else if(ImGui::BeginTable("session",5,ImGuiTableFlags_Borders|ImGuiTableFlags_RowBg)) {
            for(auto name:{"Tryb","Odczytane klatki","Pominięte klatki","Trafienia","Trafienia / 10 tys. klatek"})
                ImGui::TableSetupColumn(name);
            ImGui::TableHeadersRow();
            const char* names[]={"F5 zwykły","Tryb tła, gra aktywna","Tryb tła, inne okno"};
            for(int i=0;i<3;i++) {
                auto& s=app.meter.rows[i];
                ImGui::TableNextRow();ImGui::TableNextColumn();ImGui::TextUnformatted(names[i]);
                ImGui::TableNextColumn();ImGui::Text("%llu",(unsigned long long)s.observed);
                ImGui::TableNextColumn();ImGui::Text("%llu",(unsigned long long)s.missed);
                ImGui::TableNextColumn();ImGui::Text("%llu",(unsigned long long)s.hits);
                ImGui::TableNextColumn();if(s.observed) ImGui::Text("%.2f",10000.*s.hits/s.observed);
                else ImGui::TextUnformatted("brak");
            }
            ImGui::EndTable();
        }
        ImGui::TextWrapped("Pominięte klatki to luki między kolejnymi odczytami gry. Krótka próba i różne ataki mogą zniekształcić wynik. Licznik nie mierzy płynności obrazu.");
        ImGui::EndChild();return;
    }
    if(app.trainTab==3) {drawScenario(app);ImGui::EndChild();return;}
    if(app.trainTab==4) {drawComparison(app);ImGui::EndChild();return;}
    if(app.trainTab==1) { drawRouteTuner(app); ImGui::EndChild(); return; }
    if(app.trainTab==2) { drawTasOptimizer(app); ImGui::EndChild(); return; }
    ImGui::TextColored(mint,"Symulator wariantów   /   Auto-Tuner");
    ImGui::TextWrapped("Każdy z 16 zestawów marginesu i wagi zmiany kierunku dostaje te same próby. Przetrwanie oznacza brak kontaktu z nagranymi lub symulowanymi zagrożeniami. Trening nie przelicza wyniku gry.");
    ImGui::BeginDisabled(job.live!=0);
    ImGui::SetNextItemWidth(170);
    ImGui::SliderInt("Układy bossa",&app.attempts,1,64,"%d",ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine();ImGui::SetNextItemWidth(185);
    ImGui::SliderInt("Klatki",&app.testLength,30,300,"%d",ImGuiSliderFlags_AlwaysClamp);
    auto label="Symuluj "+std::to_string(16*app.attempts)+" prób";
    if(ImGui::Button(label.c_str())) attempt(app.trainingMessage,[&]{
        app.trainingMessage="Model treningowy ruchomego bossa z obracającymi się salwami.";
        job.start(app.attempts,app.testLength);
    });
    ImGui::SameLine();
    if(ImGui::Button("Strojenie na death_*.txt")) attempt(app.trainingMessage,[&]{
        auto files=blackbox_player::listBlackboxFiles(app.blackboxDir);
        std::vector<training::Sample> samples;
        int invalid=0;
        for(auto& path:files) if(path.filename().wstring().starts_with(L"death_")) {
            try {
                auto sample=training::tail(blackbox_player::loadFile(path),app.testLength);
                if(!sample.empty()) samples.push_back(std::move(sample));else ++invalid;
            } catch(const std::exception&){++invalid;}
            if(samples.size()>=20) break;
        }
        if(samples.empty()) throw std::runtime_error("Brak nagrań śmierci. Wczytaj ślad w Czarnej skrzynce lub użyj symulatora.");
        app.trainingMessage="Nagrania śmierci  "+std::to_string(samples.size())+"   |   pominięto "+std::to_string(invalid);
        job.start(1,app.testLength,std::move(samples));
    });
    ImGui::SameLine();ImGui::BeginDisabled(app.recording.empty());
    if(ImGui::Button("Strój na otwartym śladzie")) attempt(app.trainingMessage,[&]{
        auto segment=training::tail(app.recording,app.testLength);
        if(segment.empty()) throw std::runtime_error("Brak użytecznych klatek w zapisie.");
        app.trainingMessage=app.recording.fileName;
        job.start(1,app.testLength,{std::move(segment)});
    });
    ImGui::EndDisabled();
    ImGui::SameLine();ImGui::BeginDisabled(!app.player.a.tape.rec);
    if(ImGui::Button("Strój na zaznaczeniu A")) attempt(app.trainingMessage,[&]{
        auto& p=app.player;
        std::vector<training::Sample> samples;
        training::Sample chunk;
        for(int i=p.lo;i<=p.hi && samples.size()<20;++i) {
            auto f=p.a.tape.get(i);
            bool useful=f && !f->dialogue && (f->playerState==0 || f->playerState==3);
            if(useful) chunk.push_back(*f);
            if(!useful || i==p.hi || int(chunk.size())>=app.testLength) {
                if(chunk.size()>=2) samples.push_back(std::move(chunk));
                chunk.clear();
            }
        }
        if(samples.empty()) throw std::runtime_error("Zaznacz zakres zawierający co najmniej dwie kolejne klatki z nagrania A.");
        app.trainingMessage="Zaznaczenie A   |   ciągłe odcinki z gry   "+std::to_string(samples.size());
        job.start(1,app.testLength,std::move(samples));
    });
    ImGui::EndDisabled(); ImGui::EndDisabled();
    ImGui::TextWrapped("%s",app.trainingMessage.c_str());
    if(job.total) {
        ImGui::Text("Próby %d / %d    |    wątki %d",job.done.load(),job.total,job.threads);
        ImGui::SameLine();
        if(job.live && ImGui::SmallButton("Przerwij")) job.cancel();
        ImGui::ProgressBar(float(job.done)/job.total,{-1,12});
        auto rows=job.snapshot();
        if(!job.failure().empty()) ImGui::TextColored(amber,"%s",job.failure().c_str());
        if(!job.live && job.done!=job.total) ImGui::TextColored(amber,"Niepełna seria");
        if(!job.live && job.done==job.total && !rows.empty()) {
            auto& best=rows.front();
            ImGui::TextColored(mint,"Najlepszy wariant w tej serii    +%.1f px    waga %.1f    przeżyte %d/%d",
                               best.config.pad,best.config.weight,best.passed,best.runs);
        }
        if(ImGui::BeginTable("trials",7,ImGuiTableFlags_Borders|ImGuiTableFlags_RowBg)) {
            for(auto s:{"Margines px","Waga skrętu","Przeżyte","Próby","Klatki razem","Śr. min. odstęp","Test w Studio"}) ImGui::TableSetupColumn(s);
            ImGui::TableHeadersRow();
            for(size_t i=0;i<rows.size();++i) {
                auto& r=rows[i]; ImGui::TableNextRow();
                ImGui::TableNextColumn();ImGui::Text("%.1f",r.config.pad);
                ImGui::TableNextColumn();ImGui::Text("%.1f",r.config.weight);
                ImGui::TableNextColumn();ImGui::TextColored(mint,"%d",r.passed);
                ImGui::TableNextColumn();ImGui::Text("%d",r.runs);
                ImGui::TableNextColumn();ImGui::Text("%d",r.frames);
                ImGui::TableNextColumn();ImGui::Text("%.2f px",r.average());
                ImGui::TableNextColumn();
                ImGui::PushID(int(i));ImGui::BeginDisabled(job.live || !r.runs || !app.replayA);
                if(ImGui::SmallButton("Użyj w edytorze")) {
                    auto& p=app.player;
                    p.marginPad=r.config.pad;p.weight=r.config.weight;p.predicted=-1;p.bot=true;
                    app.selectedStageIdx=p.idx;p.panel=3;app.tab=3;
                    p.message="Testowe ustawienie bota. Nie zmieniono ustawień w grze.";
                }
                ImGui::EndDisabled();ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }
    ImGui::EndChild();
}
} // namespace studio
