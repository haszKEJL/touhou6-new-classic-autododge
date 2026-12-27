#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include "blackbox_player.hpp"
#include "build_guard.hpp"
#include "imgui.h"
#include "replay.hpp"
#include "version.hpp"
#include "studio_export.hpp"
#include "studio_training.hpp"
#include "studio_route_tuner.hpp"
#include "studio_tas.hpp"
#include "studio_scenario.hpp"
#include "studio_archive.hpp"
#include "session_stats.hpp"
#include "studio_compare.hpp"
#include "studio_plus.hpp"
#include "studio_analysis.hpp"
#include "analyzer.hpp"

namespace studio {
inline void applyTheme() {
    auto& s=ImGui::GetStyle();
    ImGui::StyleColorsDark();
    s.WindowRounding=5; s.ChildRounding=4; s.FrameRounding=3; s.PopupRounding=4; s.GrabRounding=3;
    s.WindowPadding={10,8}; s.FramePadding={8,4}; s.ItemSpacing={8,6}; s.ItemInnerSpacing={6,4};
    s.WindowBorderSize=1; s.ChildBorderSize=1; s.ScrollbarSize=11;
    auto* c=s.Colors;
    c[ImGuiCol_WindowBg]={.045f,.047f,.075f,1};
    c[ImGuiCol_ChildBg]={.074f,.078f,.115f,1};
    c[ImGuiCol_Border]={.19f,.18f,.27f,1};
    c[ImGuiCol_Text]={.93f,.94f,.98f,1};
    c[ImGuiCol_TextDisabled]={.54f,.57f,.67f,1};
    c[ImGuiCol_FrameBg]={.13f,.13f,.20f,1};
    c[ImGuiCol_FrameBgHovered]={.21f,.18f,.31f,1};
    c[ImGuiCol_FrameBgActive]={.28f,.22f,.40f,1};
    c[ImGuiCol_Button]={.19f,.16f,.29f,1};
    c[ImGuiCol_ButtonHovered]={.34f,.25f,.48f,1};
    c[ImGuiCol_ButtonActive]={.44f,.30f,.62f,1};
    c[ImGuiCol_CheckMark]={.51f,.87f,.77f,1};
    c[ImGuiCol_Header]={.29f,.21f,.43f,1};
    c[ImGuiCol_HeaderHovered]={.36f,.26f,.53f,1};
    c[ImGuiCol_HeaderActive]={.42f,.29f,.60f,1};
    c[ImGuiCol_TableHeaderBg]={.13f,.12f,.20f,1};
    c[ImGuiCol_TableBorderStrong]={.22f,.20f,.32f,1};
    c[ImGuiCol_TableBorderLight]={.14f,.14f,.21f,1};
    c[ImGuiCol_TableRowBgAlt]={.095f,.098f,.145f,0.6f};
    c[ImGuiCol_SliderGrab]={.51f,.87f,.77f,0.85f};
    c[ImGuiCol_SliderGrabActive]={.76f,.59f,1.f,1.f};
}

struct Labels {
    std::array<const char*,6> tabs;
    const char *open, *refresh, *files, *noFiles, *play, *pause, *recompute, *speed;
    const char *hitboxes, *poc, *route280, *recorded, *current280;
    const char *openA, *openB, *clearB, *compareTitle, *stageBreakdown, *eventTimeline, *resourcesChart;
    const char *detectAuto, *pickExe, *runChecks, *exportReport, *signaturesTitle, *capabilitiesTitle;
    const char *noRecording, *noReplay, *noBuild, *saveOk, *saveErr;
};

inline const Labels& labels(int lang) {
    static constexpr std::array<Labels,3> kTable{{
        {{"Black Box","Replay Analyzer","Game Version Guard","Replay Edit","Live","Lab"},
         "Open...","Refresh","Recordings","No files found.","Play","Pause","Recompute","Speed",
         "Hitboxes","POC Y=128","Route","Recorded","Current",
         "Open A...","Compare B...","Clear B","Comparison (A -> B)","Per-stage breakdown","Stage event timeline","Start resources by stage",
         "Auto-detect","Browse EXE...","Run regression checks","Export report...","Signature checks","Optional features",
         "Select a death_*.txt or --trace file to inspect.","Select a th6_*.rpy replay file to analyze.","Select th06nc.exe or click Auto-detect.","Report exported.","Export failed."},
        {{"Czarna skrzynka","Analizator powtórek","Diagnostyka wersji gry","Replay Edit","Na żywo","Trening"},
         "Otwórz...","Odśwież","Pliki","Brak plików.","Odtwórz","Pauza","Przelicz","Tempo",
         "Hitboxy","POC Y=128","Trasa","Nagrane","Obecne",
         "Otwórz A...","Porównaj B...","Wyczyść B","Porównanie (A -> B)","Podział na plansze","Oś zdarzeń planszy","Zasoby na start plansz",
         "Wykryj auto","Wybierz EXE...","Uruchom test regresji","Eksportuj raport...","Weryfikacja sygnatur","Opcjonalne funkcje",
         "Wybierz plik death_*.txt lub --trace.","Wybierz powtórkę th6_*.rpy do analizy.","Wybierz th06nc.exe lub kliknij Wykryj auto.","Raport zapisany.","Błąd zapisu raportu."},
        {{"Чёрный ящик","Анализатор повторов","Проверка версии игры","Replay Edit","Монитор","Тренировка"},
         "Открыть...","Обновить","Файлы","Файлы не найдены.","Играть","Пауза","Пересчитать","Скорость",
         "Хитбоксы","POC Y=128","Маршрут","Запись","Текущий",
         "Открыть A...","Сравнить B...","Сброс B","Сравнение (A -> B)","Разбивка по этапам","Шкала событий этапа","Ресурсы на старте этапов",
         "Автопоиск","Выбрать EXE...","Запустить проверку","Экспорт отчёта...","Проверка сигнатур","Дополнительные функции",
         "Выберите файл death_*.txt или --trace.","Выберите повтор th6_*.rpy.","Выберите th06nc.exe или нажмите Автопоиск.","Отчёт сохранён.","Ошибка сохранения."}
    }};
    return kTable[size_t(std::clamp(lang,0,2))];
}

inline std::string dirText(Direction d) {
    if(d.x==0 && d.y==0) return "STOP";
    std::string s;
    if(d.y<0) s+="U";
    if(d.y>0) s+="D";
    if(d.x<0) s+="L";
    if(d.x>0) s+="R";
    return s;
}

inline std::string pathUtf8(const std::filesystem::path& p) {
    auto u8=p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()),u8.size());
}

struct AppState {
    int language=1; // Polish default
    int tab=0;
    deck::Player player;
    plus::Tools tools;
    std::function<void(bool)> fullscreen;
    std::function<void()> snapshot;
    std::deque<std::filesystem::path> drops;
    capture::Live live;
    capture::Review review;
    clip::Export clip;
    training::Batch training;
    route_tuner::Job routeTuner;
    tas::Job tasJob;
    scenario::Editor editor;
    best_runs::Archive archive;
    compare_engines::Job comparison;
    std::string compareMessage;
    session_stats::Meter meter;
    double meterAt=-1;
    bool hasMeter=false;
    analyzer::Lab lab;
    analysis34::Four four;
    std::weak_ptr<const capture::Recording> lastAnalysis;
    std::array<int,7> analysisKey{};
    uint64_t analysisSerial=0;
    std::vector<analysis34::Escape> escapes;
    analysis34::Fire shots;
    int escapeFrames=30,stepRisk=10;
    std::string repairMessage;
    int trainTab=0,tuneCard=4,tasGoal=0,tasIters=60;
    float tasMargin=2.0f;
    int tasThreads=tas::threadCount(0),tasOffset=0,tasCursor=0;
    uint64_t tasSerial=0;
    std::weak_ptr<const capture::Recording> tasInput;
    bool tasGhost=true;
    bool matches(const tas::Report& r) const {
        return replayA && player.idx==r.stage && player.a.tape.rec &&
            player.a.tape.rec==tasInput.lock() && tasOffset==player.a.tape.offset &&
            player.doc.serial==tasSerial && r.startFrame>=0 && r.endFrame<int(player.a.xy.size())-1;
    }
    std::string routeTuneMessage,tasMessage;
    int attempts=16,testLength=120,liveStage=1;
    std::string trainingMessage,liveMessage,logText;
    double logUpdated=-1;
    deck::Impact hit;
    bool showDanger=false,liveGhost=true,livePad=true;
    int liveOffset=0;
    ImVec2 pianoOrigin{};
    float pianoCell=0;
    const replay::Replay* other() const { return replayB ? &*replayB:nullptr; }
    std::filesystem::path destination() const {return stateDir/L"ReplayEdit";}
    std::function<bool()> confirmDiscard;

