// Headless Dear ImGui smoke & layout verification for Scarlet Studio (all 6 tabs, 3 languages, 2 resolutions).
#include "studio_ui.hpp"
#include "imgui_internal.h"
#ifdef DOCSHOTS
#include "docshot.hpp"
#endif
#include "replay_tests.hpp"
#include <iostream>

int main() {
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();
    io.IniFilename=nullptr;
    io.DeltaTime=1.f/60.f;
    io.BackendFlags|=ImGuiBackendFlags_RendererHasVtxOffset;
    wchar_t winDir[MAX_PATH]{};
    GetWindowsDirectoryW(winDir,MAX_PATH);
    auto fontPath=(std::filesystem::path(winDir)/"Fonts"/"segoeui.ttf").string();
    static const ImWchar ranges[]={0x20,0x024f,0x0400,0x052f,0x2190,0x2193,0};
    auto* font=io.Fonts->AddFontFromFileTTF(fontPath.c_str(),16.f,nullptr,ranges);
    if(!font) { std::cerr<<"Missing segoeui.ttf\n"; return 1; }
    unsigned char* px=nullptr; int w=0, h=0;
    io.Fonts->GetTexDataAsRGBA32(&px,&w,&h);
    studio::applyTheme();

    studio::AppState app;
    // Populate synthetic blackbox recording + recompute route
    blackbox::Recorder rec;
    const std::vector<Enemy> boss{{{192,80},{},{48,48},2000,true,true,true}};
    const std::vector<Bullet> shots{{{192,320},{0,3},4,10,1,0x0080u},{{150,290},{0,2},4,5,1,0}};
    Laser blade; blade.origin={192,50}; blade.angle=1.57f; blade.end=blade.maxLength=380; blade.width=24; blade.phase=1; blade.duration=600;
    for(uint32_t f=10;f<20;++f) {
        rec.record(f,2,122,4,128,3,0,false,{192,360},5.f,2.f,1.25f,true,{1,0},false,18,1.2f,2100,
                   "ST_ECLDATA7_SUB36_0","Laevateinn",4,"Extra",Vec{230,360},boss,shots,{blade});
    }
    auto hit=rec.classify({192,360},1.25f,boss,shots,{blade},20,"Laevateinn",4);
    auto tmpDir=std::filesystem::temp_directory_path()/("scarlet-studio-test-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    std::error_code ec; if(!std::filesystem::create_directory(tmpDir,ec)) return 1;
    app.stateDir=app.blackboxDir=tmpDir;
    auto bbFile=rec.flush(tmpDir,"Scarlet Assist 2.8.0 fast=5.0 slow=2.0",hit,5);
    app.loadBlackbox(bbFile);
    blackbox_player::recomputeAll(app.recording,true,true,true,false);

    // Load two synthetic replays for comparison charts + tables (plus real replay if installed).
    auto realRpyDir=std::filesystem::path(L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\th06nc\\replay");
    if(std::filesystem::is_regular_file(realRpyDir/L"th6_07.rpy")) app.loadReplayA(realRpyDir/L"th6_07.rpy");
    else app.loadReplayA(edit::writeUnique(tmpDir,L"a",L".rpy",replay_test_util::makeSynthetic(0x0200u,0,2,3,220732690u,0.01f,0xa3u,5,128,8,4,
                                        {{0,replay::kShot|replay::kFocus,0},{100,0,0},{161,replay::kShot,0},{400,0,0},{520,replay::kShot,0}})));
    if(std::filesystem::is_regular_file(realRpyDir/L"th6_08.rpy")) app.loadReplayB(realRpyDir/L"th6_08.rpy");
    else app.loadReplayB(edit::writeUnique(tmpDir,L"b",L".rpy",replay_test_util::makeSynthetic(0x0200u,0,2,4,273965680u,0.03f,0x39u,7,0,2,3,
                                        {{0,replay::kShot,0},{100,0,0},{161,replay::kShot,0},{300,replay::kShot|replay::kBomb,0},{320,replay::kShot,0}})));

    // Inspect real th06nc.exe if installed, else legacy profile.
    auto realExe=std::filesystem::path(L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\th06nc\\th06nc.exe");
    if(std::filesystem::is_regular_file(realExe)) { app.exePath=realExe; app.runBuildCheck(); }
    else app.buildReport=build_guard::inspectCode(ExecutableCode{},offsets::sha256,{});

    bool ok=true;
    int checks=0;
    for(int lang=0;lang<3;++lang) {
        for(auto sz:{ImVec2(1280,720),ImVec2(1920,1080)}) {
            io.DisplaySize=sz;
            app.language=lang;
            for(int tab=0;tab<7;++tab) {
                app.tab=tab;
                int vtx=0;
                for(int f=0;f<3;++f) {
                    ImGui::NewFrame();
                    studio::drawStudioWindow(app,sz,1.f/60.f);
                    ImGui::Render();
                    vtx=ImGui::GetDrawData()->TotalVtxCount;
                }
                auto* win=ImGui::FindWindowByName("Scarlet Studio");
                bool good=win && win->ScrollMax.x<=1 && win->ScrollMax.y<=1 && vtx>200;
                if(!good) std::cerr<<"FAIL studio lang="<<lang<<" size="<<sz.x<<"x"<<sz.y<<" tab="<<tab<<" vtx="<<vtx<<"\n";
                ok=ok && good;
                ++checks;
            }
        }
    }
    // Simulate actual mouse clicks on tabs, language buttons and stage selector buttons
    // (catches PushStyleColor / PopStyleColor mismatches on state changes!).
    io.DisplaySize={1280,720};
    app.language=1; app.tab=0; app.selectedStageIdx=0;
    auto tick=[&] { ImGui::NewFrame(); studio::drawStudioWindow(app,{1280,720},1.f/60.f); ImGui::Render(); };
    auto clickLabel=[&](float x,float y) {
        io.AddMousePosEvent(x,y); tick();
        io.AddMouseButtonEvent(0,true); tick();
        io.AddMouseButtonEvent(0,false); tick(); tick();
    };
    for(int f=0;f<3;++f) tick();
    const auto& Lpl=studio::labels(1);
    float tx=10+ImGui::CalcTextSize("Scarlet Studio").x+8+ImGui::CalcTextSize(("v"+std::string(app::version)).c_str()).x+22;
    float w0=ImGui::CalcTextSize(Lpl.tabs[0]).x+16;
    float w1=ImGui::CalcTextSize(Lpl.tabs[1]).x+16;
    float w2=ImGui::CalcTextSize(Lpl.tabs[2]).x+16;
    clickLabel(tx+w0+6+w1*.5f,21);
    if(app.tab!=1) std::cerr<<"Click tab 1 missed (tab="<<app.tab<<")\n";
    ok=ok && app.tab==1;
    // Click Stage 2 in Replay Analyzer (reproduces the exact 2.8.0 PopStyleColor crash!).
    if(app.replayA && app.replayA->stages.size()>=3) {
        float sw1=ImGui::CalcTextSize("Stage 1").x+16;
        float sw2=ImGui::CalcTextSize("Stage 2").x+16;
        float sx=278.f+sw1+8.f+sw2*.5f;
        for(float sy=260.f;sy<=340.f && app.selectedStageIdx==0;sy+=6.f) clickLabel(sx,sy);
        if(app.selectedStageIdx!=1) std::cerr<<"Click Stage 2 missed (stageIdx="<<app.selectedStageIdx<<")\n";
        ok=ok && app.selectedStageIdx==1;
    }
    clickLabel(tx+w0+6+w1+6+w2*.5f,21);
    if(app.tab!=2) std::cerr<<"Click tab 2 missed (tab="<<app.tab<<")\n";
    ok=ok && app.tab==2;
    clickLabel(1280-154+19,21); // EN
    ok=ok && app.language==0;
    clickLabel(1280-154+61,21); // PL
    ok=ok && app.language==1;
    clickLabel(1280-154+103,21); // RU
    ok=ok && app.language==2;

    auto check=[&](bool result,const char* test){
        if(!result) std::cerr<<"FAIL "<<test<<"\n";
        ok=ok && result;
    };
    check(font->FindGlyphNoFallback(0x2191) && font->FindGlyphNoFallback(0x2192),"pad arrows");
    app.language=1;
    auto& p=app.player;
    auto synth=edit::writeUnique(tmpDir,L"editor",L".rpy",replay_test_util::makeSynthetic(
        0x0200u,0,2,3,200,0.01f,0xa3u,5,128,8,4,{{0,0,0},{100,replay::kShot,0},{200,0,0},{300,1,0}}));
    app.loadReplayA(synth);app.loadReplayB(synth);
    clickLabel(tx+w0+w1+w2+18+32,21);
    check(app.tab==3,"Replay Edit button");
    app.tab=3;tick();tick();
    check(app.pianoCell>2 && app.pianoOrigin.y>100 && app.pianoOrigin.y+150<720,"piano visible");
    auto dragPad=[&](float start,float end,int row,int button=0) {
        auto mouse=[&](float f){io.AddMousePosEvent(app.pianoOrigin.x+f*app.pianoCell,app.pianoOrigin.y+22*row+11);tick();};
        mouse(start);io.AddMouseButtonEvent(button,true);tick();
        mouse(end);io.AddMouseButtonEvent(button,false);tick();tick();
    };
    auto key=[&](ImGuiKey code) {
        io.AddKeyEvent(code,true);tick();io.AddKeyEvent(code,false);tick();
    };
    auto keyAt=[&](int i){return (p.track().keys.at(i)&replay::kLeft)!=0;};
    dragPad(8.5f,18.5f,2);
    check(!keyAt(7) && keyAt(8) && keyAt(18) && !keyAt(19),"draw segment");
    dragPad(18.9f,16.5f,2);
    check(keyAt(16) && !keyAt(17),"shorten");
    dragPad(12.5f,32.5f,2);
    check(!keyAt(12) && keyAt(32),"move");
    dragPad(32.5f,32.5f,2,1);
    check(!keyAt(32),"delete");
    io.AddKeyEvent(ImGuiMod_Ctrl,true);tick();key(ImGuiKey_Z);io.AddKeyEvent(ImGuiMod_Ctrl,false);tick();
    check(keyAt(32),"Ctrl+Z");
    key(ImGuiKey_Space);check(p.playing,"play");key(ImGuiKey_Space);check(!p.playing,"pause");
    int before=p.f;key(ImGuiKey_RightArrow);check(p.f==before+1,"step");
    app.confirmDiscard=[] {return false;};
    app.loadReplayA(synth);check(keyAt(32),"protect changes");
    studio::attach(app,bbFile,false);studio::attach(app,bbFile,true);
    p.heat=p.bot=true;
    for(int panel=0;panel<6;++panel) {
        p.panel=panel;tick();tick();check(ImGui::GetDrawData()->TotalVtxCount>500,"editor panel");
    }
    check(p.predicted==p.f && p.b.measured(p.f) && p.a.measured(p.f),"bot / recorded B");
    p.panel=3;p.beginTake(1);
    io.AddKeyEvent(ImGuiKey_RightArrow,true);tick();tick();io.AddKeyEvent(ImGuiKey_RightArrow,false);tick();
    key(ImGuiKey_Space);check(!p.take && !p.playing && (p.track().keys[10]&replay::kRight),"manual take and stop");
    app.tab=5;app.training.start(1,10);app.training.wait();tick();tick();
    check(app.training.done==16,"lab table");
    app.trainTab=1;tick();tick();check(ImGui::GetDrawData()->TotalVtxCount>200,"route tuner tab");
    app.trainTab=2;tick();tick();check(ImGui::GetDrawData()->TotalVtxCount>200,"tas optimizer tab");
    app.tools.updateDrift(p.a.tape,p);
    int scans=app.tools.driftScans;
    app.tools.updateDrift(p.a.tape,p);app.tools.updateDrift(p.a.tape,p);
    check(app.tools.driftScans==scans,"no duplicate drift scans");
    ++p.a.tape.offset;app.tools.updateDrift(p.a.tape,p);
    check(app.tools.driftScans==scans+1,"refresh on offset change");--p.a.tape.offset;
    app.tasInput=p.a.tape.rec;app.tasSerial=p.doc.serial;app.tasOffset=p.a.tape.offset;
    auto& frames=p.a.tape.rec->frames;int from=int(frames.front().frame)+app.tasOffset;
    app.tasJob.start(frames,frames[0].player,edit::Keys(frames.size()),p.idx,from,{tas::Goal::Safety,10,2});
    app.tasJob.wait();auto result=app.tasJob.snapshot();
    check(result && app.matches(*result),"preview TAS result and source tracking");
    tick();tick();++app.tasOffset;check(!app.matches(*result),"reject stale ghost");--app.tasOffset;
    for(int mode=0;mode<3;++mode) {
        app.tools.style.forecast=mode==0?10:mode==1?30:60;
        app.trainTab=3;app.editor.cursor=135;tick();tick();
        check(ImGui::GetDrawData()->TotalVtxCount>500,"training arena and forecast");
        app.editor.start(false);tick();tick();check(app.editor.cursor>=1,"arena tick");
        app.trainTab=4;tick();tick();check(!app.editor.running,"pause on leaving arena");
    }
    app.comparison.start(p.a.tape.rec);app.comparison.worker.join();tick();tick();
    check(app.comparison.result.pairs>=1 && ImGui::GetDrawData()->TotalVtxCount>200,"engine comparison");
    app.trainTab=5;tick();tick();app.hasMeter=true;app.meter.sample(15,1,true,false);tick();
    check(ImGui::GetDrawData()->TotalVtxCount>200,"background session statistics");
#ifdef DOCSHOTS
    {
        io.AddMousePosEvent(-1,-1);app.trainTab=3;app.editor.cursor=165;tick();tick();docshot("build/analyzer/training.ppm");
        auto recDemo=std::make_shared<capture::Recording>();
        for(int i=0;i<300;++i) {
            auto frame=app.editor.pattern.at(i);frame.frame=i;
            frame.player={192+50*std::sin(i*.042f),365};
            recDemo->frames.push_back(frame);
        }
        p.tapes[p.track().number].attach(recDemo);p.rebuild(*app.replayA,app.other());p.seek(148);
        app.trainTab=6;tick();tick();docshot("build/analyzer/studio.ppm");
        app.tab=3;p.panel=0;p.heat=false;tick();tick();docshot("build/analyzer/editor.ppm");
        app.tab=5;app.trainTab=8;
        app.lab.atlas.files=5;
        for(int i=0;i<5;i++) app.lab.atlas.deaths.push_back({160.f+float(i*i)*6,355.f+float(i*11)});
        app.lab.atlas.cards[{5,12}]={169,1,19};app.lab.atlas.cards[{5,13}]={211,0,6};
        tick();tick();docshot("build/analyzer/analyzer.ppm");
    }
#endif
    app.trainTab=8;tick();tick();check(app.lab.tree.size()==17,"decision tree");
    app.trainTab=6;tick();tick();check(app.escapes.size()==5,"five routes");
    for(int i=0;i<4;i++) app.four.set(i,*app.replayA);
    app.trainTab=7;tick();tick();check(app.four.paths[3].xy.size()>1,"four replay positions");
    auto otherStage=*app.replayA;otherStage.stages.front().stageNumber=4;
    app.four.set(3,std::move(otherStage));tick();
    check(app.four.index[3]==-1 && !app.four.message.empty(),"warn on incompatible stages");
    app.trainTab=0;
    app.tab=4;tick();
    capture::Recent history;
    for(unsigned i=50;i<250;++i) {
        State s;s.scene=2;s.fast=4;s.slow=2;s.radius=1.5f;s.simulationFrame=i;
        s.player={128,360};s.enemies=boss;s.bullets=shots;s.lasers={blade};
        history.push(std::move(s),1);
    }
    app.live.number=5;
    app.review.freeze(std::move(history));app.review.seek(120);
    tick();tick();key(ImGuiKey_LeftArrow);
    check(app.review.current()->number()==119,"rewind one live frame");
    key(ImGuiKey_Space);check(app.review.playing,"play live buffer");
    key(ImGuiKey_Space);check(!app.review.playing,"pause live buffer");
    app.liveOffset=4;int pos=app.review.current()->number()+4;
    studio::useReview(app);tick();tick();
    check(app.tab==3 && p.panel==3 && p.f==pos && p.a.tape.get(p.f) && p.lo==54 && p.hi==253,"live to editor");
    check(p.doc.unsaved && keyAt(32) && !p.a.measured(p.f),"live buffer preserves modified inputs and SIM label");
    p.restore(*app.replayA,app.other(),nullptr);
    p.seek(pos);tick();check(p.a.measured(pos) && p.a.xy[pos].x==128,"unmodified live route uses REC");
    auto& t=app.tools;
    p.loop=true;p.lo=60;p.hi=65;p.seek(65);p.playing=true;p.tempo=2;tick();
    check(p.f==60,"loop bounds");p.playing=false;p.loop=false;
    t.marks.push_back({5,60,1,"test żółty"});t.saveNotes();
    t.open(*app.replayA,tmpDir);
    check(t.marks.size()==1 && t.marks[0].note=="test żółty","notes");
    t.split=true;t.zoom=3;t.shortcuts=1;t.preset(p,true);t.zoom=1;t.split=false;t.preset(p,false);
    check(t.split && t.zoom==3 && t.shortcuts==1,"preset");
    p.doc.apply(0,[](auto& k){k[65]=replay::kDown;});
    t.autosave(p,*app.replayA);
    p.restore(*app.replayA,app.other(),nullptr);t.recover(p,*app.replayA,app.other());
    check(p.doc.unsaved && p.track().keys[65]==replay::kDown,"recovery");
    t.load({synth},{bbFile});app.tab=6;tick();tick();check(t.items.size()==1,"library");
    app.confirmDiscard=[] {return true;};app.drops.push_back(synth);tick();
    check(app.tab==3 && !p.doc.unsaved,"drop A");
    key(ImGuiKey_F11);check(t.cinema && t.full,"full screen");key(ImGuiKey_Escape);check(!t.cinema && !t.full,"exit");
    capture::Track testTape;auto data=std::make_shared<capture::Recording>();
    Vec xy{182,242}; edit::Keys ks(400);
    for(int i=0;i<200;++i) {
        capture::Frame fr;fr.frame=i;fr.player=xy;fr.scene=2;fr.fast=4;fr.slow=2;
        data->frames.push_back(fr);
        ks[i+17]=((i*i+i*37+13)%71)<36?replay::kLeft:replay::kRight;
        if(i%5==1) ks[i+17]|=replay::kFocus;
        xy=deck::advance(xy,ks[i+17],i%5==1?2:4);
    }
    testTape.attach(data);auto sync=plus::align(testTape,ks);
    check(sync.valid && sync.offset==17,"auto sync");
    testTape.offset=17;check(plus::drift(testTape,ks)==-1,"no drift");
    for(int i=100;i<104;++i) ks[i]=0;
    check(plus::drift(testTape,ks)==100,"drift");
    std::filesystem::remove_all(tmpDir,ec);
    ImGui::DestroyContext();
    ok=ok && !app.recording.empty() && app.replayA.has_value() && app.replayB.has_value() && app.buildReport.has_value() && app.buildReport->usable();
    std::cout<<(ok ? "PASS":"FAIL")<<" Scarlet Studio UI test ("<<checks<<" layouts across 7 tabs, 3 langs, 2 resolutions)\n";
    return ok ? 0:1;
}
