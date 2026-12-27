// Headless panel test with the production font and glyph ranges.
#include "overlay.cpp"
#include "imgui_internal.h"
#ifdef DOCSHOTS
#include "docshot.hpp"
#endif
#include <iostream>
int assistMain(int,char**) { return 0; }
int main() {
    HWND target=CreateWindowW(L"STATIC",L"Target",0,0,0,0,0,HWND_MESSAGE,nullptr,nullptr,nullptr);
    HWND other=CreateWindowW(L"STATIC",L"Other",0,0,0,0,0,HWND_MESSAGE,nullptr,nullptr,nullptr);
    MSG test{};
    if(!target || !other || controls::postGameKey(nullptr,'Z',true,false)) return 1;
    for(int key:{90,88,VK_LSHIFT,VK_LEFT,VK_RIGHT,VK_UP,VK_DOWN}) for(bool pressed:{true,false}) {
        if(!controls::postGameKey(target,key,pressed,key>=VK_LEFT && key<=VK_DOWN) ||
           PeekMessageW(&test,other,WM_KEYFIRST,WM_KEYLAST,PM_REMOVE) ||
           !PeekMessageW(&test,target,WM_KEYFIRST,WM_KEYLAST,PM_REMOVE) ||
           test.message!=UINT(pressed?WM_KEYDOWN:WM_KEYUP) || test.wParam!=WPARAM(key==VK_LSHIFT?VK_SHIFT:key)) return 1;
    }
    DestroyWindow(target);DestroyWindow(other);
    // Verify virtual GetKeyboardState & DirectInput background hooks isolate unfocused input.
    {
        uint8_t vk[256]{}, dik[256]{};
        vk['A']=0x80; vk[VK_ESCAPE]=0x80; dik[0x1E]=0x80; dik[0x01]=0x80;
        controls::setVirtualKeys((1u<<0)|(1u<<4)|(1u<<5),(1u<<0)|(1u<<4)|(1u<<5)); // Left + Z + LShift
        controls::applyVirtualKeys(vk,true);
        controls::applyDirectInputKeys(dik,true);
        if(vk['A']!=0x80 || vk[VK_ESCAPE]!=0x80 || vk[VK_LEFT]!=0x80 || vk['Z']!=0x80 || vk[VK_LSHIFT]!=0x80 || vk[VK_SHIFT]!=0x80) return 1;
        if(dik[0x1E]!=0x80 || dik[0x01]!=0x80 || dik[0xCB]!=0x80 || dik[0x2C]!=0x80 || dik[0x2A]!=0x80) return 1;
        controls::applyVirtualKeys(vk,false);
        controls::applyDirectInputKeys(dik,false);
        if(vk['A']!=0 || vk[VK_ESCAPE]!=0 || vk[VK_LEFT]!=0x80 || vk['Z']!=0x80 || vk[VK_LSHIFT]!=0x80 || vk[VK_SHIFT]!=0x80) return 1;
        if(dik[0x1E]!=0 || dik[0x01]!=0 || dik[0xCB]!=0x80 || dik[0x2C]!=0x80 || dik[0x2A]!=0x80) return 1;
        controls::clearVirtualKeys();
    }
    {
        using namespace controls;
        if(skipKeys(2,false,true,true,true,true,85) || skipKeys(2,true,false,true,true,true,85) ||
           skipKeys(2,true,true,false,true,true,85) || skipKeys(10,false,false,true,false,true,85) ||
           skipKeys(10,false,false,true,true,false,85) || skipKeys(7,true,true,true,true,true,85)) return 1;
        skipFrame=skipKeys(10,false,false,false,true,true,85);
        uint8_t vk[256]{},dik[256]{};
        applyVirtualKeys(vk,true);applyDirectInputKeys(dik,false);
        if(!vk['Z'] || !vk[VK_CONTROL] || !dik[0x1d] || !dik[0x2c]) return 1;
        skipFrame=skipKeys(2,true,true,true,false,true,168);
        applyVirtualKeys(vk,true);applyDirectInputKeys(dik,false);
        if(vk['Z'] || !vk[VK_CONTROL] || !dik[0x1d] || dik[0x2c]) return 1;
        skipFrame=0;
        for(bool fg:{false,true}) for(unsigned key:{4u,2u,0u}) {
            uint8_t menuVk[256]{},menuDi[256]{};
            promptFrame=key;
            applyVirtualKeys(menuVk,fg);applyDirectInputKeys(menuDi,fg);
            if(bool(menuVk['Z'])!=(key==2) || bool(menuDi[0x2c])!=(key==2) ||
               bool(menuVk[VK_UP])!=(key==4) || bool(menuDi[0xc8])!=(key==4) ||
               menuVk[VK_CONTROL] || menuDi[0x1d]) return 1;
        }
    }
    std::cout<<"PASS 14 window-only transitions + virtual VK/DIK background isolation\n";
    ImGui::CreateContext(); auto& io=ImGui::GetIO(); io.DisplaySize={1920,1080}; io.DeltaTime=1.f/60;
    io.IniFilename=nullptr;
    io.BackendFlags|=ImGuiBackendFlags_RendererHasVtxOffset; // matches ImGui_ImplDX11_Init
    static const ImWchar ranges[]={0x20,0x024f,0x0400,0x052f,0};
    wchar_t windows[MAX_PATH]{}; GetWindowsDirectoryW(windows,MAX_PATH);
    auto fontPath=(std::filesystem::path(windows)/"Fonts"/"segoeui.ttf").string();
    auto* font=io.Fonts->AddFontFromFileTTF(fontPath.c_str(),16,nullptr,ranges);
    if(!font) return 1;
    unsigned char* pixels=nullptr; int width=0,height=0;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height); theme();
    bool good=true;
    for(ImWchar glyph:{ImWchar(0x105),ImWchar(0x142),ImWchar(0x17c),ImWchar(0x416),ImWchar(0x44f),ImWchar(0x451)}) good=good && font->FindGlyphNoFallback(glyph);
    for(int language=0;language<3;++language) for(auto size:{ImVec2(1920,1080),ImVec2(1280,720),ImVec2(640,480)}) {
        controls::state.language=i18n::valid(language); io.DisplaySize=size;
        controls::state.lunatic=true; controls::state.scoreMode=true; controls::state.rage=true; controls::state.oneCC=true;
        controls::state.showEnemyHitboxes=controls::state.showSpellHitboxes=controls::state.showPlayerHitbox=controls::state.showPocLine=true;
        controls::state.showHud=true;
        controls::state.lastHit="Pocisk (safe 12) Laevateinn p4";
        controls::state.pattern="Clock That Ticks Away the Past";
        const auto& text=i18n::get(controls::state.language);
        const auto& ui=i18n::panel(controls::state.language);
        for(int page=0;page<6;++page) {
            menuTab=page/2; menuPage[menuTab]=page%2;
            controls::state.capture=page==1 ? 2:-1;
            for(int i=0;i<4;++i) { ImGui::NewFrame(); draw(); ImGui::Render(); }
            auto* panel=ImGui::FindWindowByName("Scarlet Assist");
            bool fits=panel && panel->ScrollMax.y<=1 && panel->ScrollMax.x<=1 &&
                      panel->Pos.x>=0 && panel->Pos.y>=0 &&
                      panel->Pos.x+panel->Size.x<=size.x && panel->Pos.y+panel->Size.y<=size.y;
            if(!fits) std::cerr<<"Overflow on page "<<page<<", language "<<language<<", width "<<size.x<<'\n';
            good=good && fits;
        }
        const float scale=io.FontGlobalScale;
        const auto fitsWidth=[&](const char* label,float space) {
            return ImGui::CalcTextSize(label).x<=space*scale;
        };
        bool fits=fitsWidth(text.stopAll,179) && fitsWidth(text.pausedHelp,507) &&
                  fitsWidth(text.hold,90) && fitsWidth(text.capture,150) &&
                  fitsWidth(text.toggle,115) && fitsWidth(text.prediction,300) &&
                  fitsWidth(text.playerHitbox,300) && fitsWidth(text.pocLine,300) &&
                  fitsWidth(text.showHud,300) && fitsWidth(text.profileLabel,88) &&
                  fitsWidth(text.profileOneCC,74) && fitsWidth(text.profileRecord,74) &&
                  fitsWidth(text.profileTraining,74) && fitsWidth(text.lastHitLabel,119);
        for(auto name:text.names) fits=fits && fitsWidth(name,145);
        for(auto stat:ui.stats) fits=fits && fitsWidth(stat,119);
        for(auto tip:{text.captureHelp,ui.keysHelp,ui.modeHelp,ui.visualHelp,ui.langHelp,ui.routeHelp,
                      text.scoreModeHelp,text.rageHelp,text.oneCCHelp,text.humanizerHelp}) {
            if(ImGui::CalcTextSize(tip,nullptr,false,338*scale).y>59*scale) fits=false;
        }
        std::cout<<"Language "<<language<<" viewport "<<size.x<<'x'<<size.y<<" 6 pages, labels "<<(fits?"OK":"overflow")<<'\n';
        good=good && fits;
        // RAGE must stay forced off when Score priority is disabled.
        controls::state.setScoreMode(false);
        good=good && !controls::state.rage && !controls::state.rageEnabled();
        for(int i=0;i<2;++i) { ImGui::NewFrame(); draw(); ImGui::Render(); }
    }
    io.FontGlobalScale=1; io.DisplaySize={1920,1080};
    auto& state=controls::state;
    // Headless Dear ImGui events only. Never touch the real game or its INI.
    state.config=std::filesystem::temp_directory_path()/("scarlet-panel-test-"+std::to_string(GetCurrentProcessId())+".ini");
    if(std::filesystem::exists(state.config)) return 1;
    struct RemoveIni { std::filesystem::path path; ~RemoveIni(){ std::error_code e; std::filesystem::remove(path,e); } } cleanup{state.config};
    state.language=i18n::Language::Polish; state.capture=-1;
    state.showEnemyHitboxes=state.showSpellHitboxes=state.oneCC=false;
    menuTab=menuPage[0]=menuPage[1]=menuPage[2]=0;
    auto tick=[] { ImGui::NewFrame(); draw(); ImGui::Render(); };
    for(int i=0;i<4;++i) tick();
    auto click=[&](float x,float y) {
        auto* panel=ImGui::FindWindowByName("Scarlet Assist");
        io.AddMousePosEvent(panel->Pos.x+x,panel->Pos.y+y); tick();
        io.AddMouseButtonEvent(0,true); tick(); io.AddMouseButtonEvent(0,false); tick(); tick();
    };