    // Tab 0: Black box
    std::filesystem::path blackboxDir;
    std::vector<std::filesystem::path> blackboxFiles;
    blackbox_player::Recording recording;
    std::string blackboxError;
    int selectedBlackbox=-1;
    int frameIndex=0;
    bool playing=false;
    float playAccum=0.f;
    float speed=1.f;
    bool showHitboxes=true;
    bool showPoc=true;
    bool showRecomputed=true;
    bool recScore=true;
    bool recRage=true;
    bool recOneCC=true;

    // Tab 1: Replay analyzer
    std::filesystem::path replayDir;
    std::vector<std::filesystem::path> replayFiles;
    std::optional<replay::Replay> replayA;
    std::optional<replay::Replay> replayB;
    std::string replayError;
    int selectedStageIdx=0;
    int selectedReplayA=-1;
    int selectedReplayB=-1;

    // Tab 2: Build guard
    std::filesystem::path stateDir;
    std::filesystem::path exePath;
    std::optional<build_guard::BuildReport> buildReport;
    std::string buildMessage;
    bool buildMessageOk=true;

    // Optional Win32 file dialogs injected by studio.cpp (null in headless tests).
    std::function<std::filesystem::path(const wchar_t* filter,const wchar_t* title)> openFileDialog;
    std::function<std::filesystem::path(const wchar_t* defaultName,const wchar_t* title)> saveFileDialog;

    void refreshLists() {
        blackboxFiles=blackbox_player::listBlackboxFiles(blackboxDir);
        replayFiles=replay::listReplays(replayDir);
    }

    void loadLibrary() {
        refreshLists();
        tools.load(archive.browsing?replay::listReplays(destination()/L"Archive"):replayFiles,blackboxFiles);
    }
    void loadBlackbox(const std::filesystem::path& p) {
        try {
            recording=blackbox_player::loadFile(p);
            hit=deck::impact(recording);
            blackboxError.clear();
            frameIndex=recording.empty() ? 0:int(recording.frames.size())-1;
            playing=false;
            playAccum=0.f;
        } catch(const std::exception& e) {
            blackboxError=e.what();
        }
    }

    bool loadReplayA(const std::filesystem::path& p) {
        try {
            if(player.doc.unsaved && (!confirmDiscard || !confirmDiscard())) return false;
            replay::Source source;
            auto next=replay::parseFile(p,&source);
            deck::Player temp;
            temp.init(next,std::move(source),other(),stateDir);
            tools.open(next,stateDir);
            player=std::move(temp);
            replayA=std::move(next);
            replayError.clear();
            selectedStageIdx=0;return true;
        } catch(const std::exception& e) {
            replayError=e.what();return false;
        }
    }

    bool loadReplayB(const std::filesystem::path& p) {
        try {
            auto next=replay::parseFile(p);
            for(auto& stage:next.stages) if(stage.totalFrames>600000) throw std::runtime_error("Zbyt długa plansza B.");
            replayB=std::move(next);
            player.ghostTapes={};
            if(replayA) player.rebuild(*replayA,other());
            replayError.clear();return true;
        } catch(const std::exception& e) {
            replayError=e.what();return false;
        }
    }

    void runBuildCheck() {
        if(exePath.empty()) return;
        buildReport=build_guard::inspectExecutable(exePath,stateDir);
        buildMessage.clear();
    }

    void initDefaults() {
        stateDir=build_guard::defaultStateFolder();tools.root=stateDir/L"Studio";
        blackboxDir=stateDir;
        exePath=build_guard::detectSteamGamePath();
        if(!exePath.empty()) {
            auto candidate=exePath.parent_path()/L"replay";
            std::error_code ec;
            if(std::filesystem::is_directory(candidate,ec)) replayDir=candidate;
        }
        refreshLists();
        if(!blackboxFiles.empty()) { selectedBlackbox=0; loadBlackbox(blackboxFiles[0]); }
        if(!replayFiles.empty() && loadReplayA(replayFiles[0])) selectedReplayA=0;
        if(recording.empty() && replayA) {tab=3;liveStage=player.track().number;}
        if(!exePath.empty()) runBuildCheck();
    }
};

