#pragma once
namespace studio {
inline constexpr ImU32 accents34[]={board::aqua,board::gold,board::violet,IM_COL32(255,118,153,255),IM_COL32(114,180,255,255)};
inline void drawAnalyzer(AppState& app) {
    auto& p=app.player;auto& a=app.lab;
    if(a.busy) {
        ImGui::TextColored(mint,"Obliczenia w toku...");
        if(ImGui::Button("Przerwij")) a.worker.request_stop();
        return;
    }
    if(ImGui::Button("Mapa śmierci / Przelicz")) {
        a.launch([&a,root=app.stateDir](std::stop_token t){
            analyzer::Atlas tmp;tmp.scan(root,t);
            if(!t.stop_requested()) a.atlas=std::move(tmp);
        });return;
    }
    ImGui::SameLine();
    if(ImGui::Button("Zapisz profile kart")) attempt(a.message,[&]{
        int n=a.atlas.save(app.stateDir/L"settings.ini");
        a.message="Zapisano profili: "+std::to_string(n)+". Włącz Profile kart w Asysta + > HUD / REC. Zmiana od kolejnej karty.";
    });
    ImGui::SameLine();
    ImGui::Text("%d plików   %d trafień   %d pominiętych",a.atlas.files,int(a.atlas.deaths.size()),a.atlas.errors);
    if(!a.message.empty()) ImGui::TextWrapped("%s",a.message.c_str());
    bool ok=app.replayA && !p.doc.tracks.empty() && p.a.tape.rec && p.n()>0;
    ImGui::BeginChild("atlas",{272,0},true);
    ImGui::TextColored(mint,"Mapa śmierci  /  wszystkie etapy");
    board::View v{ImGui::GetWindowDrawList(),ImGui::GetCursorScreenPos(),.61f};
    ImGui::Dummy({235,274});board::scene(v,nullptr,{});
    int grid[14][12]={},peak=1;
    for(auto pt:a.atlas.deaths) {
        auto& cell=grid[std::clamp(int(pt.y/32),0,13)][std::clamp(int(pt.x/32),0,11)];
        peak=std::max(peak,++cell);
    }
    for(int y=0;y<14;y++) for(int x=0;x<12;x++) if(int n=grid[y][x]) {
        v.rect({x*32.f,y*32.f},{x*32.f+31,y*32.f+31},IM_COL32(255,73,109,40+190*n/peak));
        v.text({x*32.f+3,y*32.f+2},std::to_string(n).c_str(),board::white);
    }
    ImGui::TextWrapped("Zdarzenia ze wszystkich plików. Kopie i nakładające się nagrania mogą liczyć ten sam moment kilka razy.");
    ImGui::Separator();
    ImGui::TextColored(mint,"Karty  /  min. 60 klatek SREC");
    for(auto& [key,row]:a.atlas.cards)
        ImGui::Text("S%d #%d   %d HIT   %s",key.first,key.second,row.deaths,row.frames<60?"...":row.policy()==1?"Unik":"DPS");
    ImGui::EndChild();ImGui::SameLine();
    ImGui::BeginChild("decision");
    if(!ok) {ImGui::TextWrapped("Otwórz A w Replay Edit i podłącz nagranie w Karty i duch.");ImGui::EndChild();return;}
    if(!a.matches(p)) a.bind(p);
    int f=p.f;
    ImGui::SetNextItemWidth(250);
    if(ImGui::SliderInt("Klatka",&f,0,p.n()-1,"%d",ImGuiSliderFlags_AlwaysClamp)) p.seek(f);
    ImGui::SameLine();
    if(ImGui::Button("Napraw serię Od..Do")) {
        a.bind(p);a.lo=p.lo;a.hi=p.hi;
        a.launch([&a,r=p.a,k=p.track().keys](std::stop_token t) mutable {a.batch.run(std::move(r),std::move(k),a.lo,a.hi,t);a.ready=!t.stop_requested();});
        ImGui::EndChild();return;
    }
    if(a.ready) {
        auto& b=a.batch;
        ImGui::Text("%d..%d  |  fragmenty %d/%d  |  klatki kolizji %d > %d",a.lo,a.hi,b.fixed,b.tried,b.before,b.after);
        if(b.fixed && ImGui::Button("Zastosuj serię do A")) {
            if(p.doc.apply(p.idx,[&](auto& keys){keys=b.keys;})) afterEdit(app);
            a.bind(p);
        }
    }
    if(!p.a.tape.get(f) || p.a.tape.get(f)->dialogue) {ImGui::TextDisabled("Brak danych walki w tej klatce.");ImGui::EndChild();return;}
    if(a.at!=f) {
        a.at=f;
        int n=1;
        while(n<30 && f+n<p.n() && p.a.tape.get(f+n) && !p.a.tape.get(f+n)->dialogue) ++n;
        a.tree=analyzer::branches(p.a,f,n);
        a.hit=analysis34::contact(p,f);
        a.leadFrames=a.hit<0?-1:analyzer::lead(p.a,a.hit,analysis34::repairRange(p,a.hit).second);
    }
    ImGui::TextColored(mint,"Reakcja  /  najpóźniejszy skuteczny ruch po prostej");
    if(a.hit<0) ImGui::TextDisabled("Brak kontaktu w promieniu 120 klatek.");
    else if(a.leadFrames<0) ImGui::Text("f %d   Brak prostego uniku w ostatnich 45 klatkach.",a.hit);
    else {
        ImGui::Text("Kontakt f %d   Start %d f wcześniej (%.0f ms)",a.hit,a.leadFrames,a.leadFrames*1000./60.);
        ImGui::SameLine();if(ImGui::SmallButton("Pokaż start")) p.seek(a.hit-a.leadFrames);
    }
    ImGui::TextColored(mint,"Drzewo decyzji  /  symulacja do 30 klatek");
    ImGui::TextWrapped("Ocena = 100 za klatkę bez trafienia + odstęp (do 40 px) - 1 za ruch. Porównanie stałych kierunków, bez zmian kursu.");
    if(ImGui::TreeNodeEx("Pozycja gracza",ImGuiTreeNodeFlags_DefaultOpen)) {
        int i=0;
        for(auto& b:a.tree) {
            ImGui::PushID(i);
            bool collision=b.margin<=0;
            ImGui::PushStyleColor(ImGuiCol_Text,collision?amber:i?ImGui::GetStyleColorVec4(ImGuiCol_Text):mint);
            if(ImGui::TreeNode("detail","%-4s %-6s   %4.0f pkt    %2d f    %s",!b.d.x&&!b.d.y?"Stój":b.d.x<0?(b.d.y<0?"LG":b.d.y?"LD":"L"):b.d.x?(b.d.y<0?"PG":b.d.y?"PD":"P"):b.d.y<0?"G":"D",b.slow?"Shift":"",b.score,b.clear,collision?"Kolizja":!i?"Najlepszy":b.score==a.tree.front().score?"Remis":"Niższa ocena")) {
                ImGui::Text("Zapas %.1f px   Koniec (%.0f, %.0f)   Różnica %.1f",std::min(b.margin,9999.f),b.xy.back().x,b.xy.back().y,a.tree.front().score-b.score);
                ImGui::TreePop();
            }
            ImGui::PopStyleColor();ImGui::PopID();++i;
        }
        ImGui::TreePop();
    }
    ImGui::EndChild();
}
inline void drawFour(AppState& app) {
    auto& q=app.four;
    ImGui::TextColored(mint,"Porównanie czterech powtórek  /  szacowane pozycje z plików RPY");
    ImGui::SetNextItemWidth(138);
    if(ImGui::SliderInt("Plansza",&q.stage,1,7,"%d",ImGuiSliderFlags_AlwaysClamp)) {
        for(int i=0;i<4;i++) q.refresh(i);
        q.cursor=0;
    }
    ImGui::SameLine();
    if(ImGui::Button("Kopiuj otwarte A i B")) attempt(q.message,[&]{
        if(app.replayA) q.set(0,*app.replayA);
        if(app.replayB) q.set(1,*app.replayB);
    });
    int limit=0;
    for(int i=0;i<4;i++){
        ImGui::PushID(i);
        if(i) ImGui::SameLine();
        if(ImGui::Button((std::string("Otwórz ")+char('A'+i)).c_str()) && app.openFileDialog) attempt(q.message,[&]{
            auto path=app.openFileDialog(L"Powtórka (*.rpy)\0*.rpy\0",L"Wybierz powtórkę");
            if(!path.empty()) q.set(i,replay::parseFile(path));
        });
        limit=std::max(limit,int(q.paths[i].xy.size())-1);
        ImGui::PopID();
    }
    if(!q.message.empty()) ImGui::TextWrapped("%s",q.message.c_str());
    for(int i=0;i<4;i++) if(q.sources[i] && q.index[i]<0) ImGui::TextDisabled("%c   %s   /   brak S%d",'A'+i,q.sources[i]->fileName.c_str(),q.stage);
    if(!limit){ImGui::TextDisabled("Wybierz planszę występującą w nagraniach. Extra = 7.");return;}
    q.cursor=std::min(q.cursor,limit);
    ImGui::SetNextItemWidth(350);
    ImGui::SliderInt("Klatka",&q.cursor,0,limit,"%d",ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine();if(ImGui::Button("Całość")) q.cursor=limit;
    auto origin=ImGui::GetCursorScreenPos();
    float zoom=std::clamp((ImGui::GetContentRegionAvail().y-12)/448.f,.60f,1.05f);
    board::View v{ImGui::GetWindowDrawList(),origin,zoom};
    ImGui::Dummy({384*zoom,448*zoom});ImGui::SameLine();
    board::scene(v,nullptr,{});
    ImGui::BeginChild("stats4",{0,0});
    for(int i=0;i<4;i++){
        auto& r=q.sources[i];auto& xy=q.paths[i].xy;
        auto color=accents34[i];
        ImGui::PushStyleColor(ImGuiCol_Text,color);
        ImGui::TextWrapped("%c   %s",'A'+i,r?r->fileName.c_str():"---");
        ImGui::PopStyleColor();
        if(!r || q.index[i]<0) {ImGui::TextDisabled("Brak planszy");continue;}
        auto& s=r->stages[q.index[i]];
        int end=std::min(int(xy.size())-1,q.cursor);
        int stride=std::max(1,end/1200);
        for(int j=0;j<end;j+=stride) v.line(xy[j],xy[std::min(j+stride,end)],(color&0xffffff)|0x98000000,1.4f);
        v.circle(xy[end],8-i*1.6f,color,false);
        ImGui::Text("%s   |   %.2f s   |   wynik końca planszy %u",replay::shotName(r->shot),s.totalFrames/60.,s.endScore);
        ImGui::Text("Trafienia ~%d   Bomby %d   Shift %.1f%%   Strzał %.2f s",s.deathCount,s.bombPresses,100.*s.focusRatio,s.shootFrames/60.);
        double minutes=std::max(1,int(s.totalFrames))/3600.;
        ImGui::Text("Tempo %.0f pkt/min   Atak %.1f%%   Bomby/min %.2f",(double(s.endScore)-(q.index[i]?r->stages[q.index[i]-1].endScore:0))/minutes,100.*s.shootFrames/std::max(1,int(s.totalFrames)),s.bombPresses/minutes);
        ImGui::Separator();
    }
    ImGui::TextWrapped("Suwak ustawia wspólny czas od początku planszy. Statystyki obejmują całą planszę. Kopiowanie pobiera oryginały bez zmian z edytora.");
    ImGui::EndChild();
}
inline void drawAnalysis34(AppState& app) {
    auto& p=app.player;
    if(!app.replayA || p.doc.tracks.empty() || !p.a.tape.rec) {
        ImGui::TextWrapped("W Replay Edit otwórz powtórkę A i wybierz planszę. W Karty i duch podłącz nagranie A (.srec lub ślad TXT).");
        return;
    }
    int at=p.f;
    ImGui::SetNextItemWidth(295);
    if(ImGui::SliderInt("Klatka A",&at,0,p.n()-1,"%d",ImGuiSliderFlags_AlwaysClamp)) p.seek(at);
    ImGui::SameLine();ImGui::SetNextItemWidth(114);
    ImGui::SliderInt("Horyzont",&app.escapeFrames,5,60,"%d f",ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine();ImGui::SetNextItemWidth(108);
    ImGui::SliderInt("Krok mapy",&app.stepRisk,1,60,"%d f",ImGuiSliderFlags_AlwaysClamp);
    auto f=p.a.tape.get(at);
    if(!f || f->dialogue) {ImGui::TextDisabled("Brak klatki walki. Wybierz inny moment.");return;}
    int n=0;
    while(n<app.escapeFrames && at+n<p.n() && p.a.tape.get(at+n) && !p.a.tape.get(at+n)->dialogue) ++n;
    std::array<int,7> key{p.idx,at,p.lo,p.hi,p.a.tape.offset,n,p.n()};
    if(app.analysisKey!=key || app.lastAnalysis.lock()!=p.a.tape.rec || app.analysisSerial!=p.doc.serial) {
        app.escapes=analysis34::escapes(p.a.tape,at,p.a.xy[at],n);
        app.shots=analysis34::fire(p,std::max(0,p.lo),std::min(p.hi,p.n()-1));
        app.analysisKey=key;app.lastAnalysis=p.a.tape.rec;app.analysisSerial=p.doc.serial;
        app.repairMessage.clear();
    }
    float zoom=std::clamp((ImGui::GetContentRegionAvail().y-12)/448.f,.60f,1.05f);
    board::View v{ImGui::GetWindowDrawList(),ImGui::GetCursorScreenPos(),zoom};
    ImGui::Dummy({384*zoom,448*zoom});ImGui::SameLine();
    auto opt=app.tools.options(p);opt.heat=false;
    v.dl->PushClipRect(v.origin,v.pos({384,448}),true);
    board::scene(v,f,opt);
    for(int i=int(app.escapes.size())-1;i>=0;i--) {
        auto& pts=app.escapes[i].points;
        for(size_t j=1;j<pts.size();j++) v.line(pts[j-1],pts[j],accents34[i],2);
        v.circle(pts.back(),3,accents34[i]);
    }
    v.circle(p.a.xy[at],4,board::white);v.dl->PopClipRect();
    ImGui::BeginChild("details34",{0,0});
    ImGui::TextColored(mint,"Drogi ucieczki   /   %d kolejnych klatek",n);
    for(int i=0;i<int(app.escapes.size());i++) {
        auto& e=app.escapes[i];
        ImGui::PushStyleColor(ImGuiCol_Text,accents34[i]);
        ImGui::Text("%d. %s%s %s  %d f   |   %d/%d   |   %s%.1f px",i+1,e.d.x<0?"L":e.d.x>0?"P":"",e.d.y<0?"G":e.d.y>0?"D":"",
            e.slow?"Shift":"szybko",e.move,e.safe,n,e.margin>9999?">":"",std::min(e.margin,9999.f));
        ImGui::PopStyleColor();
    }
    ImGui::TextWrapped("L/P = lewo/prawo, G/D = góra/dół. Po ruchu stój. Ujemny odstęp oznacza kolizję.");
    ImGui::Separator();
    auto& d=app.shots;
    ImGui::TextColored(mint,"DPS bossa   /   zakres A %d .. %d",p.lo,p.hi);
    if(d.target) {
        ImGui::Text("W linii %.2f s (%.1f%%)   Poza %.2f s   Bez Z %.2f s",d.aligned/60.,100.*d.aligned/d.target,d.off/60.,d.idle/60.);
        if(d.first>=0 && ImGui::SmallButton("Pierwsza strata pozycji")) p.seek(d.first);
    } else ImGui::TextDisabled("Brak podatnego bossa w zakresie.");
    ImGui::TextDisabled("Bez symulacji obrażeń. Brak danych dla %d klatek.",d.missing);
    ImGui::BeginDisabled(app.tasJob.live!=0);
    if(ImGui::Button("Napraw najbliższe trafienie (TAS)")) attempt(app.repairMessage,[&]{
        int hit=analysis34::contact(p,at);
        if(hit<0) throw std::runtime_error("Brak kolizji w odległości 120 klatek.");
        auto [lo,hi]=analysis34::repairRange(p,hit);
        if(lo>=hit) throw std::runtime_error("Brak ciągłego nagrania przed trafieniem.");
        training::Sample sample;
        for(int j=lo;j<=hi;j++) sample.push_back(*p.a.tape.get(j));
        auto& keys=p.track().keys;
        tas::Options o;o.iterations=app.tasIters;o.threads=app.tasThreads;
        app.tasInput=p.a.tape.rec;app.tasOffset=p.a.tape.offset;app.tasSerial=p.doc.serial;
        app.tasCursor=hit-lo;app.tasGhost=true;app.tasGoal=0;
        app.tasJob.start(std::move(sample),p.a.xy[lo],edit::Keys(keys.begin()+lo,keys.begin()+hi+1),p.idx,lo,o);
        p.lo=lo;p.hi=hi;app.tasMessage="Naprawa kolizji f "+std::to_string(hit)+". Sprawdź przeżyte klatki przed zastosowaniem.";
        app.trainTab=2;
    });
    ImGui::EndDisabled();
    if(!app.repairMessage.empty()) ImGui::TextWrapped("%s",app.repairMessage.c_str());
    ImGui::TextColored(mint,"Mapa ryzyka   /   czerwony = bliżej zagrożenia");
    float z=std::clamp((ImGui::GetContentRegionAvail().x-32)/1536.f,.20f,.38f);
    for(int i=0;i<4;i++) {
        if(i) ImGui::SameLine();
        ImGui::BeginGroup();
        int t=at+i*app.stepRisk;
        auto fr=p.a.tape.get(t);
        if(!fr || t>=p.n() || fr->dialogue) {ImGui::TextDisabled("Brak f %d",t);ImGui::Dummy({384*z,448*z});}
        else {
            if(ImGui::SmallButton(("f "+std::to_string(t)).c_str())) p.seek(t);
            board::View map{ImGui::GetWindowDrawList(),ImGui::GetCursorScreenPos(),z};
            ImGui::Dummy({384*z,448*z});map.rect({0,0},{384,448},board::dark);
            board::heatmap(map,*fr,0);map.circle(p.a.xy[t],6,board::white);
        }
        ImGui::EndGroup();
    }
    ImGui::EndChild();
}
}
