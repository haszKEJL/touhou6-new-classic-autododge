#pragma once
namespace studio {
inline void drawScenario(AppState& app) {
    auto& e=app.editor;auto& p=e.pattern;
    ImGui::BeginChild("##workshop",{445,0},false);
    ImGui::TextColored(mint,"Scenariusz treningowy");
    ImGui::BeginDisabled(e.running);
    if(ImGui::Button("Zapisz kopię")) attempt(e.status,[&]{e.status=pathUtf8(p.save(app.destination()/L"Scenarios"));});
    ImGui::SameLine();
    if(ImGui::Button("Wczytaj SCN") && app.openFileDialog) attempt(e.status,[&]{
        auto file=app.openFileDialog(L"Scenariusz (*.scn)\0*.scn\0",L"Wczytaj scenariusz");
        if(file.empty()) return;
        p=scenario::Pattern::load(file);e.selected=0;e.reset();e.status=pathUtf8(file);
    });
    ImGui::SameLine();
    if(ImGui::Button("Nowy")) ImGui::OpenPopup("nowy");
    if(ImGui::BeginPopup("nowy")) {
        ImGui::TextUnformatted("Zastąpić bieżący układ?");
        if(ImGui::Button("Pusty układ")) {p={};p.parts.clear();e.reset();e.selected=0;e.status.clear();ImGui::CloseCurrentPopup();}
        ImGui::SameLine();
        if(ImGui::Button("Przykład")) {p={};e.reset();e.selected=0;e.status.clear();ImGui::CloseCurrentPopup();}
        ImGui::EndPopup();
    }
    bool changed=false;
    ImGui::PushItemWidth(235);
    constexpr auto clamp=ImGuiSliderFlags_AlwaysClamp;
    if(ImGui::SliderInt("Czas (klatki)",&p.length,60,7200,"%d",clamp)) {
        for(auto& d:p.parts) {
            d.start=std::min(d.start,p.length-1);d.length=std::min(d.length,p.length-d.start);
            d.warning=std::min(d.warning,d.length-1);
        }
        changed=true;
    }
    changed|=ImGui::Checkbox("Boss",&p.enabled);
    if(p.enabled) {
        changed|=ImGui::SliderFloat("Ruch w bok",&p.amplitude,0,180,"%.1f px",clamp);
        changed|=ImGui::SliderInt("Okres ruchu",&p.period,60,1800,"%d f",clamp);
    }
    ImGui::Combo("Klik na planszy",&e.place,"Źródło ataku\0Środek ruchu bossa\0Start gracza\0");
    ImGui::Separator();
    ImGui::BeginDisabled(p.parts.size()>=16);
    auto add=[&](scenario::Source s){
        s.start=std::min(e.cursor,p.length-1);s.length=std::min(s.length,p.length-s.start);
        s.warning=std::min(s.warning,s.length-1);e.selected=int(p.parts.size());p.parts.push_back(s);e.place=0;changed=true;
    };
    if(ImGui::Button("+ Fala")) add({});
    ImGui::SameLine();if(ImGui::Button("+ Laser")) add(scenario::Source::beam());
    ImGui::EndDisabled();
    if(!p.parts.empty()) {
        ImGui::SameLine();
        if(ImGui::Button("Usuń element")) {
            p.parts.erase(p.parts.begin()+e.selected);e.selected=std::max(0,e.selected-1);changed=true;
        }
    }
    if(!p.parts.empty()) {
        auto label=[&](int i) {
            auto& x=p.parts[i];return std::to_string(i+1)+(x.laser?"  Laser  /  f ":"  Fala  /  f ")+std::to_string(x.start);
        };
        if(ImGui::BeginCombo("Element",label(e.selected).c_str())) {
            for(int i=0;i<int(p.parts.size());++i) if(ImGui::Selectable(label(i).c_str(),i==e.selected)) e.selected=i;
            ImGui::EndCombo();
        }
        auto& d=p.parts[e.selected];
        changed|=ImGui::Checkbox("Z pozycji bossa",&d.follow);
        changed|=ImGui::SliderInt("Początek",&d.start,0,p.length-1,"%d f",clamp);
        d.length=std::min(d.length,p.length-d.start);
        changed|=ImGui::SliderInt("Czas emisji",&d.length,1,p.length-d.start,"%d f",clamp);
        d.warning=std::min(d.warning,d.length-1);
        if(d.laser) {
            changed|=ImGui::SliderInt("Ostrzeżenie",&d.warning,0,d.length-1,"%d f",clamp);
        } else {
            changed|=ImGui::SliderInt("Pociski na falę",&d.count,1,64,"%d",clamp);
            changed|=ImGui::SliderInt("Odstęp fal",&d.period,5,300,"%d f",clamp);
            changed|=ImGui::SliderFloat("Prędkość",&d.speed,.5f,12,"%.1f px/f",clamp);
        }
        changed|=ImGui::SliderFloat("Kąt startowy",&d.angle,-360,360,"%.1f deg",clamp);
        changed|=ImGui::SliderFloat("Obrót",&d.spin,-4,4,"%.2f deg/f",clamp);
        changed|=ImGui::SliderFloat(d.laser?"Szerokość":"Promień",&d.size,1,48,"%.1f px",clamp);
    }
    ImGui::PopItemWidth();ImGui::EndDisabled();
    if(!e.status.empty()) ImGui::TextWrapped("%s",e.status.c_str());
    ImGui::EndChild();ImGui::SameLine();
    ImGui::BeginChild("##arena",{0,0},true);
    if(ImGui::Button("Graj od początku")) e.start(false);
    ImGui::SameLine();if(ImGui::Button("Test bota")) e.start(true);
    ImGui::SameLine();if(ImGui::Button("Stop")) e.running=false;
    ImGui::SameLine();if(ImGui::Button("Reset")) e.reset();
    ImGui::SameLine();board::forecastControl(app.tools.style.forecast);
    ImGui::TextDisabled("Strzałki / Shift   |   60 klatek/s   |   tylko Studio");
    ImGui::Checkbox("Auto Restart po trafieniu",&e.retry);ImGui::SameLine();ImGui::Text("Powtórzenia: %d",e.retries);
    if(ImGui::GetIO().AppFocusLost) e.running=false;
    if(e.running) {
        auto key=[](ImGuiKey k){return int(ImGui::IsKeyDown(k));};
        auto mask=deck::buttons({key(ImGuiKey_RightArrow)-key(ImGuiKey_LeftArrow),
                                  key(ImGuiKey_DownArrow)-key(ImGuiKey_UpArrow)},ImGui::GetIO().KeyShift,false);
        e.clock+=std::min(.10f,ImGui::GetIO().DeltaTime)*60;
        while(e.clock>=1 && e.running) {e.clock-=1;e.step(mask);}
    }
    ImGui::BeginDisabled(e.running);
    ImGui::SetNextItemWidth(216);
    changed|=ImGui::SliderInt("Klatka",&e.cursor,0,p.length-1,"%d",clamp);
    ImGui::EndDisabled();ImGui::SameLine();
    auto o=ImGui::GetCursorScreenPos();
    ImGui::Dummy({1,ImGui::GetTextLineHeight()});
    auto start=ImGui::GetCursorScreenPos();
    float zoom=std::clamp(std::min((ImGui::GetContentRegionAvail().y-12)/448.f,(ImGui::GetContentRegionAvail().x-6)/384.f),.57f,1.65f);
    board::View v{ImGui::GetWindowDrawList(),start,zoom};
    ImGui::InvisibleButton("##moveSource",{384*zoom,448*zoom});
    if(ImGui::IsItemClicked() && !e.running) {
        auto m=ImGui::GetMousePos();
        Vec at{std::clamp((m.x-start.x)/zoom,8.f,376.f),std::clamp((m.y-start.y)/zoom,16.f,432.f)};
        if(e.place==1) p.boss=at;
        else if(e.place==2) p.spawn=at;
        else if(!p.parts.empty()) {auto& d=p.parts[e.selected];d.follow=false;d.pos=at;}
        changed=true;
    }
    if(changed) {int t=e.cursor;e.reset();e.cursor=std::clamp(t,0,p.length-1);}
    auto frame=p.at(e.cursor);
    char info[160]{};
    const char* status=e.hit?"Trafienie":e.finished?"Ukończono":e.running?(e.bot?"Bot":"Gracz"):"Podgląd";
    if(e.margin>=9999) std::snprintf(info,sizeof(info),"%s   |   %zu / 640 pocisków",status,frame.bullets.size());
    else std::snprintf(info,sizeof(info),"%s   |   min %.1f px   |   %zu / 640",status,e.margin,frame.bullets.size());
    v.dl->AddText(o,e.hit?board::danger:board::aqua,info);
    v.dl->PushClipRect(start,v.pos({384,448}),true);
    board::scene(v,&frame,app.tools.style);
    if(!e.running && !p.parts.empty()) {
        auto& src=p.parts[e.selected];
        v.circle(src.follow && p.enabled?p.bossAt(e.cursor):src.pos,10,board::gold,false);
    }
    v.circle(e.pos,7,e.hit?board::danger:board::aqua,false);v.circle(e.pos,2,board::white);
    v.dl->PopClipRect();ImGui::EndChild();
}
inline void drawComparison(AppState& app) {
    auto& job=app.comparison;
    ImGui::TextColored(mint,"Porównanie silników   /   2.6.0 i %s",app::version);
    ImGui::TextWrapped("Oba boty zaczynają z tej samej pozycji i dostają te same przeszkody. Każdy gra do trafienia lub końca fragmentu. Po przerwie w danych zaczyna się nowa próba. Bez bomb i przeliczania zachowania bossa.");
    ImGui::BeginDisabled(job.live);
    ImGui::BeginDisabled(!app.player.a.tape.rec);
    if(ImGui::Button("Nagranie A")) attempt(app.compareMessage,[&]{app.compareMessage.clear();job.start(app.player.a.tape.rec);});
    ImGui::EndDisabled();ImGui::SameLine();ImGui::BeginDisabled(app.recording.empty());
    if(ImGui::Button("Ślad z analizatora")) attempt(app.compareMessage,[&]{
        app.compareMessage.clear();auto r=std::make_shared<capture::Recording>();
        r->frames=app.recording.frames;r->fileName=app.recording.fileName;job.start(r);
    });
    ImGui::EndDisabled();ImGui::SameLine();
    if(ImGui::Button("Wybierz nagranie") && app.openFileDialog) attempt(app.compareMessage,[&]{
        auto file=app.openFileDialog(L"Nagrania (*.srec, *.txt)\0*.srec;*.txt\0",L"Porównaj na nagraniu");
        if(!file.empty()) {app.compareMessage.clear();job.start(capture::openRecording(file));}
    });
    ImGui::EndDisabled();
    if(!app.compareMessage.empty()) ImGui::TextWrapped("%s",app.compareMessage.c_str());
    if(job.source.empty() && !job.total) return;
    ImGui::TextWrapped("%s",job.source.c_str());
    if(job.live) {
        ImGui::ProgressBar(float(job.done)/std::max(job.total,1),{340,14});ImGui::SameLine();
        if(ImGui::Button("Przerwij")) job.cancel();
        return;
    }
    if(!job.error.empty()) {ImGui::TextWrapped("%s",job.error.c_str());return;}
    auto& r=job.result;
    ImGui::Text("%d fragmentów   |   %d klatek walki",r.pairs,r.frames);
    if(ImGui::BeginTable("##comparison",5,ImGuiTableFlags_Borders|ImGuiTableFlags_RowBg)) {
        for(auto title:{"Silnik","Bez trafienia","Bezpieczne klatki","Ze strzałem","Min. odstęp"}) ImGui::TableSetupColumn(title);
        ImGui::TableHeadersRow();
        auto row=[&](const char* title,const compare_engines::Stats& s) {
            ImGui::TableNextRow();ImGui::TableNextColumn();ImGui::TextUnformatted(title);
            ImGui::TableNextColumn();ImGui::Text("%d / %d",s.passed,r.pairs);
            ImGui::TableNextColumn();ImGui::Text("%d / %d",s.safe,r.frames);
            ImGui::TableNextColumn();ImGui::Text("%d",s.shots);
            ImGui::TableNextColumn();if(s.margin<9999) ImGui::Text("%.2f px",s.margin);else ImGui::TextUnformatted("brak");
        };
        row("2.6.0",r.older);row(app::version,r.current);ImGui::EndTable();
    }
}
}