inline void drawBlackboxCanvas(AppState& app,const ImVec2& avail) {
    const auto& fr=app.recording.frames[size_t(app.frameIndex)];
    const bool hasRec=size_t(app.frameIndex)<app.recording.recomputed.size() &&
                      app.recording.recomputed[size_t(app.frameIndex)].valid;
    const auto* rf=hasRec ? &app.recording.recomputed[size_t(app.frameIndex)]:nullptr;

    constexpr float fieldW=384.f, fieldH=448.f;
    float scale=std::max(0.5f,std::min((avail.x-12.f)/fieldW,(avail.y-12.f)/fieldH));
    ImVec2 drawSz{fieldW*scale,fieldH*scale};
    ImVec2 cursor=ImGui::GetCursorScreenPos();
    ImVec2 origin{cursor.x+(avail.x-drawSz.x)*0.5f,cursor.y+(avail.y-drawSz.y)*0.5f};
    ImVec2 br{origin.x+drawSz.x,origin.y+drawSz.y};
    ImGui::Dummy(avail);

    auto* dl=ImGui::GetWindowDrawList();
    dl->AddRectFilled(origin,br,IM_COL32(10,11,20,255),4.f);
    dl->PushClipRect(origin,br,true);
    auto scr=[&](Vec p) { return ImVec2{origin.x+p.x*scale,origin.y+p.y*scale}; };

    board::View view{dl,origin,scale};
    if(app.showDanger) board::heatmap(view,fr);
    board::forecast(view,fr,app.tools.style.forecast);
    board::inspect(view,&fr);
    // Subtle coordinate grid.
    for(float x=64;x<fieldW;x+=64) dl->AddLine(scr({x,0}),scr({x,fieldH}),IM_COL32(34,36,54,140),1.f);
    for(float y=64;y<fieldH;y+=64) dl->AddLine(scr({0,y}),scr({fieldW,y}),IM_COL32(34,36,54,140),1.f);

    if(app.showPoc) {
        for(float x=0;x<fieldW;x+=16) {
            dl->AddLine(scr({x,128}),scr({std::min(fieldW,x+10.f),128}),IM_COL32(255,208,96,180),1.3f);
        }
        dl->AddText({origin.x+6,scr({0,112}).y},IM_COL32(255,208,96,210),"POC Y=128");
    }

    // Enemies
    for(const auto& e:fr.enemies) {
        if(e.life<=0) continue;
        if(app.showHitboxes) {
            if(e.damageable) {
                dl->AddRect(scr({e.p.x-e.size.x*.5f,e.p.y-e.size.y*.5f}),
                            scr({e.p.x+e.size.x*.5f,e.p.y+e.size.y*.5f}),
                            IM_COL32(105,255,158,215),0,0,1.4f);
            }
            if(e.collidable) {
                dl->AddRect(scr({e.p.x-e.size.x/3.f,e.p.y-e.size.y/3.f}),
                            scr({e.p.x+e.size.x/3.f,e.p.y+e.size.y/3.f}),
                            IM_COL32(255,77,64,230),0,0,1.6f);
            }
        }
        dl->AddCircleFilled(scr(e.p),e.boss ? 6.f*scale:3.f*scale,
                            e.boss ? IM_COL32(215,120,255,220):IM_COL32(120,200,255,180),16);
    }

    // Lasers
    for(const auto& l:fr.lasers) {
        if(l.phase==2) continue;
        auto [a,b]=laserSegment(l,0);
        Vec dir{std::cos(l.angle),std::sin(l.angle)};
        Vec n{-dir.y,dir.x};
        float halfW=std::max(1.f,l.width*(l.phase==1 ? .25f:.18f));
        ImVec2 q0=scr({a.x+n.x*halfW,a.y+n.y*halfW});
        ImVec2 q1=scr({a.x-n.x*halfW,a.y-n.y*halfW});
        ImVec2 q2=scr({b.x-n.x*halfW,b.y-n.y*halfW});
        ImVec2 q3=scr({b.x+n.x*halfW,b.y+n.y*halfW});
        bool blade=l.width>=20 && l.end-l.start>220;
        ImU32 fill=l.phase==0 ? IM_COL32(255,220,82,55):(blade ? IM_COL32(255,72,110,95):IM_COL32(255,121,221,75));
        ImU32 edge=l.phase==0 ? IM_COL32(255,220,82,220):(blade ? IM_COL32(255,95,125,245):IM_COL32(255,121,221,235));
        dl->AddQuadFilled(q0,q1,q2,q3,fill);
        dl->AddQuad(q0,q1,q2,q3,edge,blade ? 2.f:1.3f);
    }

    // Bullets
    for(const auto& b:fr.bullets) {
        auto c=scr(b.p);
        float r=std::max(1.5f,b.radius*scale);
        bool warning=(b.state==2);
        bool reaim=(b.exFlags&0x0080u)!=0;
        bool accel=(b.exFlags&0x0010u)!=0;
        ImU32 fill=warning ? IM_COL32(255,220,82,70):(accel ? IM_COL32(255,175,70,130):IM_COL32(255,121,221,110));
        ImU32 edge=warning ? IM_COL32(255,220,82,225):IM_COL32(255,121,221,235);
        dl->AddCircleFilled(c,r,fill,12);
        if(app.showHitboxes) dl->AddCircle(c,r,edge,12,1.1f);
        if(reaim) dl->AddCircle(c,r+2.2f,IM_COL32(255,150,55,235),12,1.3f);
    }

    // Recorded target & arrow
    auto pc=scr(fr.player);
    if(fr.hasTarget) {
        auto g=scr(fr.target);
        dl->AddCircle(g,6.f*scale,IM_COL32(203,167,255,210),20,1.6f);
        dl->AddLine({g.x-4*scale,g.y},{g.x+4*scale,g.y},IM_COL32(203,167,255,210),1.3f);
        dl->AddLine({g.x,g.y-4*scale},{g.x,g.y+4*scale},IM_COL32(203,167,255,210),1.3f);
    }
    if(fr.autoMove && (fr.dir.x!=0 || fr.dir.y!=0)) {
        float spd=fr.focus ? fr.slow:fr.fast;
        Vec v=velocity(fr.dir,spd);
        auto end=scr({fr.player.x+v.x*8.f,fr.player.y+v.y*8.f});
        dl->AddLine(pc,end,IM_COL32(255,255,255,220),2.f);
        dl->AddCircleFilled(end,3.f,IM_COL32(255,255,255,240),10);
    }

    // Recomputed route preview
    if(app.showRecomputed && rf && rf->path.count>=2) {
        bool blocked=rf->path.searched && rf->path.safeFrames==0;
        ImU32 col=blocked ? IM_COL32(255,113,118,240):IM_COL32(92,235,213,235);
        for(int i=1;i<rf->path.count;++i) {
            auto a=scr(rf->path.points[size_t(i-1)]), b=scr(rf->path.points[size_t(i)]);
            dl->AddLine(a,b,IM_COL32(10,14,24,180),3.8f);
            dl->AddLine(a,b,col,1.8f);
            if(i%5==0) dl->AddCircleFilled(b,2.4f,col,10);
        }
        auto tail=scr(rf->path.points[size_t(rf->path.count-1)]);
        dl->AddCircle(tail,4.5f,col,16,1.6f);
    }

    // Player exact hitbox core
    float pr=std::max(2.f,fr.radius*scale);
    dl->AddCircleFilled(pc,pr+1.2f,IM_COL32(9,8,24,230),16);
    dl->AddCircleFilled(pc,pr,IM_COL32(255,255,255,255),16);
    dl->AddCircle(pc,pr+1.2f,IM_COL32(92,235,213,255),16,1.3f);

    if(app.hit.index==app.frameIndex) board::highlight(view,fr,app.hit);
    // Hit badge on final recorded frame
    if(app.recording.hit.frame && app.frameIndex+1==int(app.recording.frames.size())) {
        std::string txt=app.recording.hit.format(app.language);
        dl->AddRectFilled({origin.x+6,origin.y+6},{origin.x+drawSz.x-6,origin.y+26},IM_COL32(60,18,28,215),3.f);
        dl->AddText({origin.x+12,origin.y+8},IM_COL32(255,165,155,255),txt.c_str());
    }

    dl->PopClipRect();
    dl->AddRect(origin,br,IM_COL32(72,68,102,255),4.f,0,1.2f);
}

inline void drawSafeSparkline(AppState& app,float width,float height) {
    ImVec2 p0=ImGui::GetCursorScreenPos();
    ImVec2 p1{p0.x+width,p0.y+height};
    ImGui::Dummy({width,height});
    auto* dl=ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0,p1,IM_COL32(13,14,24,255),3.f);
    dl->AddRect(p0,p1,IM_COL32(48,46,72,255),3.f);
    const size_t n=app.recording.frames.size();
    if(n<2) return;
    auto xAt=[&](size_t i){ return p0.x+4.f+float(i)/float(n-1)*(width-8.f); };
    auto yAt=[&](int sf){ return p1.y-4.f-std::clamp(float(sf)/50.f,0.f,1.f)*(height-8.f); };
    // Reference 20-frame line
    float y20=yAt(20);
    dl->AddLine({p0.x+4,y20},{p1.x-4,y20},IM_COL32(255,195,90,75),1.f);
    if(app.recording.hasDecisions) {
        for(size_t i=1;i<n;++i) {
            int a=app.recording.frames[i-1].safeFrames;
            int b=app.recording.frames[i].safeFrames;
            ImU32 col=b==0 ? IM_COL32(255,100,110,235):IM_COL32(203,167,255,210);
            dl->AddLine({xAt(i-1),yAt(a)},{xAt(i),yAt(b)},col,1.4f);
        }
    }
    if(app.showRecomputed && app.recording.recomputed.size()==n) {
        for(size_t i=1;i<n;++i) {
            if(!app.recording.recomputed[i-1].valid || !app.recording.recomputed[i].valid) continue;
            int a=app.recording.recomputed[i-1].safeFrames;
            int b=app.recording.recomputed[i].safeFrames;
            dl->AddLine({xAt(i-1),yAt(a)},{xAt(i),yAt(b)},IM_COL32(92,235,213,220),1.4f);
        }
    }
    float cx=xAt(size_t(app.frameIndex));
    dl->AddLine({cx,p0.y+2},{cx,p1.y-2},IM_COL32(255,255,255,210),1.4f);
    dl->AddCircleFilled({xAt(n-1),yAt(app.recording.frames.back().safeFrames)},3.5f,IM_COL32(255,95,95,255),12);
}