#ifdef DOCSHOTS
    state.ready=true;state.power=96;state.bombs=3;state.bullets=183;state.lasers=2;tick();
    docshot("build/analyzer/menu.ppm",ImGui::FindWindowByName("Scarlet Assist"));
#endif
    click(25,350); good=good && !state.rageEnabled();
    click(25,321); click(25,350); click(25,379);
    good=good && state.scoreMode && state.rageEnabled() && state.oneCC;
    // Test Profile presets: 1CC, Record, Training.
    click(145,262);
    good=good && state.scoreMode && !state.rageEnabled() && state.oneCC && state.bindings[3].enabled && !state.bindings[2].enabled &&
              state.profile()==controls::Profile::OneCC;
    click(229,262);
    good=good && state.scoreMode && state.rageEnabled() && !state.oneCC && state.bindings[3].enabled &&
              state.profile()==controls::Profile::Record;
    click(313,262);
    good=good && !state.scoreMode && !state.oneCC && !state.bindings[3].enabled &&
              state.showEnemyHitboxes && state.showSpellHitboxes && state.showPlayerHitbox && state.showPocLine &&
              state.profile()==controls::Profile::Training;
    state.showEnemyHitboxes=state.showSpellHitboxes=state.showPlayerHitbox=state.showPocLine=false;
    click(301,141); good=good && menuPage[0]==1 && state.capture==0;
    click(75,47); good=good && menuTab==1 && state.capture==-1;
    click(24,143); good=good && state.showEnemyHitboxes && !state.showSpellHitboxes;
    click(24,170); good=good && state.showEnemyHitboxes && state.showSpellHitboxes;
    click(24,197); good=good && state.showPlayerHitbox && !state.showPocLine;
    click(24,224); good=good && state.showPocLine;
    click(24,251); good=good && state.dangerOnly && state.showSpellHitboxes;
