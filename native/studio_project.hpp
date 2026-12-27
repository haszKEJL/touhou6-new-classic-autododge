#pragma once
namespace studio {
constexpr ImU32 markerColors[]={board::aqua,board::gold,board::violet,board::danger};
inline void cycleScreen(AppState& app,bool full) {
    auto& t=app.tools;t.full=full;t.cinema=full;
    if(app.fullscreen) app.fullscreen(full);
}
inline void project(AppState& app) {
    auto& t=app.tools;auto& p=app.player;auto& d=p.doc;
    ImGui::TextColored(mint,"Zakładki");
    ImGui::SetNextItemWidth(240);ImGui::InputText("##note",t.note,sizeof(t.note));
    for(int i=0;i<4;i++) {
        ImGui::SameLine();ImGui::PushID(i);
        if(ImGui::ColorButton("##c",ImGui::ColorConvertU32ToFloat4(markerColors[i]),0,{20.f,i==t.color?24.f:17.f})) t.color=i;
        ImGui::PopID();
    }
    ImGui::SameLine();
    if(ImGui::Button("Dodaj zakładkę")) attempt(p.message,[&]{
        t.marks.push_back({p.track().number,p.f,t.color,*t.note?t.note:"Zakładka"});
        t.saveNotes();*t.note=0;
    });
    ImGui::BeginChild("notes",{0,87},true);
    for(size_t i=0;i<t.marks.size();++i) {
        auto& m=t.marks[i];if(m.stage!=p.track().number) continue;
        ImGui::PushID(int(i));ImGui::PushStyleColor(ImGuiCol_Text,markerColors[m.color]);
        if(ImGui::Selectable(("f "+std::to_string(m.f)+"   "+m.note).c_str(),false,0,{350,0})) p.seek(m.f);
        ImGui::PopStyleColor();ImGui::SameLine();
        bool remove=ImGui::SmallButton("Usuń");ImGui::PopID();
        if(remove){t.marks.erase(t.marks.begin()+i);attempt(p.message,[&]{t.saveNotes();});break;}
    }
    ImGui::EndChild();
    ImGui::TextColored(mint,"Historia klawiszy   /   do 100 operacji");
    ImGui::SameLine();
    std::error_code ec;
    if(fs::is_regular_file(t.project/"autosave.rpy",ec) && ImGui::SmallButton("Odzyskaj autozapis") &&
        (!d.unsaved || (app.confirmDiscard && app.confirmDiscard()))) attempt(p.message,[&]{t.recover(p,*app.replayA,app.other());});
    ImGui::BeginChild("changes",{0,112},true);
    int target=-1,n=int(d.past.size());
    for(int i=0;i<=n+int(d.future.size());++i) {
        std::string label="Początek historii";
        if(i) {
            auto& op=i<=n?d.past[i-1]:d.future[d.future.size()-(i-n)];
            label=std::to_string(i)+"    S"+std::to_string(d.tracks[op.index].number)+"    f "+std::to_string(op.at)+" ... "+std::to_string(op.at+op.after.size()-1);
        }
        if(ImGui::Selectable(label.c_str(),i==n)) target=i;
    }
    ImGui::EndChild();
    if(target>=0) while(target!=int(d.past.size())) undo(app,target>int(d.past.size()));
    ImGui::TextColored(mint,"Widok i skróty");
    auto color=[](const char* title,ImU32& c) {
        auto v=ImGui::ColorConvertU32ToFloat4(c);
        if(ImGui::ColorEdit3(title,&v.x,ImGuiColorEditFlags_NoInputs)) c=ImGui::ColorConvertFloat4ToU32(v);
    };
    color("Pociski",t.style.bullet);ImGui::SameLine();color("Lasery",t.style.beam);ImGui::SameLine();color("Wrogowie",t.style.enemy);
    ImGui::SetNextItemWidth(180);ImGui::SliderFloat("Szerokość podglądu",&t.ratio,.25f,.6f);
    ImGui::SetNextItemWidth(210);ImGui::Combo("Krok i pauza",&t.shortcuts,"Strzałki / Spacja\0J / L / K\0");
    ImGui::SetNextItemWidth(130);ImGui::Combo("##profile",&t.profile,"Profil 1\0Profil 2\0Profil 3\0");
    for(bool save:{true,false}) {
        ImGui::SameLine();
        if(ImGui::Button(save?"Zapisz profil":"Wczytaj profil")) attempt(p.message,[&]{t.preset(p,save);p.message=save?"Zapisano profil.":"Wczytano profil.";});
    }
}
inline void library(AppState& app) {
    auto& t=app.tools;
    ImGui::BeginChild("library",{0,0},true);
    ImGui::SetNextItemWidth(206);ImGui::InputTextWithHint("##find","Plik, gracz, data",t.query,sizeof(t.query));
    ImGui::SameLine();ImGui::Checkbox("Ulubione",&t.stars);ImGui::SameLine();
    ImGui::SetNextItemWidth(180);ImGui::Combo("##sort",&t.sort,"Najnowsze\0Wynik\0Ocena\0Najmniej trafień\0");
    ImGui::SameLine();
    if(ImGui::Button("Odśwież")) {
        attempt(app.archive.error,[&]{app.archive.scan(app.replayDir,app.destination()/L"Archive",true);});
        app.loadLibrary();
    }
    ImGui::SameLine(); ImGui::Text("%zu powtórek, pominięto %d",t.items.size(),t.invalid);
    if(option("Archiwum rekordów",app.archive.browsing)) {app.archive.browsing=!app.archive.browsing;app.loadLibrary();}
    ImGui::SameLine();ImGui::TextDisabled("Nowe kopie w sesji %d   |   Pominięte pliki RPY %d   |   Trafienia są szacowane",app.archive.copies,app.archive.invalid);
    if(!app.archive.error.empty()) ImGui::TextWrapped("%s",app.archive.error.c_str());
    if(app.archive.browsing) ImGui::TextWrapped("%s",pathUtf8(app.destination()/L"Archive").c_str());
    std::stable_sort(t.items.begin(),t.items.end(),[&](auto& a,auto& b){
        if(a.star!=b.star) return a.star>b.star;
        return t.sort==1?a.score>b.score:t.sort==2?a.rating>b.rating:t.sort==3?a.hits<b.hits:a.time>b.time;
    });
    auto lower=[](std::string s){for(char& c:s)c=char(std::tolower((unsigned char)c));return s;};
    ImGui::BeginChild("list",{-340,0},true);
    for(auto& it:t.items) {
        if((t.stars&&!it.star)||lower(it.name+" "+it.date).find(lower(t.query))==std::string::npos) continue;
        ImGui::PushID(it.key.c_str());
        auto o=ImGui::GetCursorScreenPos();auto dl=ImGui::GetWindowDrawList();
        ImGui::Dummy({72,78});dl->AddRectFilled(o,{o.x+70,o.y+78},board::dark);
        auto pos=[&](Vec p){return ImVec2{o.x+p.x*.18f,o.y+p.y*.17f};};
        for(size_t i=1;i<it.thumb.size();++i) dl->AddLine(pos(it.thumb[i-1]),pos(it.thumb[i]),board::aqua);
        ImGui::SameLine();ImGui::BeginGroup();
        ImGui::TextColored(mint,"%s   %s",it.name.c_str(),it.date.c_str());
        ImGui::Text("%u pkt    |   trafienia ~%d    |    X %d",it.score,it.hits,it.bombs);
        if(ImGui::Button("Otwórz A") && app.loadReplayA(it.path)) {app.tab=3;t.library=false;app.selectedReplayA=-1;}
        ImGui::SameLine();if(ImGui::Button("Porównaj B") && app.loadReplayB(it.path)) app.selectedReplayB=-1;
        ImGui::SameLine();bool ch=ImGui::Checkbox("Ulubiona",&it.star);
        ImGui::SameLine();ImGui::SetNextItemWidth(103);
        ch|=ImGui::SliderInt("Ocena",&it.rating,0,5,"%d / 5",ImGuiSliderFlags_AlwaysClamp);
        if(ch) attempt(t.notice,[&]{plus::replace(t.root/it.key/"rating",std::to_string(it.star)+" "+std::to_string(it.rating));});
        ImGui::EndGroup();ImGui::Separator();ImGui::PopID();
    }
    ImGui::EndChild();ImGui::SameLine();ImGui::BeginChild("progress",{0,0},true);
    ImGui::TextColored(mint,"Historia wg daty zapisu pliku");
    std::vector<const plus::Item*> sorted;
    for(auto& i:t.items) sorted.push_back(&i);
    std::sort(sorted.begin(),sorted.end(),[](auto a,auto b){return a->time<b->time;});
    for(int i=0;i<3 && !sorted.empty();++i) {
        std::vector<float> vals;
        for(auto it:sorted) vals.push_back(i==0?float(it->score):float(i==1?it->hits:it->bombs));
        ImGui::PlotLines(i==0?"Punkty":i==1?"Miss ~":"Bomby",vals.data(),int(vals.size()),0,nullptr,0,FLT_MAX,{225,48});
    }
    ImGui::TextWrapped("Trafienia z death_*.txt   %zu\nZ zapasem bomb   %d   |   brak danych   %d",t.deaths.size(),t.unused,t.unknown);
    auto o=ImGui::GetCursorScreenPos();auto dl=ImGui::GetWindowDrawList();
    int bins[14][12]={};int peak=1;
    for(auto pt:t.deaths) {
        int x=std::clamp(int(pt.x/32),0,11),y=std::clamp(int(pt.y/32),0,13);
        peak=std::max(peak,++bins[y][x]);
    }
    for(int y=0;y<14;y++) for(int x=0;x<12;x++) {
        auto v=bins[y][x];ImVec2 a{o.x+x*18.f,o.y+y*18.f},b{a.x+17,a.y+17};
        dl->AddRectFilled(a,b,v?IM_COL32(92+163*v/peak,61,97,255):board::lineColor);
        if(ImGui::IsMouseHoveringRect(a,b)) ImGui::SetTooltip("%d trafień",v);
    }
    ImGui::Dummy({216,256});
    if(ImGui::CollapsingHeader("Trafienia z zapasem bomb")) for(auto& [path,bombs]:t.bombHits) {
        if(ImGui::Selectable((std::to_string(bombs)+" X   "+pathUtf8(path.filename())).c_str())) {
            app.loadBlackbox(path);app.tab=0;
        }
    }
    ImGui::TextColored(mint,"Pełne karty SREC bez trafienia");
    auto& cards=t.cardStats;
    if(cards.empty()) ImGui::TextWrapped("Potrzebne pełne karty z nagrania A lub z ReplayEdit / Recordings.");
    if(t.skippedCaptures) ImGui::TextDisabled("Pominięte nagrania SREC %d",t.skippedCaptures);
    for(auto& [label,s]:cards) ImGui::TextWrapped("%s    %d/%d",label.c_str(),s.first,s.second);
    ImGui::TextWrapped("%s",t.notice.c_str());
    ImGui::EndChild();ImGui::EndChild();
}
}