inline void drawBlackboxTab(AppState& app,const Labels& L,float dt) {
    if(!app.recording.empty() && !ImGui::GetIO().WantTextInput) {
        int last=int(app.recording.frames.size())-1;
        if(ImGui::IsKeyPressed(ImGuiKey_Space,false)) {
            if(app.frameIndex==last) app.frameIndex=0;
            app.playing=!app.playing; app.playAccum=0;
        }
        int delta=int(ImGui::IsKeyPressed(ImGuiKey_RightArrow))-int(ImGui::IsKeyPressed(ImGuiKey_LeftArrow));
        if(delta) {app.playing=false;app.frameIndex=std::clamp(app.frameIndex+delta*(ImGui::GetIO().KeyShift?10:1),0,last);}
    }
    if(app.playing && !app.recording.empty()) {
        app.playAccum+=dt*60.f*app.speed;
        while(app.playAccum>=1.f) {
            app.playAccum-=1.f;
            if(app.frameIndex+1<int(app.recording.frames.size())) ++app.frameIndex;
            else { app.playing=false; break; }
        }
    }

    ImGui::BeginChild("bb_left",{250,0},true);
    if(ImGui::Button(L.open,{112,0}) && app.openFileDialog) {
        auto picked=app.openFileDialog(L"Blackbox/Trace (*.txt)\0death_*.txt;trace*.txt;*.txt\0All files\0*.*\0",L"Open blackbox file");
        if(!picked.empty()) { app.selectedBlackbox=-1; app.loadBlackbox(picked); }
    }
    ImGui::SameLine();
    if(ImGui::Button(L.refresh,{112,0})) app.refreshLists();
    ImGui::Separator();
    ImGui::TextDisabled("%s (%zu)",L.files,app.blackboxFiles.size());
    ImGui::BeginChild("bb_list",{0,180},true);
    if(app.blackboxFiles.empty()) ImGui::TextWrapped("%s",L.noFiles);
    for(size_t i=0;i<app.blackboxFiles.size();++i) {
        auto name=pathUtf8(app.blackboxFiles[i].filename());
        if(ImGui::Selectable(name.c_str(),app.selectedBlackbox==int(i))) {
            app.selectedBlackbox=int(i);
            app.loadBlackbox(app.blackboxFiles[i]);
        }
    }
    ImGui::EndChild();
    ImGui::Separator();
    ImGui::Checkbox(L.hitboxes,&app.showHitboxes);
    ImGui::Checkbox(L.poc,&app.showPoc);
    ImGui::Checkbox(app.language==1?"Ryzyko +18 f":"Danger +18 f",&app.showDanger);
    ImGui::SameLine();ImGui::TextDisabled("v%s",app::version);
    board::forecastControl(app.tools.style.forecast);
    ImGui::Checkbox(L.route280,&app.showRecomputed);
    ImGui::Checkbox("Score",&app.recScore); ImGui::SameLine();
    ImGui::Checkbox("RAGE",&app.recRage); ImGui::SameLine();
    ImGui::Checkbox("1CC",&app.recOneCC);
    if(!app.recScore) app.recRage=false;
    ImGui::BeginDisabled(app.recording.empty());
    if(ImGui::Button(L.recompute,{-1,0})) {
        blackbox_player::recomputeAll(app.recording,app.recScore,app.recRage,app.recOneCC,false);
    }
    ImGui::EndDisabled();
    if(!app.blackboxError.empty()) ImGui::TextColored({1,.55f,.5f,1},"%s",app.blackboxError.c_str());
    if(!app.recording.empty()) {
        ImGui::Separator();
        int zero=deck::firstUnsafe(app.recording);
        ImGui::BeginDisabled(zero<0);
        if(ImGui::Button("Pierwsze safeFrames = 0",{-1,0})) {app.frameIndex=zero;app.playing=false;}
        ImGui::EndDisabled();
        for(int step:{-1,1}) {
            if(step==1) ImGui::SameLine();
            if(ImGui::Button(step<0?"< Faza":"Faza >",{108,0})) {
                app.frameIndex=deck::phaseJump(app.recording,app.frameIndex,step);app.playing=false;
            }
        }
        if(app.hit.index>=0) {
            if(ImGui::Button("Pokaż trafienie",{-1,0})) {app.frameIndex=app.hit.index;app.playing=false;}
            ImGui::TextColored({1,.42f,.4f,1},"Kandydat %c%d | %.2f px/f",app.hit.type,app.hit.object,app.hit.speed);
            ImGui::Text("0x%04X  |  pasuje %d",app.hit.flags,app.hit.matches);
        } else if(app.recording.hit.frame) ImGui::TextDisabled("Brak pewnego obiektu");
        ImGui::TextColored({.76f,.59f,1,1},"HIT: %s",app.recording.hit.format(app.language).c_str());
        ImGui::TextDisabled("f=%u  (%zu)",app.recording.hit.frame,app.recording.frames.size());
        if(!app.recording.header.empty()) ImGui::TextWrapped("%s",app.recording.header.c_str());
    }
    ImGui::EndChild();

    ImGui::SameLine();
    const float rightW=290.f;
    const float centerW=std::max(320.f,ImGui::GetContentRegionAvail().x-rightW-10.f);
    ImGui::BeginChild("bb_center",{centerW,0},true);
    if(app.recording.empty()) {
        ImGui::TextDisabled("%s",L.noRecording);
    } else {
        app.frameIndex=std::clamp(app.frameIndex,0,int(app.recording.frames.size())-1);
        float availH=std::max(260.f,ImGui::GetContentRegionAvail().y-72.f);
        drawBlackboxCanvas(app,{ImGui::GetContentRegionAvail().x,availH});
        ImGui::Separator();
        if(ImGui::Button("|<<")) { app.frameIndex=0; app.playing=false; } ImGui::SameLine();
        if(ImGui::Button("-10")) { app.frameIndex=std::max(0,app.frameIndex-10); app.playing=false; } ImGui::SameLine();
        if(ImGui::Button("-1")) { app.frameIndex=std::max(0,app.frameIndex-1); app.playing=false; } ImGui::SameLine();
        if(ImGui::Button(app.playing ? L.pause:L.play,{76,0})) { app.playing=!app.playing; }
        ImGui::SameLine();
        if(ImGui::Button("+1")) { app.frameIndex=std::min(int(app.recording.frames.size())-1,app.frameIndex+1); app.playing=false; } ImGui::SameLine();
        if(ImGui::Button("+10")) { app.frameIndex=std::min(int(app.recording.frames.size())-1,app.frameIndex+10); app.playing=false; } ImGui::SameLine();
        if(ImGui::Button(">>|")) { app.frameIndex=int(app.recording.frames.size())-1; app.playing=false; } ImGui::SameLine();
        ImGui::SetNextItemWidth(110);
        const float speeds[]={0.25f,0.5f,1.f,2.f,4.f};
        const char* speedNames[]={"0.25x","0.5x","1.0x","2.0x","4.0x"};
        int sIdx=2;
        for(int i=0;i<5;++i) if(std::abs(app.speed-speeds[i])<0.05f) sIdx=i;
        if(ImGui::Combo("##spd",&sIdx,speedNames,5)) app.speed=speeds[sIdx];
        ImGui::SetNextItemWidth(-1);
        ImGui::SliderInt("##frame",&app.frameIndex,0,int(app.recording.frames.size())-1,
                         app.recording.frames[size_t(app.frameIndex)].frame ? "Frame idx %d":"Frame %d",ImGuiSliderFlags_AlwaysClamp);
    }
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild("bb_right",{0,0},true);
    if(!app.recording.empty()) {
        const auto& fr=app.recording.frames[size_t(app.frameIndex)];
        const bool hasRec=size_t(app.frameIndex)<app.recording.recomputed.size() &&
                          app.recording.recomputed[size_t(app.frameIndex)].valid;
        const auto* rf=hasRec ? &app.recording.recomputed[size_t(app.frameIndex)]:nullptr;
        ImGui::TextColored({.76f,.59f,1,1},"#%d  f=%u",app.frameIndex+1,fr.frame);
        ImGui::Separator();
        ImGui::Text("Pos: (%.1f, %.1f)  r=%.2f",fr.player.x,fr.player.y,fr.radius);
        ImGui::Text("Bullets: %zu  Lasers: %zu  Enemies: %zu",fr.bullets.size(),fr.lasers.size(),fr.enemies.size());
        ImGui::Text("Power: %d  Bombs: %d  Diff: %d",fr.power,fr.bombs,fr.difficulty);
        ImGui::Text("Card: %s  p=%d",fr.cardName.empty() ? "--":fr.cardName.c_str(),fr.extraPhase);
        ImGui::Separator();
        if(ImGui::BeginTable("cmp_dec",3,ImGuiTableFlags_Borders|ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Field");
            ImGui::TableSetupColumn(L.recorded);
            ImGui::TableSetupColumn(L.current280);
            ImGui::TableHeadersRow();
            auto row=[&](const char* k,const std::string& a,const std::string& b,bool highlight=false) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(k);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(a.c_str());
                ImGui::TableNextColumn();
                if(highlight) ImGui::TextColored({.51f,.87f,.77f,1},"%s",b.c_str());
                else ImGui::TextUnformatted(b.c_str());
            };
            row("Dir",app.recording.hasDecisions ? dirText(fr.dir):"--",rf ? dirText(rf->dir):"--");
            row("Shift",app.recording.hasDecisions ? (fr.focus ? "ON":"OFF"):"--",rf ? (rf->focus ? "ON":"OFF"):"--");
            row("Safe",app.recording.hasDecisions ? std::to_string(fr.safeFrames):"--",rf ? std::to_string(rf->safeFrames):"--",rf && rf->safeFrames>=20);
            char mbA[24]{}, mbB[24]{};
            std::snprintf(mbA,sizeof(mbA),"%.2f",fr.margin);
            if(rf) std::snprintf(mbB,sizeof(mbB),"%.2f",rf->margin);
            row("Margin",app.recording.hasDecisions ? mbA:"--",rf ? mbB:"--");
            row("Obj",app.recording.hasDecisions ? fr.objective:"--",rf ? rf->objective:"--");
            char msA[24]{}, msB[24]{};
            std::snprintf(msA,sizeof(msA),"%.2f",fr.decisionUs/1000.f);
            if(rf) std::snprintf(msB,sizeof(msB),"%.2f",rf->decisionUs/1000.f);
            row("ms",app.recording.hasDecisions ? msA:"--",rf ? msB:"--");
            ImGui::EndTable();
        }
        ImGui::Separator();
        ImGui::TextDisabled("safeFrames  |  REC / v%s",app::version);
        drawSafeSparkline(app,ImGui::GetContentRegionAvail().x,120.f);
    }
    ImGui::EndChild();
}