#ifdef DOCSHOTS
    io.AddMousePosEvent(-1,-1);tick();docshot("build/analyzer/hitboxes.ppm",ImGui::FindWindowByName("Scarlet Assist"));
#endif
    click(105,79); good=good && menuPage[1]==1;
    click(24,151); good=good && state.showPrediction && !state.saveFailed;
    click(24,181); good=good && !state.showHud;
    click(24,181); good=good && state.showHud;
    controls::hookDirectInputOk=true;
    state.knownMenu=true;
    click(230,176); click(24,216);click(24,244);click(24,272);click(24,300);click(24,328);click(24,356);
    good=good && state.dps && state.steady && state.zones && state.meter && state.retry && state.resume;
    click(232,149);click(201,210);click(24,233);
    good=good && state.countdown && state.liveStats;
#ifdef DOCSHOTS
    io.AddMousePosEvent(-1,-1);tick();docshot("build/analyzer/hud.ppm",ImGui::FindWindowByName("Scarlet Assist"));
#endif
    click(232,149);click(230,176);
    click(24,305);click(24,334);
    good=good && state.skipDialogue && state.skipCredits;
    click(24,274);
    good=good && state.cue && !state.skipDialogue && !state.skipCredits;
    state.bindings[3].enabled=true;
    good=good && !controls::tick(true)[3];
    state.bindings[3].enabled=false;
    click(24,274);
    good=good && !state.cue;
    WritePrivateProfileStringW(L"Extra",L"Route1",L"1 15 123 310",state.config.c_str());
    click(74,239);
    good=good && state.reloadStatus==1 && state.routes.cards[1].points.size()==1 && state.routes.cards[1].points.front().y==310;
    WritePrivateProfileStringW(L"Extra",L"Route1",L"1 15 123 bad",state.config.c_str());
    click(74,239);
    good=good && state.reloadStatus==-1 && state.routes.cards[1].points.size()==1;
    state.routes.cards[1].enabled=false;controls::saveRoute(1);
    click(145,210); click(65,357); click(126,387); click(190,265);
    auto& routes=state.routes;
    good=good && routes.cards[0].points.size()==2 && routes.cards[0].enabled && !state.saveFailed;
    click(244,350);
    good=good && routes.recording==0 && !routes.step(extraProfiles[0].key,{340,300},10,true);
    click(244,350);
    good=good && routes.recording<0;
    controls::readPreferences();
    good=good && state.dangerOnly && routes.cards[0].points.size()==3 && routes.cards[0].enabled;
    auto first=routes.step(extraProfiles[0].key,{192,384},14,true);
    good=good && first && first->x<150;
    if(first) {
        auto second=routes.step(extraProfiles[0].key,*first,15,true);
        good=good && second && second->x>240 && routes.cursor==1;
        good=good && !routes.step(extraProfiles[1].key,*first,16,true) && routes.cursor==0;
    }
    click(139,210);
    good=good && state.showPrediction && state.showHud && state.showEnemyHitboxes && state.showSpellHitboxes &&
              state.showPlayerHitbox && state.showPocLine;
    click(52,465); good=good && !state.showEnemyHitboxes && !state.showSpellHitboxes && !state.showPlayerHitbox && !state.showPocLine;
    click(16,12); good=good && !state.menu;
    std::cout<<(good ? "PASS":"FAIL")<<" 54 layouts and menu interactions\n";
    state.menu=false; state.ready=true; state.playing=true; state.showPrediction=true;
    state.prediction=prediction::project({192,384},{1,-1},4); state.prediction.target=Vec{260,320};
    state.predictionTime=GetTickCount64();
    auto previewVertices=[&]() { ImGui::NewFrame(); drawPrediction(); ImGui::Render(); return ImGui::GetDrawData()->TotalVtxCount; };
    good=good && previewVertices()>0;
    state.showPrediction=false; good=good && previewVertices()==0;
    state.showPrediction=true; state.playing=false; good=good && previewVertices()==0;
    state.playing=true; state.predictionTime=GetTickCount64()-1000; good=good && previewVertices()==0;
    state.predictionTime=GetTickCount64(); state.stop(); good=good && previewVertices()==0;
    state.cue=true;state.cueTime=GetTickCount64();state.cueAt={192,320};state.cueDir={1,0};
    ImGui::NewFrame();drawCue();ImGui::Render();good=good && ImGui::GetDrawData()->TotalVtxCount>0;
    state.stop();ImGui::NewFrame();drawCue();ImGui::Render();good=good && ImGui::GetDrawData()->TotalVtxCount==0;
    // Independent overlays work with all movement/shooting features off.
    Laser beam; beam.origin={192,30}; beam.end=beam.maxLength=300; beam.width=10; beam.phase=1;
    Enemy boss{{192,100},{},{48,48},100,true,true,true};
    Bullet bullet{{192,360},{},4};
    state.hitboxes.capture(true,true,{boss},{bullet},{beam});
    auto hitboxVertices=[&](bool stale=false) {
        state.hitboxTime=GetTickCount64()-(stale ? 1000:0);
        ImGui::NewFrame(); drawHitboxes(); ImGui::Render(); return ImGui::GetDrawData()->TotalVtxCount;
    };
    good=good && hitboxVertices()==0;
    state.showEnemyHitboxes=true; int enemyVertices=hitboxVertices();
    state.showEnemyHitboxes=false; state.showSpellHitboxes=true; int spellVertices=hitboxVertices();
    state.showEnemyHitboxes=true;
    good=good && enemyVertices>0 && spellVertices>0 && hitboxVertices()==enemyVertices+spellVertices;
    state.menu=true; good=good && hitboxVertices()==0;
    state.menu=false; state.playing=false; good=good && hitboxVertices()==0;
    state.playing=true; state.ready=false; good=good && hitboxVertices()==0;
    state.ready=true; good=good && hitboxVertices(true)==0;
    state.hitboxes.capture(true,true,std::vector<Enemy>(256,boss),std::vector<Bullet>(640,bullet),std::vector<Laser>(64,beam));
    io.DisplaySize={3840,2160};
    int dense=hitboxVertices();
    good=good && dense>65535 && ImGui::GetDrawData()->CmdLists[0]->CmdBuffer.back().VtxOffset>0;
    std::cout<<"Hitboxes at full capacity (4K): "<<dense<<" vertices\n";
    // Player hitbox, POC line and mini HUD overlays render cleanly without Autoplay.
    state.hitboxes.capture(false,false,{boss},{bullet},{beam},true,{192,360},1.25f);
    state.showEnemyHitboxes=state.showSpellHitboxes=false;
    state.showPlayerHitbox=true; state.showPocLine=false;
    int playerVertices=hitboxVertices();
    state.showPlayerHitbox=false; state.showPocLine=true;
    int pocVertices=hitboxVertices();
    good=good && playerVertices>0 && pocVertices>0;
    state.showHud=true; state.menu=false; state.ready=true; state.lastDecisionMs=4.2f;
    state.lastHit="Pocisk (safe 12) f=10948";
    auto hudVertices=[&]() { ImGui::NewFrame(); drawHud(); ImGui::Render(); return ImGui::GetDrawData()->TotalVtxCount; };
    good=good && hudVertices()>0;
    state.showHud=false; good=good && hudVertices()==0;
    state.showHud=true; state.menu=true; good=good && hudVertices()==0;
    state.menu=false; state.showPocLine=false; state.lastHit.clear();
    state.stop(); good=good && hitboxVertices()==0 && state.hitboxes.bullets.empty();
    good=good && i18n::valid(-1)==i18n::Language::English && i18n::valid(99)==i18n::Language::English;
    ImGui::DestroyContext(); std::cout<<(good ? "PASS":"FAIL")<<" localization, glyphs and panel layout\n"; return good ? 0:1;
}

