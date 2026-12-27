#pragma once
#include "studio_workbench.hpp"
#include "studio_project.hpp"
namespace studio {
inline void movement(deck::Player& p) {
    auto& a=p.track().stats;
    ImGui::TextColored(mint,"30 s na blok   |   %.1f APM   |   %d zwrotów   |   Shift %.1f s",a.all.apm(),a.all.turns,a.all.shift/60.f);
    auto* dl=ImGui::GetWindowDrawList();
    const float w=std::max(80.f,ImGui::GetContentRegionAvail().x-105);
    const float step=w/std::max<size_t>(1,a.bins.size());
    float peak=1;
    for(auto& bin:a.bins) peak=std::max(peak,bin.rate());
    auto o=ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##heat",{w+105,83});
    dl->AddText({o.x,o.y+5},board::gold,"Zwroty/min");dl->AddText({o.x,o.y+37},board::aqua,"Shift %");
    for(int i=0;i<int(a.bins.size());++i) {
        auto& bin=a.bins[i];float x=o.x+105+i*step;
        float v=bin.rate()/peak,t=bin.focus()/100;
        dl->AddRectFilled({x,o.y},{x+step-1,o.y+29},IM_COL32(int(53+200*v),int(40+65*v),int(63+20*v),255),2);
        dl->AddRectFilled({x,o.y+32},{x+step-1,o.y+61},IM_COL32(int(26+50*t),int(44+170*t),int(63+137*t),255),2);
        if(p.f/1800==i) dl->AddRect({x,o.y},{x+step-1,o.y+61},board::white,2,0,2);
        if(i%std::max(1,int(54/step)+1)==0) dl->AddText({x,o.y+63},board::white,(std::to_string(i*30)+" s").c_str());
        if(ImGui::IsItemHovered() && ImGui::GetMousePos().x>=x && ImGui::GetMousePos().x<x+step) {
            ImGui::SetTooltip("%s   %.1f APM   %.1f zwrotów/min   Shift %.1f%%",replay::formatClock(i*1800).c_str(),bin.apm(),bin.rate(),bin.focus());
            if(ImGui::IsMouseClicked(0)) p.seek(i*1800);
        }
    }
    ImGui::TextDisabled("Zwroty do 2 klatek. Znak ? oznacza wniosek z przerwy w sterowaniu.");
    ImGui::BeginChild("##events",{0,200},true);
    if(p.events.empty()) ImGui::TextDisabled("Brak zdarzeń na tej planszy.");
    for(auto& e:p.events) {
        ImGui::PushID(&e);
        auto s=e.label+"   |   "+replay::formatClock(e.frame)+"   |   f "+std::to_string(e.frame);
        if(ImGui::Selectable(s.c_str(),p.f==e.frame,0,{300,0})) p.seek(e.frame);
        ImGui::SameLine();
        if(ImGui::SmallButton("-2 s")) p.seek(e.frame-120);
        ImGui::PopID();
    }
    ImGui::EndChild();
}
inline void attach(AppState& app,const fs::path& file,bool ghost) {
    auto& p=app.player;int number=p.track().number;
    auto& t=ghost?p.ghostTapes[number]:p.tapes[number];
    auto data=capture::read(file,number);
    auto ext=file.extension().wstring();std::transform(ext.begin(),ext.end(),ext.begin(),::towlower);
    if(ext==L".srec") {capture::Track single;single.attach(std::move(data));t=std::move(single);}
    else t.importRuns(std::move(data));
    if(int(t.rec->frames.front().frame)>=p.n()) t.offset=p.f-int(t.rec->frames.front().frame);
    if(ghost && app.other()) {
        for(auto& st:app.other()->stages) if(st.stageNumber==number) {
            auto sync=plus::align(t,edit::expand(st),t.offset);
            if(sync.valid) t.offset=sync.offset;
        }
    }
    if(!ghost) {
        if(ext==L".srec") app.tools.storeCards(file,t);
        auto sync=plus::align(t,p.track().keys,t.offset);
        if(sync.valid) t.offset=sync.offset;
        app.tools.fit=sync.valid?sync.fit:0;
        app.tools.updateDrift(t,p);
    }
    p.rebuild(*app.replayA,app.other());
    if(!ghost) {p.contact=-1;p.seek(int(t.rec->frames.front().frame)+t.offset);}
    p.message="Sprawdź dopasowanie na początku planszy. Możesz skorygować przesunięcie w klatkach.";
}
inline void recordings(AppState& app) {
    auto& p=app.player;
    ImGui::TextWrapped("Wybierz zapis tej samej planszy. Nagranie B służy do porównania pozycji ducha. Bez nagrania ruch jest szacowany z klawiszy.");
    ImGui::BeginDisabled(p.take!=0);
    for(int n=0;n<2;++n) {
        ImGui::PushID(n);
        auto& t=n?p.ghostTapes[p.track().number]:p.tapes[p.track().number];
        ImGui::BeginDisabled(n && p.b.xy.empty());
        if(ImGui::Button(n?"Nagranie B":"Nagranie A",{120,0}) && app.openFileDialog) {
            auto path=app.openFileDialog(L"Scarlet (*.srec, *.txt)\0*.srec;*.txt\0",L"Nagranie planszy");
            if(!path.empty()) attempt(p.message,[&]{attach(app,path,n!=0);});
        }
        ImGui::EndDisabled();
        if(t.rec) {
            ImGui::SameLine();ImGui::SetNextItemWidth(130);
            if(ImGui::InputInt("Przesunięcie",&t.offset)) {
                t.offset=std::clamp(t.offset,-10000000,10000000);
                p.rebuild(*app.replayA,app.other());
            }
            ImGui::SameLine();
            if(ImGui::Button("Pierwsza = kursor")) {
                t.offset=p.f-int(t.rec->frames.front().frame);p.rebuild(*app.replayA,app.other());
            }
            ImGui::SameLine();
            if(ImGui::Button("Odłącz")) {t={};p.rebuild(*app.replayA,app.other());}
            if(t.runs.size()>1) {
                ImGui::SetNextItemWidth(245);
                auto title="Podejście "+std::to_string(t.selected+1)+" z "+std::to_string(t.runs.size());
                if(ImGui::BeginCombo("##attempt",title.c_str())) {
                    for(int i=0;i<int(t.runs.size());++i) {
                        auto& frames=t.runs[i]->frames;
                        auto name=std::to_string(i+1)+"   f "+std::to_string(frames.front().frame)+" ... "+std::to_string(frames.back().frame)+"   "+capture::label(frames.front());
                        if(ImGui::Selectable(name.c_str(),i==t.selected)) {
                            t.select(i);
                            if(int(frames.front().frame)>=p.n()) t.offset=p.f-int(frames.front().frame);
                            if(!n) {
                                auto sync=plus::align(t,p.track().keys,t.offset);
                                if(sync.valid) t.offset=sync.offset;
                            }
                            p.rebuild(*app.replayA,app.other());
                            if(!n) p.seek(int(frames.front().frame)+t.offset);
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
            }
            if(t.rec) ImGui::TextDisabled("%s   |   %zu f",t.rec->fileName.c_str(),t.rec->frames.size());
        } else {
            ImGui::SameLine();
            ImGui::TextDisabled("%s",n && p.b.xy.empty()?"Wybierz B z tą samą planszą.":"SREC lub ślad TXT");
        }
        ImGui::PopID();
    }
    if(p.a.tape.rec) {
        if(ImGui::Button("Synchronizuj A")) {
            auto& t=p.tapes[p.track().number];
            auto sync=plus::align(t,p.track().keys,t.offset);
            app.tools.fit=sync.valid?sync.fit:0;
            if(sync.valid){t.offset=sync.offset;p.rebuild(*app.replayA,app.other());}
        }
        ImGui::SameLine();
        if(app.tools.fit>0) ImGui::Text("Zgodność %.1f%%",app.tools.fit*100);
        else ImGui::TextDisabled("Sprawdź ręcznie");
        app.tools.updateDrift(p.a.tape,p);
        ImGui::SameLine();
        if(app.tools.driftAt>=0) {
            if(ImGui::Button(("Możliwy rozjazd   f "+std::to_string(app.tools.driftAt)).c_str())) p.seek(app.tools.driftAt);
        } else ImGui::TextDisabled("Brak serii 3 odchyleń");
    }
    if(ImGui::Button("Nagraj z gry...")) {app.liveStage=p.track().number;app.liveOffset=0;app.tab=4;p.playing=false;}
    if(!app.recording.empty()) {
        ImGui::SameLine();
        if(ImGui::Button("Podłącz otwartą czarną skrzynkę jako A"))
            attempt(p.message,[&]{attach(app,app.recording.filePath,false);});
    }
    ImGui::EndDisabled();
    ImGui::Separator();
    if(!p.a.tape.rec) {
        if(app.replayA->isSpellPractice()) ImGui::Text("Spell Practice   #%d",app.replayA->spellId());
        ImGui::TextWrapped("Do wykrywania kart, faz i trafień potrzeba zapisu obiektów tej planszy z zakładki Na żywo.");
    }
    ImGui::TextColored(mint,"Karty i fazy   |   kliknij wiersz, aby zaznaczyć zakres   |   * niepełny zapis");
    static bool split=true;
    ImGui::Checkbox("Rozdziel fazy karty",&split);
    ImGui::BeginChild("##cards",{0,205},true);
    for(int stage=0;stage<int(p.doc.tracks.size());++stage) {
        auto& tr=p.doc.tracks[stage];auto& tape=p.tapes[tr.number];
        if(!tape.rec) continue;
        ImGui::TextColored(plum,"%s   /   %s",replay::stageName(tr.number),tape.rec->fileName.c_str());
        for(size_t i=0;i<tape.cards.size();) {
            auto c=tape.cards[i++];
            while(!split && i<tape.cards.size() && c.id==tape.cards[i].id && c.name==tape.cards[i].name) {
                auto& also=tape.cards[i++];
                c.end=also.end;c.misses+=also.misses;c.partial|=also.partial;
            }
            int f=c.start+tape.offset,last=c.end-1+tape.offset;
            ImGui::PushID(&tape.cards[i-1]);
            auto label=c.name+(split ? "   p"+std::to_string(c.phase):"")+"   |   f "+std::to_string(f)+"   |   "+
                replay::formatClock(c.end-c.start)+"  ("+std::to_string(c.end-c.start)+" f)"+(c.partial?" *":"")+"   |   miss "+std::to_string(c.misses);
            ImGui::BeginDisabled(last<0 || f>=int(tr.keys.size()) || tr.keys.empty());
            if(ImGui::Selectable(label.c_str(),p.idx==stage && p.f>=f && p.f<=last)) {
                if(stage!=p.idx) p.select(stage,*app.replayA,app.other());
                p.seek(f);p.lo=std::max(0,f);p.hi=std::min(p.n()-1,last);
            }
            ImGui::EndDisabled();ImGui::PopID();
        }
    }
    ImGui::EndChild();
}
inline void branches(AppState& app) {
    auto& p=app.player;auto& tree=p.tree;
    if(!p.take && !p.a.tape.get(p.f)) {
        ImGui::TextColored(amber,"Bot wymaga nagrania tej klatki.");
        ImGui::SameLine();
        if(ImGui::SmallButton("Podłącz nagranie A")) p.panel=2;
    }
    ImGui::TextWrapped("Zatrzymaj odtwarzanie i wybierz sterowanie. Studio zapisuje klawisze na osi. Przeciwnicy i pociski zachowują nagrany ruch. Zmiany nie sterują uruchomioną grą.");
    ImGui::TextColored(amber,"Spacja kończy próbę. Ruch strzałkami, Z, X oraz Shift.");
    ImGui::BeginDisabled(p.take!=0);
    if(p.marginPad!=0 || p.weight!=1) {
        ImGui::Text("Auto-Tuner   |   margines +%.1f px   |   waga %.1f",p.marginPad,p.weight);
        ImGui::SameLine();
        if(ImGui::SmallButton("Domyślne")) {p.marginPad=0;p.weight=1;p.predicted=-1;}
    }
    if(ImGui::Button("Zagraj stąd")) p.beginTake(1);
    ImGui::SameLine();
    ImGui::BeginDisabled(!p.a.tape.get(p.f));
    if(ImGui::Button("Puść bota stąd")) p.beginTake(2);
    ImGui::EndDisabled();
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && !p.a.tape.get(p.f))
        ImGui::SetTooltip("Podłącz nagranie A obejmujące bieżącą klatkę w panelu Karty i duch.");
    ImGui::SameLine();
    if(ImGui::Button("Zapisz gałąź .rpy")) attempt(p.message,[&]{
        int origin=p.forkAt>=0?p.forkAt:p.track().firstChange>=0?p.track().firstChange:p.f;
        p.message=pathUtf8(tree.fork(p.doc,*app.replayA,p.track().number,origin));
        p.forkAt=-1;
    });
    ImGui::EndDisabled();
    if(p.contact>=0 && !p.take) {
        ImGui::TextColored(amber,"Kontakt geometryczny w f %d. Symulacja pomija działanie bomb i nietykalność.",p.contact);
        if(ImGui::Button("Wróć 2 s przed kontakt")) p.seek(p.contact-120);
    }
    ImGui::TextWrapped("Wynik w kopii pochodzi z oryginału. Do porównania dołącz plik z ponownie rozegranej próby, ze zgodnymi wejściami i nowym wynikiem.");
    ImGui::BeginDisabled(p.take!=0);
    auto restore=[&](const deck::Branch* b) {
        if(p.doc.unsaved && (!app.confirmDiscard || !app.confirmDiscard())) return;
        attempt(p.message,[&]{p.restore(*app.replayA,app.other(),b);p.message.clear();});
    };
    if(option("Oryginał",tree.current=="root")) restore(nullptr);
    ImGui::SameLine();ImGui::Text("%s pkt",replay::formatNumber(app.replayA->totalScore).c_str());
    ImGui::BeginChild("##tree",{0,205},true);
    std::map<std::string,std::pair<int,int>> positions{{"root",{0,0}}};
    for(size_t i=0;i<tree.nodes.size();++i) {
        auto& b=tree.nodes[i];
        auto [parent,depth]=positions[b.parent]; positions[b.id]={int(i)+1,depth+1};
        ImGui::PushID(int(i));float dx=std::min(5,depth+1)*14.f;
        ImGui::Indent(dx);
        auto title="v"+std::to_string(i+1)+"  <  v"+std::to_string(parent)+"    S"+std::to_string(b.stage)+"    f "+std::to_string(b.frame);
        if(option(title.c_str(),tree.current==b.id)) restore(&b);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s",pathUtf8(b.file).c_str());
        ImGui::SameLine();
        if(b.score>=0) ImGui::Text("%s pkt (%+lld)",replay::formatNumber(b.score).c_str(),(long long)(b.score-app.replayA->totalScore));
        else if(ImGui::SmallButton("Dołącz wynik") && app.openFileDialog) {
            auto path=app.openFileDialog(L"Replay (*.rpy)\0*.rpy\0",L"Wynik próby");
            if(!path.empty()) attempt(p.message,[&]{tree.result(i,replay::parseFile(path));});
        }
        ImGui::Unindent(dx);ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::EndDisabled();
}
inline void exportTools(AppState& app) {
    auto& p=app.player;auto& out=app.clip;
    ImGui::TextWrapped("Eksport zaznaczenia bez dźwięku. Klip zawiera planszę Studio, aktywne warstwy, ducha, klawisze oraz liczniki HIT, X i %% strzału. SIM oznacza trasę przybliżoną. Potrzebny FFmpeg w PATH lub obok Studio.");
    ImGui::Text("f %d ... %d   |   %s",p.lo,p.hi,replay::formatClock(p.hi-p.lo+1).c_str());
    ImGui::BeginDisabled(out.busy || p.take);
    for(int i=0;i<2;++i) {
        if(i) ImGui::SameLine();
        if(ImGui::Button(i?"GIF  /  30 FPS":"MP4  /  60 FPS",{160,0})) attempt(p.message,[&]{
            out.start({p.a,p.b,app.tools.options(p),p.track().keys,p.lo,p.hi,p.track().number,i==1,app.destination()/L"Clips"});
        });
    }
    ImGui::EndDisabled();
    if(out.busy) {
        ImGui::ProgressBar(float(out.done)/std::max(1,out.total));
        if(ImGui::Button("Anuluj eksport")) out.cancel();
    }
    ImGui::TextWrapped("%s",out.info().c_str());
    if(out.success && ImGui::Button("Kopiuj ścieżkę klipu")) ImGui::SetClipboardText(out.info().c_str());
}
inline void drawEdit(AppState& app,const Labels& l,float dt) {
    auto& p=app.player;
    auto& u=app.tools;
    if(!u.cinema) {
    ImGui::BeginChild("edit_top",{0,34},false,ImGuiWindowFlags_NoScrollbar);
    ImGui::BeginDisabled(p.take!=0);
    for(int i=0;i<2;++i) {
        if(i) ImGui::SameLine();
        if(ImGui::Button(i?l.openB:l.openA) && app.openFileDialog) {
            auto file=app.openFileDialog(L"Replay (*.rpy)\0*.rpy\0",i?L"Replay B":L"Replay A");
            if(!file.empty()) {
                if(i) {if(app.loadReplayB(file)) app.selectedReplayB=-1;}
                else if(app.loadReplayA(file)) app.selectedReplayA=-1;
            }
        }
    }
    bool ready=app.replayA && !p.doc.tracks.empty();
    if(ready) {
        ImGui::SameLine();ImGui::SetNextItemWidth(202);
        if(ImGui::BeginCombo("##stage",replay::stageName(p.track().number))) {
            for(int i=0;i<int(p.doc.tracks.size());++i) if(ImGui::Selectable(replay::stageName(p.doc.tracks[i].number),i==p.idx)) {
                p.select(i,*app.replayA,app.other());app.selectedStageIdx=i;
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::TextColored(mint,"A  %s%s",app.replayA->fileName.c_str(),p.doc.unsaved?" *":"");
        if(app.replayB) {ImGui::SameLine();ImGui::TextColored(plum,"B  %s",app.replayB->fileName.c_str());}
    }
    ImGui::EndDisabled(); ImGui::EndChild();
    }
    bool ready=app.replayA && !p.doc.tracks.empty();
    if(!app.replayError.empty()) ImGui::TextColored(amber,"%s",app.replayError.c_str());
    if(!ready || !p.n()) {ImGui::TextWrapped("Otwórz powtórkę A i wybierz planszę z klatkami.");return;}
    auto& r=*app.replayA;auto& io=ImGui::GetIO();
    if(p.take && (io.AppFocusLost || ImGui::IsKeyPressed(ImGuiKey_Space,false) || ImGui::IsKeyPressed(ImGuiKey_Escape,false))) p.endTake(r,app.other());
    else if(!io.WantTextInput && !p.take && !p.stroke) {
        if(ImGui::IsKeyPressed(u.shortcuts?ImGuiKey_K:ImGuiKey_Space,false)) p.toggle();
        int step=int(ImGui::IsKeyPressed(u.shortcuts?ImGuiKey_L:ImGuiKey_RightArrow))-int(ImGui::IsKeyPressed(u.shortcuts?ImGuiKey_J:ImGuiKey_LeftArrow));
        if(step) p.seek(p.f+step*(io.KeyShift?10:1));
        if(ImGui::IsKeyPressed(ImGuiKey_Home)) p.seek(0);
        if(ImGui::IsKeyPressed(ImGuiKey_End)) p.seek(p.n()-1);
        if(io.KeyCtrl) {
            if(ImGui::IsKeyPressed(ImGuiKey_Z,false)) undo(app,false);
            if(ImGui::IsKeyPressed(ImGuiKey_Y,false)) undo(app,true);
            if(ImGui::IsKeyPressed(ImGuiKey_C,false)) p.doc.copy(p.idx,p.lo,p.hi+1);
            if(ImGui::IsKeyPressed(ImGuiKey_V,false)) {p.doc.paste(p.idx,p.f);afterEdit(app);}
        }
    }
    auto down=[](ImGuiKey key){return int(ImGui::IsKeyDown(key));};
    auto mask=deck::buttons({down(ImGuiKey_RightArrow)-down(ImGuiKey_LeftArrow),down(ImGuiKey_DownArrow)-down(ImGuiKey_UpArrow)},
                            io.KeyShift,down(ImGuiKey_Z)) | (down(ImGuiKey_X)?replay::kBomb:0);
    p.tick(dt,mask,r,app.other());
    if(u.cinema) {preview(app);return;}
    float side=std::clamp(ImGui::GetContentRegionAvail().x*u.ratio,300.f,1100.f);
    ImGui::BeginChild("edit_preview",{side,0},true,ImGuiWindowFlags_NoScrollWithMouse);
    preview(app);
    ImGui::EndChild();ImGui::SameLine();
    ImGui::BeginChild("edit_main",{0,0},true,ImGuiWindowFlags_HorizontalScrollbar);
    if(ImGui::Button(p.take?"Stop":p.playing?l.pause:l.play,{86,0})) {
        if(p.take) p.endTake(r,app.other()); else p.toggle();
    }
    ImGui::SameLine();ImGui::SetNextItemWidth(92);
    ImGui::Combo("##tempo",&p.tempo,"0.25x\0" "0.5x\0" "1x\0" "2x\0" "4x\0");
    ImGui::BeginDisabled(p.take!=0);
    ImGui::SameLine();ImGui::SetNextItemWidth(141);
    int target=p.f;
    if(ImGui::InputInt("##frame",&target,1,10)) p.seek(target);
    ImGui::SameLine();ImGui::Text("%s  /  %s",replay::formatClock(p.f).c_str(),replay::formatClock(p.n()).c_str());
    ImGui::SameLine();ImGui::SetNextItemWidth(153);
    if(ImGui::BeginCombo("##event","Skacz do...")) {
        for(auto& e:p.events) {
            auto title=replay::formatClock(e.frame)+"   "+e.label;
            ImGui::PushID(&e);
            if(ImGui::Selectable(title.c_str())) p.seek(e.frame);
            ImGui::PopID();
        }
        if(p.events.empty()) ImGui::TextDisabled("Brak zdarzeń");
        ImGui::EndCombo();
    }
    ImGui::SetNextItemWidth(-1);
    int pos=p.f;
    if(ImGui::SliderInt("##seek",&pos,0,p.n()-1,"f %d",ImGuiSliderFlags_AlwaysClamp)) p.seek(pos);
    auto* dl=ImGui::GetWindowDrawList(); auto min=ImGui::GetItemRectMin(),max=ImGui::GetItemRectMax();
    for(auto& e:p.events) {
        float x=min.x+float(e.frame)/p.n()*(max.x-min.x);
        dl->AddLine({x,max.y-6},{x,max.y},e.label=="Bomb X"?board::aqua:e.label.starts_with("Miss")?board::danger:board::gold,2.f);
    }
    for(auto& m:u.marks) if(m.stage==p.track().number) {
        float x=min.x+float(m.f)/p.n()*(max.x-min.x);
        dl->AddTriangleFilled({x-5,min.y},{x+5,min.y},{x,min.y+9},markerColors[m.color]);
        if(ImGui::IsItemHovered() && std::abs(ImGui::GetMousePos().x-x)<5) ImGui::SetTooltip("%s",m.note.c_str());
    }
    rangeControls(p);
    ImGui::EndDisabled();
    ImGui::Checkbox("Hitboxy",&p.hits); ImGui::SameLine();ImGui::Checkbox("POC",&p.poc);
    ImGui::SameLine();ImGui::Checkbox("Siatka",&p.grid);ImGui::SameLine();ImGui::Checkbox("Ryzyko +18 f",&p.heat);
    ImGui::SameLine();ImGui::Checkbox("Bot 1CC",&p.bot);ImGui::SameLine();ImGui::Checkbox("Duch B",&p.ghost);
    if(ImGui::GetContentRegionAvail().x>760) ImGui::SameLine();
    board::forecastControl(u.style.forecast);
    if((p.bot || p.heat || u.style.forecast) && !p.a.tape.get(p.f)) ImGui::TextColored(amber,"Brak danych obiektów dla tej klatki. Podłącz zapis w zakładce Karty.");
    const char* tabs[]={"Edycja","Ruch i zdarzenia","Karty i duch","Przejęcie i gałęzie","Klip","Projekt"};
    ImGui::BeginDisabled(p.take!=0);
    for(int i=0;i<6;++i) {
        if(i) ImGui::SameLine();
        if(option(tabs[i],p.panel==i)) {p.panel=i;p.stroke.reset();}
    }
    ImGui::EndDisabled();
    ImGui::Separator();
    ImGui::BeginDisabled(p.take!=0);
    ImGui::Checkbox("Pętla A-B",&p.loop);ImGui::SameLine();
    ImGui::Checkbox("Podział A/B",&u.split);ImGui::SameLine();
    if(ImGui::Button("Kino")) u.cinema=true;
    ImGui::SameLine();if(ImGui::Button("F11")) cycleScreen(app,true);
    ImGui::SameLine();if(ImGui::Button("1x")) {u.zoom=1;u.center={192,224};}
    ImGui::SameLine();ImGui::Text("%.1fx",u.zoom);ImGui::SameLine();
    if(ImGui::Button("PNG") && app.snapshot) attempt(p.message,app.snapshot);
    ImGui::EndDisabled();
    if(p.panel==5) project(app);
    if(p.panel==0 || p.panel==3)
        ImGui::TextColored(amber,"Zmiana wejść może rozjechać przebieg gry. Suma kontrolna 0x0C..0x0F jest przeliczana automatycznie.");
    if(p.panel==0) editTools(app);
    if(p.panel==1) movement(p);
    if(p.panel==2) recordings(app);
    if(p.panel==3) branches(app);
    if(p.panel==4) exportTools(app);
    if(p.take==0 && !p.message.empty()) {
        ImGui::PushTextWrapPos(0);ImGui::TextColored(mint,"%s",p.message.c_str());ImGui::PopTextWrapPos();
        if(ImGui::IsItemClicked()) ImGui::SetClipboardText(p.message.c_str());
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Kliknij, aby skopiować komunikat.");
    }
    ImGui::EndChild();
}
} // namespace studio