inline void drawResourcesChart(const replay::Replay& a,const replay::Replay* b,float width,float height) {
    ImVec2 p0=ImGui::GetCursorScreenPos();
    ImVec2 p1{p0.x+width,p0.y+height};
    ImGui::Dummy({width,height});
    auto* dl=ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0,p1,IM_COL32(13,14,24,255),4.f);
    dl->AddRect(p0,p1,IM_COL32(48,46,72,255),4.f);
    const size_t n=a.stages.size();
    if(!n) return;
    const float padL=36.f, padR=14.f, padT=24.f, padB=24.f;
    const float plotW=std::max(40.f,width-padL-padR);
    const float plotH=std::max(40.f,height-padT-padB);
    auto yVal=[&](float v,float maxV){ return p0.y+padT+plotH*(1.f-std::clamp(v/maxV,0.f,1.f)); };
    // Grid lines for 0..8
    for(int g=0;g<=8;g+=2) {
        float y=yVal(float(g),8.f);
        dl->AddLine({p0.x+padL,y},{p1.x-padR,y},IM_COL32(42,42,64,140),1.f);
        char lbl[8]{}; std::snprintf(lbl,sizeof(lbl),"%d",g);
        dl->AddText({p0.x+10,y-7},IM_COL32(150,155,175,210),lbl);
    }
    // Legend
    dl->AddRectFilled({p0.x+padL,p0.y+6},{p0.x+padL+10,p0.y+16},IM_COL32(130,222,196,240),2.f);
    dl->AddText({p0.x+padL+14,p0.y+4},IM_COL32(215,220,235,235),"Lives");
    dl->AddRectFilled({p0.x+padL+62,p0.y+6},{p0.x+padL+72,p0.y+16},IM_COL32(255,190,92,240),2.f);
    dl->AddText({p0.x+padL+76,p0.y+4},IM_COL32(215,220,235,235),"Bombs");
    dl->AddRectFilled({p0.x+padL+132,p0.y+6},{p0.x+padL+142,p0.y+16},IM_COL32(194,150,255,240),2.f);
    dl->AddText({p0.x+padL+146,p0.y+4},IM_COL32(215,220,235,235),"Power / 16");

    const float groupW=plotW/float(n);
    const float barW=std::min(22.f,std::max(6.f,(groupW-14.f)/3.f));
    for(size_t i=0;i<n;++i) {
        const auto& s=a.stages[i];
        float gx=p0.x+padL+groupW*float(i)+groupW*0.5f;
        float bx=gx-barW*1.5f-2.f;
        float y0=yVal(0.f,8.f);
        auto bar=[&](int idx,float v,ImU32 col) {
            float x=bx+float(idx)*(barW+2.f);
            float yt=yVal(v,8.f);
            dl->AddRectFilled({x,yt},{x+barW,y0},col,2.f);
        };
        bar(0,float(s.startLives),IM_COL32(130,222,196,230));
        bar(1,float(s.startBombs),IM_COL32(255,190,92,230));
        bar(2,float(s.startPower)/16.f,IM_COL32(194,150,255,230));
        // Overlay comparison run B ticks if matching stage exists.
        if(b) for(const auto& sb:b->stages) if(sb.stageNumber==s.stageNumber) {
            auto tick=[&](int idx,float v,ImU32 col) {
                float x=bx+float(idx)*(barW+2.f);
                float yt=yVal(v,8.f);
                dl->AddLine({x-1,yt},{x+barW+1,yt},col,2.f);
            };
            tick(0,float(sb.startLives),IM_COL32(255,255,255,235));
            tick(1,float(sb.startBombs),IM_COL32(255,255,255,235));
            tick(2,float(sb.startPower)/16.f,IM_COL32(255,255,255,235));
            break;
        }
        char tag[8]{};
        std::snprintf(tag,sizeof(tag),s.stageNumber==7 ? "Ex":"S%d",s.stageNumber);
        dl->AddText({gx-8,p1.y-18},IM_COL32(185,190,210,235),tag);
    }
}

inline void drawEventTimeline(const replay::StageData& st,int language,float width,float height) {
    ImVec2 p0=ImGui::GetCursorScreenPos();
    ImVec2 p1{p0.x+width,p0.y+height};
    ImGui::Dummy({width,height});
    auto* dl=ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0,p1,IM_COL32(13,14,24,255),4.f);
    dl->AddRect(p0,p1,IM_COL32(48,46,72,255),4.f);
    const float pad=12.f;
    const float ribbonY=p0.y+height*0.48f;
    const float ribbonH=28.f;
    dl->AddRectFilled({p0.x+pad,ribbonY-ribbonH*.5f},{p1.x-pad,ribbonY+ribbonH*.5f},IM_COL32(26,28,44,255),3.f);

    dl->AddText({p0.x+pad,p0.y+8},IM_COL32(215,220,235,235),replay::stageName(st.stageNumber));
    std::string rightTxt=replay::formatClock(st.totalFrames)+"  ("+std::to_string(st.totalFrames)+"f)";
    float rw=ImGui::CalcTextSize(rightTxt.c_str()).x;
    dl->AddText({p1.x-pad-rw,p0.y+8},IM_COL32(150,155,175,230),rightTxt.c_str());

    if(st.totalFrames==0) return;
    auto xAt=[&](uint32_t f){ return p0.x+pad+std::clamp(float(f)/float(st.totalFrames),0.f,1.f)*(width-pad*2.f); };
    ImVec2 mouse=ImGui::GetMousePos();
    bool hovered=ImGui::IsItemHovered();

    // Dialogue ticks (subtle background)
    for(const auto& b:st.bombs) {
        float x=xAt(b.frame);
        if(b.dialoguePulse) {
            dl->AddLine({x,ribbonY-ribbonH*.5f+2},{x,ribbonY+ribbonH*.5f-2},IM_COL32(120,130,165,115),1.f);
        } else {
            dl->AddLine({x,ribbonY-ribbonH*.5f-4},{x,ribbonY+ribbonH*.5f+4},IM_COL32(130,222,196,245),2.f);
        }
    }
    // Gaps (Death / TimeStop / Pause)
    for(const auto& g:st.gaps) {
        float xa=xAt(g.startFrame), xb=std::max(xa+4.f,xAt(g.endFrame));
        ImU32 col=g.kind==replay::GapKind::Death ? IM_COL32(255,90,95,245):
                  g.kind==replay::GapKind::TimeStop ? IM_COL32(180,130,255,220):IM_COL32(255,205,92,220);
        dl->AddRectFilled({xa,ribbonY-ribbonH*.5f},{xb,ribbonY+ribbonH*.5f},col,2.f);
        if(hovered && mouse.x>=xa-3 && mouse.x<=xb+3 && mouse.y>=ribbonY-ribbonH && mouse.y<=ribbonY+ribbonH) {
            ImGui::SetTooltip("%s  f=%u..%u (%uf)  %s",replay::gapLabel(g.kind,language),
                              g.startFrame,g.endFrame,g.length,replay::formatClock(g.startFrame).c_str());
        }
    }
    // Legend bottom
    float ly=p1.y-22.f;
    dl->AddRectFilled({p0.x+pad,ly+2},{p0.x+pad+10,ly+12},IM_COL32(255,90,95,245),2.f);
    dl->AddText({p0.x+pad+14,ly},IM_COL32(205,210,225,225),"Miss (61f)");
    dl->AddRectFilled({p0.x+pad+96,ly+2},{p0.x+pad+106,ly+12},IM_COL32(180,130,255,220),2.f);
    dl->AddText({p0.x+pad+110,ly},IM_COL32(205,210,225,225),"TimeStop");
    dl->AddRectFilled({p0.x+pad+188,ly+2},{p0.x+pad+198,ly+12},IM_COL32(255,205,92,220),2.f);
    dl->AddText({p0.x+pad+202,ly},IM_COL32(205,210,225,225),"Pause");
    dl->AddLine({p0.x+pad+258,ly+2},{p0.x+pad+258,ly+12},IM_COL32(130,222,196,245),2.f);
    dl->AddText({p0.x+pad+266,ly},IM_COL32(205,210,225,225),"Bomb X");
}

inline void drawReplayTab(AppState& app,const Labels& L) {
    ImGui::BeginChild("rpy_left",{250,0},true);
    if(ImGui::Button(L.openA,{112,0}) && app.openFileDialog) {
        auto picked=app.openFileDialog(L"Touhou 6 Replay (*.rpy)\0*.rpy\0All files\0*.*\0",L"Open replay A");
        if(!picked.empty() && app.loadReplayA(picked)) app.selectedReplayA=-1;
    }
    ImGui::SameLine();
    if(ImGui::Button(L.openB,{112,0}) && app.openFileDialog) {
        auto picked=app.openFileDialog(L"Touhou 6 Replay (*.rpy)\0*.rpy\0All files\0*.*\0",L"Open replay B");
        if(!picked.empty() && app.loadReplayB(picked)) app.selectedReplayB=-1;
    }
    if(app.replayB) {
        if(ImGui::Button(L.clearB,{112,0})) { app.replayB.reset(); app.selectedReplayB=-1; app.player.ghostTapes={}; app.player.b={}; }
        ImGui::SameLine();
    }
    if(ImGui::Button(L.refresh,{app.replayB ? 112.f:-1.f,0})) app.refreshLists();
    ImGui::Separator();
    ImGui::TextDisabled("%s (%zu)  [A=LMB / B=RMB]",L.files,app.replayFiles.size());
    if(ImGui::Button("Replay Edit  >",{-1,0}) && app.replayA) {
        if(app.selectedStageIdx>=0 && app.selectedStageIdx<int(app.player.doc.tracks.size()) && app.player.idx!=app.selectedStageIdx) app.player.select(app.selectedStageIdx,*app.replayA,app.other());
        app.tab=3;
    }
    ImGui::BeginChild("rpy_list",{0,0},true);
    if(app.replayFiles.empty()) ImGui::TextWrapped("%s",L.noFiles);
    for(size_t i=0;i<app.replayFiles.size();++i) {
        auto name=pathUtf8(app.replayFiles[i].filename());
        std::string badge=app.selectedReplayA==int(i) ? "[A] ":(app.selectedReplayB==int(i) ? "[B] ":"");
        if(ImGui::Selectable((badge+name).c_str(),app.selectedReplayA==int(i) || app.selectedReplayB==int(i))) {
            if(app.loadReplayA(app.replayFiles[i])) app.selectedReplayA=int(i);
        }
        if(ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
            if(app.loadReplayB(app.replayFiles[i])) app.selectedReplayB=int(i);
        }
    }
    ImGui::EndChild();
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild("rpy_main",{0,0},true);
    if(!app.replayError.empty()) ImGui::TextColored({1,.55f,.5f,1},"%s",app.replayError.c_str());
    if(!app.replayA) {
        ImGui::TextDisabled("%s",L.noReplay);
        ImGui::EndChild();
        return;
    }
    const auto& A=*app.replayA;
    ImGui::TextColored({.76f,.59f,1,1},"%s",A.fileName.c_str());
    ImGui::SameLine();
    ImGui::Text("|  %s  |  %s  |  %s  |  ver 0x%x  |  CRC %s",
                replay::shotName(A.shot),
                replay::difficultyName(A.difficulty(),A.isSpellPractice(),A.spellId()),
                A.date.c_str(),A.version,A.checksumValid ? "OK":"FAIL");
    ImGui::Text("Score: %s   |   Slow: %.2f%%   |   Miss: %d   |   TimeStop: %d   |   X: %d (Dlg: %d)   |   Focus: %.1f%%   |   Rev/m: %.1f",
                replay::formatNumber(A.totalScore).c_str(),A.slowRate,A.totalDeaths(),A.totalTimeStops(),
                A.totalBombPresses(),A.totalDialoguePulses(),A.overallFocusRatio()*100.f,A.overallReversalsPerMin());
    ImGui::Separator();

    ImGui::Text("APM %.1f  |  Shift %.2f s  |  Miss / stop = szacunek z przerw",A.apm(),A.totalFrames()*A.overallFocusRatio()/60.f);
    const float halfW=(ImGui::GetContentRegionAvail().x-10.f)*0.5f;
    ImGui::BeginGroup();
    ImGui::TextColored({.51f,.87f,.77f,1},"%s",L.resourcesChart);
    drawResourcesChart(A,app.replayB ? &*app.replayB:nullptr,halfW,168.f);
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::TextColored({.51f,.87f,.77f,1},"%s",L.eventTimeline);
    app.selectedStageIdx=std::clamp(app.selectedStageIdx,0,std::max(0,int(A.stages.size())-1));
    if(!A.stages.empty()) drawEventTimeline(A.stages[size_t(app.selectedStageIdx)],app.language,halfW,168.f);
    ImGui::EndGroup();

    if(A.stages.size()>1) {
        for(size_t i=0;i<A.stages.size();++i) {
            if(i) ImGui::SameLine();
            char btn[12]{};
            std::snprintf(btn,sizeof(btn),A.stages[i].stageNumber==7 ? "Extra":"Stage %d",A.stages[i].stageNumber);
            const bool stageSel=(app.selectedStageIdx==int(i));
            if(stageSel) ImGui::PushStyleColor(ImGuiCol_Button,ImGui::GetStyle().Colors[ImGuiCol_Header]);
            if(ImGui::Button(btn)) app.selectedStageIdx=int(i);
            if(stageSel) ImGui::PopStyleColor();
        }
    }
    ImGui::Separator();
    ImGui::TextColored({.76f,.59f,1,1},"%s",L.stageBreakdown);
    if(ImGui::BeginTable("rpy_stages",13,ImGuiTableFlags_Borders|ImGuiTableFlags_RowBg|ImGuiTableFlags_ScrollX)) {
        const char* cols[]={"Stage","Score","Power","Lives","Bombs","Miss","Stop","X","Dlg","Focus %","Rev/m","APM","Shift s"};
        for(auto* col:cols) ImGui::TableSetupColumn(col);
        ImGui::TableHeadersRow();
        for(size_t i=0;i<A.stages.size();++i) {
            const auto& s=A.stages[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(replay::stageName(s.stageNumber));
            ImGui::TableNextColumn(); ImGui::TextUnformatted(replay::formatNumber(s.endScore).c_str());
            ImGui::TableNextColumn(); ImGui::Text("%d",s.startPower);
            ImGui::TableNextColumn(); ImGui::Text("%d",s.startLives);
            ImGui::TableNextColumn(); ImGui::Text("%d",s.startBombs);
            ImGui::TableNextColumn();
            if(s.deathCount>0) ImGui::TextColored({1,.55f,.5f,1},"%d",s.deathCount);
            else ImGui::TextColored({.51f,.87f,.77f,1},"0");
            ImGui::TableNextColumn(); ImGui::Text("%d",s.timeStopCount);
            ImGui::TableNextColumn(); ImGui::Text("%d",s.bombPresses);
            ImGui::TableNextColumn(); ImGui::Text("%d",s.dialoguePulses);
            ImGui::TableNextColumn(); ImGui::Text("%.1f%%",s.focusRatio*100.f);
            ImGui::TableNextColumn(); ImGui::Text("%.1f",s.reversalsPerMinute);
            ImGui::TableNextColumn(); ImGui::Text("%.1f",s.apm());
            ImGui::TableNextColumn(); ImGui::Text("%.2f",s.focusFrames/60.f);
        }
        ImGui::EndTable();
    }
    if(app.replayB) {
        const auto& B=*app.replayB;
        auto cmp=replay::compare(A,B);
        ImGui::Separator();
        ImGui::TextColored({.76f,.59f,1,1},"%s  (%s -> %s)",L.compareTitle,A.fileName.c_str(),B.fileName.c_str());
        if(ImGui::BeginTable("rpy_cmp",4,ImGuiTableFlags_Borders|ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Metric");
            ImGui::TableSetupColumn("A");
            ImGui::TableSetupColumn("B");
            ImGui::TableSetupColumn("Delta (B-A)");
            ImGui::TableHeadersRow();
            auto cmpRow=[&](const char* k,const std::string& va,const std::string& vb,const std::string& vd,int goodDir) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(k);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(va.c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(vb.c_str());
                ImGui::TableNextColumn();
                if(goodDir>0) ImGui::TextColored({.51f,.87f,.77f,1},"%s",vd.c_str());
                else if(goodDir<0) ImGui::TextColored({1,.55f,.5f,1},"%s",vd.c_str());
                else ImGui::TextUnformatted(vd.c_str());
            };
            cmpRow("Score",replay::formatNumber(A.totalScore),replay::formatNumber(B.totalScore),
                   (cmp.scoreDelta>=0 ? "+":"")+replay::formatNumber(cmp.scoreDelta),
                   cmp.scoreDelta>0 ? 1:(cmp.scoreDelta<0 ? -1:0));
            cmpRow("Miss",std::to_string(A.totalDeaths()),std::to_string(B.totalDeaths()),
                   (cmp.deathDelta>=0 ? "+":"")+std::to_string(cmp.deathDelta),
                   cmp.deathDelta<0 ? 1:(cmp.deathDelta>0 ? -1:0));
            cmpRow("Bomb X",std::to_string(A.totalBombPresses()),std::to_string(B.totalBombPresses()),
                   (cmp.bombDelta>=0 ? "+":"")+std::to_string(cmp.bombDelta),
                   cmp.bombDelta<0 ? 1:(cmp.bombDelta>0 ? -1:0));
            char sa[24]{}, sb[24]{}, sd[24]{};
            std::snprintf(sa,sizeof(sa),"%.2f%%",A.slowRate);
            std::snprintf(sb,sizeof(sb),"%.2f%%",B.slowRate);
            std::snprintf(sd,sizeof(sd),"%+.2f%%",cmp.slowDelta);
            cmpRow("Slow %",sa,sb,sd,cmp.slowDelta<0 ? 1:(cmp.slowDelta>0 ? -1:0));
            char fa[24]{}, fb[24]{}, fd[24]{};
            std::snprintf(fa,sizeof(fa),"%.1f%%",A.overallFocusRatio()*100.f);
            std::snprintf(fb,sizeof(fb),"%.1f%%",B.overallFocusRatio()*100.f);
            std::snprintf(fd,sizeof(fd),"%+.1f pp",cmp.focusDeltaPct);
            cmpRow("Focus %",fa,fb,fd,0);
            char ra[24]{}, rb[24]{}, rd[24]{};
            std::snprintf(ra,sizeof(ra),"%.1f",A.overallReversalsPerMin());
            std::snprintf(rb,sizeof(rb),"%.1f",B.overallReversalsPerMin());
            std::snprintf(rd,sizeof(rd),"%+.1f",cmp.reversalsDelta);
            cmpRow("Rev/min",ra,rb,rd,0);
            ImGui::EndTable();
        }
    }
    ImGui::EndChild();
}

} // namespace studio
#include "studio_lab.hpp"
namespace studio {
inline void drawBuildTab(AppState& app,const Labels& L) {
    ImGui::BeginChild("bg_main",{0,0},true);
    drawLog(app);
    if(ImGui::Button(L.detectAuto)) {
        app.exePath=build_guard::detectSteamGamePath();
        if(!app.exePath.empty()) app.runBuildCheck();
    }
    ImGui::SameLine();
    if(ImGui::Button(L.pickExe) && app.openFileDialog) {
        auto picked=app.openFileDialog(L"Executable (*.exe)\0th06nc.exe;*.exe\0All files\0*.*\0",L"Select th06nc.exe");
        if(!picked.empty()) { app.exePath=picked; app.runBuildCheck(); }
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(app.exePath.empty());
    if(ImGui::Button(L.runChecks)) app.runBuildCheck();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!app.buildReport.has_value());
    if(ImGui::Button(L.exportReport) && app.saveFileDialog && app.buildReport) {
        auto dest=app.saveFileDialog(L"th06nc-build-report.txt",L"Export build guard report");
        if(!dest.empty()) {
            std::ofstream out(dest,std::ios::trunc);
            if(out) { out<<build_guard::formatReport(*app.buildReport); app.buildMessage=L.saveOk; app.buildMessageOk=true; }
            else { app.buildMessage=L.saveErr; app.buildMessageOk=false; }
        }
    }
    ImGui::EndDisabled();
    if(!app.buildMessage.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(app.buildMessageOk ? ImVec4{.51f,.87f,.77f,1}:ImVec4{1,.55f,.5f,1},"%s",app.buildMessage.c_str());
    }
    ImGui::TextDisabled("%s",app.exePath.empty() ? L.noBuild:pathUtf8(app.exePath).c_str());
    ImGui::Separator();

    if(!app.buildReport) {
        ImGui::TextDisabled("%s",L.noBuild);
        ImGui::EndChild();
        return;
    }
    const auto& r=*app.buildReport;
    ImVec4 statusCol=r.status==build_guard::BuildStatus::VerifiedExact ? ImVec4{.51f,.87f,.77f,1}:
                     r.status==build_guard::BuildStatus::CompatibleNewBuild ? ImVec4{.36f,.92f,.84f,1}:
                     r.status==build_guard::BuildStatus::Degraded ? ImVec4{1,.80f,.38f,1}:ImVec4{1,.45f,.45f,1};
    ImGui::TextColored(statusCol,"[%s]",build_guard::statusLabel(r.status,app.language));
    if(!r.knownLabel.empty()) { ImGui::SameLine(); ImGui::TextUnformatted(r.knownLabel.c_str()); }
    if(!r.error.empty()) ImGui::TextColored({1,.5f,.5f,1},"%s",r.error.c_str());
    for(const auto& w:r.warnings) ImGui::TextColored({1,.82f,.42f,1},"! %s",w.c_str());

    ImGui::Spacing();
    ImGui::Text("SHA-256: %s",r.sha256.empty() ? "--":r.sha256.c_str());
    if(r.steam.found)
        ImGui::Text("Steam: appid=%s  buildid=%s  installdir=%s  updated=%s",
                    r.steam.appid.c_str(),r.steam.buildid.c_str(),r.steam.installdir.c_str(),r.steam.lastUpdated.c_str());
    ImGui::Text("PE: timestamp=0x%x  imageSize=0x%zx  .text=0x%llx (0x%zx B)  simScoped=%d  Relocation=%s (%d addr)",
                r.peTimestamp,r.imageSize,static_cast<unsigned long long>(r.textRva),r.textSize,
                int(r.simScoped),r.relocationOk ? "PASS":"FAIL",r.relocatedAddresses);
    ImGui::Spacing();
    ImGui::TextColored({.76f,.59f,1,1},"%s:",L.capabilitiesTitle);
    auto cap=[&](const char* name,bool ok) {
        ImGui::SameLine();
        ImGui::TextColored(ok ? ImVec4{.51f,.87f,.77f,1}:ImVec4{1,.72f,.4f,1},"[%s %s]",ok ? "OK":"--",name);
    };
    cap("difficulty",r.hasOptionalDifficulty);
    cap("bulletPhysics",r.bulletPhysics);
    cap("enemyInteractive",r.enemyInteractive);
    cap("enemyDrop",r.enemyDrop);

    ImGui::Separator();
    ImGui::TextColored({.76f,.59f,1,1},"%s (%zu)",L.signaturesTitle,r.checks.size());
    if(ImGui::BeginTable("bg_checks",6,ImGuiTableFlags_Borders|ImGuiTableFlags_RowBg|ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("Signature",ImGuiTableColumnFlags_WidthStretch,2.0f);
        ImGui::TableSetupColumn("Type",ImGuiTableColumnFlags_WidthFixed,48.f);
        ImGui::TableSetupColumn("Status",ImGuiTableColumnFlags_WidthFixed,56.f);
        ImGui::TableSetupColumn("Hits",ImGuiTableColumnFlags_WidthFixed,44.f);
        ImGui::TableSetupColumn("RVA",ImGuiTableColumnFlags_WidthFixed,92.f);
        ImGui::TableSetupColumn("Note",ImGuiTableColumnFlags_WidthStretch,1.5f);
        ImGui::TableHeadersRow();
        for(const auto& c:r.checks) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(c.name.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(c.required ? "REQ":"OPT");
            ImGui::TableNextColumn();
            if(c.ok) ImGui::TextColored({.51f,.87f,.77f,1},"OK");
            else ImGui::TextColored(c.required ? ImVec4{1,.45f,.45f,1}:ImVec4{1,.80f,.38f,1},"FAIL");
            ImGui::TableNextColumn(); ImGui::Text("%zu",c.matches);
            ImGui::TableNextColumn();
            if(c.rva) ImGui::Text("0x%llx",static_cast<unsigned long long>(c.rva));
            else ImGui::TextDisabled("--");
            ImGui::TableNextColumn(); ImGui::TextUnformatted(c.note.c_str());
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
}

inline void drawStudioWindow(AppState& app,const ImVec2& displaySize,float dt) {
    ImGui::SetNextWindowPos({0,0},ImGuiCond_Always);
    ImGui::SetNextWindowSize(displaySize,ImGuiCond_Always);
    constexpr ImGuiWindowFlags flags=ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|
                                       ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoCollapse|
                                       ImGuiWindowFlags_NoBringToFrontOnFocus;
    if(!ImGui::Begin("Scarlet Studio",nullptr,flags)) { ImGui::End(); return; }
    const auto& L=labels(app.language);
    auto& t=app.tools;
    while(!app.drops.empty() && !app.player.take) {
        auto file=app.drops.front();app.drops.pop_front();
        auto ext=file.extension().wstring();std::transform(ext.begin(),ext.end(),ext.begin(),::towlower);
        if(ext==L".rpy") {app.tab=3;app.selectedReplayA=-1;app.loadReplayA(file);}
        else if(ext==L".txt"){app.loadBlackbox(file);app.tab=0;}
        else if(ext==L".srec") {
            app.tab=3;
            if(app.replayA) attempt(app.player.message,[&]{
                std::ifstream in(file,std::ios::binary);int stage=0;in.seekg(4);in.read(reinterpret_cast<char*>(&stage),4);
                auto& p=app.player;
                for(int i=0;i<int(p.doc.tracks.size());++i) if(p.doc.tracks[i].number==stage) {
                    p.select(i,*app.replayA,app.other());app.selectedStageIdx=i;p.panel=2;attach(app,file,false);return;
                }
                throw std::runtime_error("Brak pasującej planszy A.");
            });else app.replayError="Najpierw otwórz powtórkę A.";
        }
    }
    if(!app.clip.busy) {
        auto [stage,part]=app.live.nextDeath();
        if(stage) attempt(app.liveMessage,[&]{
            deck::Route a;a.tape.attach(part.recording());a.tape.offset=-part.first();
            edit::Keys keys(part.last()-part.first()+1);a.rebuild(keys,0);
            app.clip.start({a,{},t.options(app.player),keys,0,int(keys.size())-1,stage,false,app.destination()/L"Clips",true});
            app.liveMessage="Automatyczny klip w ReplayEdit / Clips. Stan eksportu w zakładce Klip.";
        });
    }
    if(!app.stateDir.empty() && !app.replayDir.empty() && ImGui::GetTime()>=app.archive.next) {
        app.archive.next=ImGui::GetTime()+8;
        int previous=app.archive.copies;
        attempt(app.archive.error,[&]{
            app.archive.scan(app.replayDir,app.destination()/L"Archive");
            if(app.tab==6 && app.archive.copies!=previous) app.loadLibrary();
        });
    }
    if(app.replayA && ImGui::GetTime()>=t.next) {
        t.next=ImGui::GetTime()+4;
        attempt(app.player.message,[&]{t.autosave(app.player,*app.replayA);});
    }
    if(app.tab==3 && app.replayA && !app.player.take && ImGui::IsKeyPressed(ImGuiKey_F11,false)) cycleScreen(app,!t.full);
    if(t.cinema && (app.tab!=3 || !app.replayA || ImGui::IsKeyPressed(ImGuiKey_Escape,false))) cycleScreen(app,false);
    if(t.cinema) {drawEdit(app,L,dt);ImGui::End();return;}
    ImGui::TextColored({.76f,.59f,1,1},"Scarlet Studio");
    ImGui::SameLine(); ImGui::TextDisabled("v%s",app::version);
    ImGui::SameLine(0,22);
    for(int i=0;i<int(L.tabs.size());++i) {
        if(i) ImGui::SameLine(0,6);
        bool sel=(app.tab==i);
        if(sel) ImGui::PushStyleColor(ImGuiCol_Button,ImGui::GetStyle().Colors[ImGuiCol_Header]);
        if(ImGui::Button(L.tabs[size_t(i)],{0,26}) && !sel) {
            if(app.replayA) app.player.endTake(*app.replayA,app.other());
            app.player.stroke.reset();app.playing=false;app.tab=i;
        }
        if(sel) ImGui::PopStyleColor();
    }
    ImGui::SameLine();
    if(option("Biblioteka",app.tab==6)) {
        if(app.replayA) app.player.endTake(*app.replayA,app.other());
        app.loadLibrary();app.tab=6;
    }
    float langRight=displaySize.x-154.f;
    if(langRight>ImGui::GetCursorPosX()) ImGui::SameLine(langRight);
    else ImGui::SameLine();
    constexpr const char* langBtns[]={"EN","PL","RU"};
    for(int i=0;i<3;++i) {
        if(i) ImGui::SameLine(0,4);
        bool sel=(app.language==i);
        if(sel) ImGui::PushStyleColor(ImGuiCol_Button,ImGui::GetStyle().Colors[ImGuiCol_Header]);
        if(ImGui::Button(langBtns[i],{38,26})) app.language=i;
        if(sel) ImGui::PopStyleColor();
    }
    ImGui::Separator();
    if(app.tab==3 && app.replayA && app.selectedStageIdx!=app.player.idx && !app.player.take &&
       app.selectedStageIdx>=0 && app.selectedStageIdx<int(app.player.doc.tracks.size()))
        app.player.select(app.selectedStageIdx,*app.replayA,app.other());
    if(app.tab!=5 || app.trainTab!=3) app.editor.running=false;
    if(app.tab==0) drawBlackboxTab(app,L,dt);
    else if(app.tab==1) drawReplayTab(app,L);
    else if(app.tab==2) drawBuildTab(app,L);
    else if(app.tab==3) {drawEdit(app,L,dt);app.selectedStageIdx=app.player.idx;}
    else if(app.tab==4) drawLive(app,dt);
    else if(app.tab==6) library(app);
    else drawTraining(app);
    ImGui::End();
}
} // namespace studio
