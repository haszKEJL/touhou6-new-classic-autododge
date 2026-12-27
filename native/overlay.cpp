#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <mutex>
#include <bit>
#include <fstream>
#include "controls.hpp"
#include "version.hpp"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "MinHook.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
int assistMain(int,char**);
namespace {
using Present=HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*,UINT,UINT);
using Resize=HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*,UINT,UINT,UINT,DXGI_FORMAT,UINT);
using GetKeyboardStateFn=BOOL(WINAPI*)(PBYTE);
using DiGetDeviceStateFn=HRESULT(STDMETHODCALLTYPE*)(void*,DWORD,LPVOID);
Present originalPresent=nullptr; Resize originalResize=nullptr;
GetKeyboardStateFn originalGetKeyboardState=nullptr;
DiGetDeviceStateFn originalDiGetDeviceState=nullptr;
BOOL WINAPI hookedGetKeyboardState(PBYTE lpKeyState) {
    if(!controls::overrideInputs() || !lpKeyState)
        return originalGetKeyboardState(lpKeyState);
    if(controls::foreground()) {
        if(!originalGetKeyboardState(lpKeyState)) return FALSE;
        controls::applyVirtualKeys(lpKeyState,true);
        return TRUE;
    }
    controls::applyVirtualKeys(lpKeyState,false);
    return TRUE;
}
HRESULT STDMETHODCALLTYPE hookedDiGetDeviceState(void* self,DWORD cbData,LPVOID lpvData) {
    if(!controls::overrideInputs() || cbData!=256 || !lpvData)
        return originalDiGetDeviceState(self,cbData,lpvData);
    if(controls::foreground()) {
        const HRESULT hr=originalDiGetDeviceState(self,cbData,lpvData);
        if(SUCCEEDED(hr)) controls::applyDirectInputKeys(static_cast<uint8_t*>(lpvData),true);
        return hr;
    }
    controls::applyDirectInputKeys(static_cast<uint8_t*>(lpvData),false);
    return S_OK;
}
void log(const char* message);
void installBackgroundInputHooks() {
    bool kbOk=false, diOk=false;
    void* kbTarget=nullptr;
    if(MH_CreateHookApiEx(L"user32.dll","GetKeyboardState",reinterpret_cast<void*>(&hookedGetKeyboardState),
                          reinterpret_cast<void**>(&originalGetKeyboardState),&kbTarget)==MH_OK && kbTarget) {
        kbOk=(MH_EnableHook(kbTarget)==MH_OK);
    }
    if(HMODULE di=LoadLibraryW(L"dinput.dll")) {
        using DiCreateA=HRESULT(WINAPI*)(HINSTANCE,DWORD,void**,void*);
        static const GUID kSysKeyboard={0x6F1D2B61,0xD5A0,0x11CF,{0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00}};
        if(auto create=std::bit_cast<DiCreateA>(GetProcAddress(di,"DirectInputCreateA"))) {
            void* obj=nullptr;
            if(SUCCEEDED(create(GetModuleHandleW(nullptr),0x0700,&obj,nullptr)) && obj) {
                auto vt=*reinterpret_cast<void***>(obj);
                void* dev=nullptr;
                auto createDev=reinterpret_cast<HRESULT(STDMETHODCALLTYPE*)(void*,const GUID&,void**,void*)>(vt[3]);
                if(SUCCEEDED(createDev(obj,kSysKeyboard,&dev,nullptr)) && dev) {
                    auto dvt=*reinterpret_cast<void***>(dev);
                    void* addr=dvt[9];
                    if(MH_CreateHook(addr,reinterpret_cast<void*>(&hookedDiGetDeviceState),
                                     reinterpret_cast<void**>(&originalDiGetDeviceState))==MH_OK) {
                        diOk=(MH_EnableHook(addr)==MH_OK);
                    }
                    reinterpret_cast<ULONG(STDMETHODCALLTYPE*)(void*)>(dvt[2])(dev);
                }
                reinterpret_cast<ULONG(STDMETHODCALLTYPE*)(void*)>(vt[2])(obj);
            }
        }
    }
    controls::hookKeyboardOk=kbOk;
    controls::hookDirectInputOk=diOk;
    const std::string line="Background input hooks: GetKeyboardState="+std::to_string(int(kbOk))+" DirectInput="+std::to_string(int(diOk));
    log(line.c_str());
}
std::recursive_mutex renderMutex;
ID3D11Device* device=nullptr; ID3D11DeviceContext* context=nullptr;
ID3D11RenderTargetView* target=nullptr; IDXGISwapChain* activeChain=nullptr;
HWND window=nullptr; WNDPROC originalWndProc=nullptr;
HMODULE selfModule=nullptr;
std::filesystem::path dllDir;
bool launchStudio() {
    std::vector<std::filesystem::path> candidates;
    if(!dllDir.empty()) {
        candidates.push_back(dllDir/L"scarlet_studio.exe");
        candidates.push_back(dllDir.parent_path()/L"bin"/L"scarlet_studio.exe");
    }
    wchar_t cwd[MAX_PATH]{};
    if(GetCurrentDirectoryW(MAX_PATH,cwd)) {
        candidates.push_back(std::filesystem::path(cwd)/L"bin"/L"scarlet_studio.exe");
        candidates.push_back(std::filesystem::path(cwd)/L"scarlet_studio.exe");
    }
    std::filesystem::path exe;
    std::error_code ec;
    for(const auto& c:candidates) if(std::filesystem::is_regular_file(c,ec)) { exe=c; break; }
    if(exe.empty()) return false;
    std::wstring cmd=L"\""+exe.wstring()+L"\"";
    STARTUPINFOW si{}; si.cb=sizeof(si); si.dwFlags=STARTF_USESHOWWINDOW; si.wShowWindow=SW_SHOWNORMAL;
    PROCESS_INFORMATION pi{};
    const auto workDir=exe.parent_path();
    if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NEW_PROCESS_GROUP,nullptr,workDir.c_str(),&si,&pi))
        return false;
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
void log(const char* message) { std::ofstream out(controls::state.config.parent_path()/L"overlay.log",std::ios::app); out<<message<<'\n'; }
LRESULT CALLBACK windowProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l) {
    std::lock_guard lock(renderMutex);
    if(controls::backgroundArmed && !controls::state.menu && !IsIconic(hwnd) &&
       (msg==WM_KILLFOCUS || (msg==WM_ACTIVATEAPP && !w) || (msg==WM_ACTIVATE && LOWORD(w)==WA_INACTIVE)))
        return DefWindowProcW(hwnd,msg,w,l);
    if(ImGui::GetCurrentContext() && controls::state.menu) {
        ImGui_ImplWin32_WndProcHandler(hwnd,msg,w,l);
        if((msg>=WM_MOUSEFIRST && msg<=WM_MOUSELAST) || (msg>=WM_KEYFIRST && msg<=WM_KEYLAST) || msg==WM_CHAR) return 0;
        if(msg==WM_SETCURSOR && LOWORD(l)==HTCLIENT) { SetCursor(LoadCursor(nullptr,IDC_ARROW)); return TRUE; }
    }
    return CallWindowProcW(originalWndProc,hwnd,msg,w,l);
}
bool makeTarget(IDXGISwapChain* chain) {
    ID3D11Texture2D* buffer=nullptr;
    if(FAILED(chain->GetBuffer(0,IID_PPV_ARGS(&buffer)))) return false;
    HRESULT result=device->CreateRenderTargetView(buffer,nullptr,&target); buffer->Release(); return SUCCEEDED(result);
}
void theme() {
    auto& s=ImGui::GetStyle(); ImGui::StyleColorsDark();
    s.WindowRounding=5; s.ChildRounding=3; s.FrameRounding=3; s.PopupRounding=4;
    s.WindowPadding={6,5}; s.FramePadding={9,3}; s.ItemSpacing={6,5}; s.ItemInnerSpacing={7,4};
    s.WindowBorderSize=1; s.ChildBorderSize=0; s.ScrollbarSize=10;
    auto* c=s.Colors;
    c[ImGuiCol_WindowBg]={.045f,.047f,.075f,1}; c[ImGuiCol_ChildBg]={.078f,.081f,.12f,1};
    c[ImGuiCol_Border]={.18f,.17f,.25f,1}; c[ImGuiCol_Text]={.93f,.94f,.98f,1}; c[ImGuiCol_TextDisabled]={.52f,.55f,.65f,1};
    c[ImGuiCol_FrameBg]={.13f,.13f,.20f,1}; c[ImGuiCol_FrameBgHovered]={.21f,.18f,.31f,1}; c[ImGuiCol_FrameBgActive]={.28f,.22f,.40f,1};
    c[ImGuiCol_Button]={.19f,.16f,.29f,1}; c[ImGuiCol_ButtonHovered]={.34f,.25f,.48f,1}; c[ImGuiCol_ButtonActive]={.44f,.30f,.62f,1};
    c[ImGuiCol_CheckMark]={.51f,.87f,.77f,1}; c[ImGuiCol_Header]={.29f,.21f,.43f,1}; c[ImGuiCol_HeaderHovered]={.36f,.26f,.53f,1};
}
std::string keyName(int key) {
    if(!key) return i18n::get(controls::state.language).unbound;
    wchar_t label[80]{}; LONG scan=LONG(MapVirtualKeyW(key,MAPVK_VK_TO_VSC)<<16);
    if(key==VK_LEFT || key==VK_RIGHT || key==VK_UP || key==VK_DOWN || key==VK_RCONTROL || key==VK_RMENU) scan|=1<<24;
    if(!GetKeyNameTextW(scan,label,80)) return "VK "+std::to_string(key);
    char utf8[240]{}; WideCharToMultiByte(CP_UTF8,0,label,-1,utf8,240,nullptr,nullptr); return utf8;
}
void drawHitboxes() {
    // Reuse render-thread storage and release the sampling lock before drawing.
    static hitboxes::Frame frame;
    bool showPoc=false, showPlayer=false;
    {
        std::lock_guard lock(controls::state.mutex); const auto& state=controls::state;
        if(!state.ready || !state.playing || state.menu || GetTickCount64()-state.hitboxTime>100 ||
           (!state.showEnemyHitboxes && !state.showSpellHitboxes && !state.showPlayerHitbox && !state.showPocLine)) return;
        frame.clear();
        if(state.showEnemyHitboxes) frame.enemies=state.hitboxes.enemies;
        if(state.showSpellHitboxes) {
            frame.bullets=state.hitboxes.bullets;
            frame.lasers=state.hitboxes.lasers;
        }
        showPlayer=state.showPlayerHitbox && state.hitboxes.havePlayer;
        if(showPlayer) { frame.player=state.hitboxes.player; frame.playerRadius=state.hitboxes.playerRadius; frame.havePlayer=true; }
        showPoc=state.showPocLine;
    }
    auto* viewport=ImGui::GetMainViewport();
    auto map=prediction::mapping(viewport->Size.x,viewport->Size.y);
    auto screen=[&](Vec p) { auto q=map.point(p); return ImVec2{viewport->Pos.x+q.x,viewport->Pos.y+q.y}; };
    auto* draw=ImGui::GetBackgroundDrawList();
    draw->PushClipRect(screen({0,0}),screen({384,448}),true);
    constexpr ImU32 targetColor=IM_COL32(105,255,158,245), contact=IM_COL32(255,77,64,245);
    constexpr ImU32 active=IM_COL32(255,121,221,245), warning=IM_COL32(255,220,82,210);
    constexpr ImU32 border=IM_COL32(9,8,24,185);
    float line=std::clamp(.75f*map.scale,1.f,2.f);
    if(showPoc) {
        constexpr ImU32 pocColor=IM_COL32(255,208,96,175);
        for(float x=0;x<384;x+=16) {
            draw->AddLine(screen({x,128}),screen({std::min(384.f,x+10.f),128}),IM_COL32(9,8,24,150),line+1.5f);
            draw->AddLine(screen({x,128}),screen({std::min(384.f,x+10.f),128}),pocColor,line);
        }
        auto tag=screen({5,113});
        draw->AddText({tag.x+1,tag.y+1},IM_COL32(0,0,0,220),"POC");
        draw->AddText(tag,pocColor,"POC");
    }
    for(const auto& e:frame.enemies) {
        auto a=screen(e.min), b=screen(e.max);
        draw->AddRect(a,b,border,0,0,line+2);
        draw->AddRect(a,b,e.contact ? contact:targetColor,0,0,line);
    }
    for(const auto& l:frame.lasers) {
        auto a=screen(l.a), b=screen(l.b), c=screen(l.c), d=screen(l.d);
        draw->AddQuad(a,b,c,d,border,line+2);
        draw->AddQuad(a,b,c,d,l.warning ? warning:active,line);
    }
    for(const auto& b:frame.bullets) {
        auto p=screen(b.center);
        float radius=b.radius*map.scale+.5f; // AddCircle insets the stroke by half a pixel.
        draw->AddCircle(p,radius,border,0,line+1.5f);
        draw->AddCircle(p,radius,b.warning ? warning:active,0,line);
    }
    if(showPlayer) {
        auto p=screen(frame.player);
        float radius=std::max(1.5f,frame.playerRadius*map.scale);
        draw->AddCircleFilled(p,radius+1.f,IM_COL32(9,8,24,220),18);
        draw->AddCircleFilled(p,radius,IM_COL32(255,255,255,250),18);
        draw->AddCircle(p,radius+1.f,IM_COL32(92,235,213,245),18,line);
    }
    draw->PopClipRect();
}
void drawHud() {
    bool show=false, dodge=false, collect=false, bomb=false, autoPlay=false, rage=false, oneCC=false;
    controls::Profile prof=controls::Profile::Custom;
    int hx=0,hy=0,size=100,alpha=100;
    std::string info;
    float ms=0.f;
    std::string hit;
    i18n::Language lang=i18n::Language::English;
    {
        std::lock_guard lock(controls::state.mutex); const auto& s=controls::state;
        if(!s.ready || s.menu || !s.showHud) return;
        hx=s.hudX;hy=s.hudY;size=s.hudSize;alpha=s.hudAlpha;
        if(s.playing && (s.countdown || s.liveStats)) info=s.liveLine;
        if(s.recordAuto) info+="  REC";
        if(s.recError) info+="  REC ERROR";
        show=true; lang=s.language;
        dodge=s.bindings[0].enabled; collect=s.bindings[1].enabled;
        bomb=s.bindings[2].enabled; autoPlay=s.bindings[3].enabled;
        rage=s.rageEnabled(); oneCC=s.oneCC; prof=s.profile();
        ms=s.lastDecisionMs; hit=s.lastHit;
    }
    if(!show) return;
    auto* viewport=ImGui::GetMainViewport();
    auto* draw=ImGui::GetForegroundDrawList();
    float scale=std::clamp(viewport->Size.y/900.f,.75f,1.1f)*size/100.f;
    int startV=draw->VtxBuffer.Size;
    auto pad=8.f*scale, gap=6.f*scale;
    ImVec2 origin{viewport->Pos.x+10*scale,viewport->Pos.y+10*scale};
    const auto& text=i18n::get(lang);
    const char* profTag=prof==controls::Profile::OneCC ? "1CC":
        prof==controls::Profile::Record ? text.profileRecord:
        prof==controls::Profile::Training ? text.profileTraining:nullptr;
    struct Pill { std::string label; ImU32 color; };
    std::vector<Pill> pills;
    if(autoPlay) pills.push_back({"AUTO",IM_COL32(130,222,196,255)});
    if(autoPlay && rage) pills.push_back({"RAGE",IM_COL32(194,150,255,255)});
    if(autoPlay && oneCC) pills.push_back({"1CC",IM_COL32(92,235,213,255)});
    if(bomb && !(autoPlay && oneCC)) pills.push_back({"BOMB",IM_COL32(255,190,92,255)});
    if(collect) pills.push_back({"COL",IM_COL32(130,222,196,230)});
    if(dodge) pills.push_back({"DDG",IM_COL32(130,222,196,230)});
    if(pills.empty()) pills.push_back({profTag ? profTag:text.off,IM_COL32(165,170,192,220)});
    else if(profTag && prof!=controls::Profile::OneCC) pills.push_back({profTag,IM_COL32(194,150,255,220)});
    if(autoPlay && ms>0.f) {
        char buf[32]{}; std::snprintf(buf,sizeof(buf),"%.1f ms",ms);
        ImU32 col=ms>16.6f ? IM_COL32(255,105,105,255):ms>12.f ? IM_COL32(255,205,92,255):IM_COL32(180,190,210,235);
        pills.push_back({buf,col});
    }
    if(!info.empty()) pills.push_back({info,IM_COL32(161,226,255,255)});
    float estimated=16;
    for(auto& pill:pills) estimated+=10+ImGui::GetFont()->CalcTextSizeA(13.5f,FLT_MAX,0,pill.label.c_str()).x;
    scale=std::min(scale,viewport->Size.x/estimated);
    pad=8*scale;gap=6*scale;
    const float fontSize=13.5f*scale;
    auto* font=ImGui::GetFont();
    float barW=pad*2, lineH=fontSize+4*scale;
    for(size_t i=0;i<pills.size();++i) {
        if(i) barW+=gap+4*scale;
        barW+=font->CalcTextSizeA(fontSize,FLT_MAX,0,pills[i].label.c_str()).x;
    }
    float hitH=0.f;
    if(!hit.empty()) {
        float hw=font->CalcTextSizeA(fontSize*.92f,FLT_MAX,0,hit.c_str()).x+pad*2;
        barW=std::max(barW,std::min(hw,viewport->Size.x*.42f));
        hitH=fontSize+2*scale;
    }
    origin={viewport->Pos.x+hx*.01f*(viewport->Size.x-barW),viewport->Pos.y+hy*.01f*(viewport->Size.y-lineH-pad*.8f-hitH)};
    ImVec2 end{origin.x+barW,origin.y+lineH+pad*.8f+hitH};
    draw->AddRectFilled(origin,end,IM_COL32(12,12,20,210),5*scale);
    draw->AddRect(origin,end,IM_COL32(52,48,74,230),5*scale,0,1.f);
    float cx=origin.x+pad, cy=origin.y+pad*.4f+2*scale;
    for(size_t i=0;i<pills.size();++i) {
        if(i) {
            draw->AddLine({cx+gap*.5f,cy+2*scale},{cx+gap*.5f,cy+fontSize-1*scale},IM_COL32(62,58,86,200),1.f);
            cx+=gap+4*scale;
        }
        draw->AddText(font,fontSize,{cx,cy},pills[i].color,pills[i].label.c_str());
        cx+=font->CalcTextSizeA(fontSize,FLT_MAX,0,pills[i].label.c_str()).x;
    }
    if(!hit.empty()) {
        draw->PushClipRect({origin.x+pad,origin.y},{end.x-pad,end.y},true);
        draw->AddText(font,fontSize*.92f,{origin.x+pad,cy+lineH},IM_COL32(255,135,125,240),hit.c_str());
        draw->PopClipRect();
    }
    for(int i=startV;i<draw->VtxBuffer.Size;i++) {
        auto& c=draw->VtxBuffer[i].col;c=(c&0xffffffu)|((((c>>24)*alpha)/100)<<24);
    }
}
void drawDanger() {
    assist34::Map danger;
    bool zones,meter;
    {
        auto& s=controls::state;
        std::lock_guard lock(s.mutex);
        if(!(s.zones || s.meter) || !s.playing || s.menu || !s.danger.stamp || GetTickCount64()-s.danger.stamp>150) return;
        zones=s.zones;meter=s.meter;danger=s.danger;
    }
    auto vp=ImGui::GetMainViewport();
    auto map=prediction::mapping(vp->Size.x,vp->Size.y);
    auto screen=[&](float x,float y){auto q=map.point({x,y});return ImVec2{vp->Pos.x+q.x,vp->Pos.y+q.y};};
    auto* dl=ImGui::GetBackgroundDrawList();
    if(zones) for(int y=0;y<danger.rows;y++) for(int x=0;x<danger.cols;x++)
        if(danger.cells[y*danger.cols+x]) dl->AddRectFilled(screen(24*x+4,24*y+4),screen(24*x+20,std::min(447,24*y+20)),IM_COL32(44,241,172,46),2);
    if(meter) {
        float r=danger.risk;
        ImU32 color=r>.68f?IM_COL32(255,73,92,255):r>.35f?IM_COL32(255,196,68,255):IM_COL32(54,251,176,255);
        dl->AddRectFilled(screen(266,5),screen(379,17),IM_COL32(13,15,34,214),3);
        dl->AddRectFilled(screen(269,8),screen(270+106*r,14),color,2);
        for(float x:{305.f,342.f}) dl->AddLine(screen(x,6),screen(x,16),IM_COL32(255,255,255,150));
    }
}
void drawCue() {
    Vec p; Direction dir;
    {
        std::lock_guard lock(controls::state.mutex);
        auto& s=controls::state;
        if(!s.cue || !s.cueTime || !s.playing || s.menu || !s.ready || GetTickCount64()-s.cueTime>130) return;
        p=s.cueAt;dir=s.cueDir;
    }
    auto vp=ImGui::GetMainViewport();
    auto map=prediction::mapping(vp->Size.x,vp->Size.y);
    auto screen=[&](Vec at){auto q=map.point(at);return ImVec2{vp->Pos.x+q.x,vp->Pos.y+q.y};};
    auto* dl=ImGui::GetBackgroundDrawList();
    const float w=std::max(1.f,map.scale);
    constexpr ImU32 mint=IM_COL32(105,255,214,255),shadow=IM_COL32(7,11,26,235);
    if(dir==Direction{}) {
        dl->AddCircle(screen(p),8*w,shadow,20,3*w);
        dl->AddCircle(screen(p),8*w,mint,20,1.3f*w);
        return;
    }
    auto v=velocity(dir,1);
    auto q=[&](float a,float b=0){return screen({p.x+a*v.x-b*v.y,p.y+a*v.y+b*v.x});};
    dl->AddLine(q(7),q(21),shadow,4*w);
    dl->AddTriangleFilled(q(29),q(17,7),q(17,-7),shadow);
    dl->AddLine(q(7),q(21),mint,2*w);
    dl->AddTriangleFilled(q(27),q(18,5),q(18,-5),mint);
}
void drawPrediction() {
    prediction::Path path;
    bool ghost=false;
    i18n::Language language;
    {
        std::lock_guard lock(controls::state.mutex); const auto& state=controls::state;
        if((!state.showPrediction && !(state.ghost && state.cue)) || !state.ready || !state.playing || state.menu ||
           state.prediction.count<2 || GetTickCount64()-state.predictionTime>150) return;
        path=state.prediction; language=state.language;ghost=state.ghost && state.cue;
    }
    auto* viewport=ImGui::GetMainViewport();
    auto map=prediction::mapping(viewport->Size.x,viewport->Size.y);
    auto screen=[&](Vec p) { auto q=map.point(p); return ImVec2{viewport->Pos.x+q.x,viewport->Pos.y+q.y}; };
    auto* draw=ImGui::GetBackgroundDrawList();
    draw->PushClipRect(screen({0,0}),screen({384,448}),true);
    const ImU32 cyan=IM_COL32(92,235,213,220), red=IM_COL32(255,113,118,235);
    const float thickness=std::clamp(map.scale,1.f,2.5f);
    bool blocked=path.searched && path.safeFrames==0;
    for(int i=1;i<path.count;++i) {
        auto a=screen(path.points[i-1]), b=screen(path.points[i]);
        draw->AddLine(a,b,IM_COL32(10,15,28,180),thickness+3);
        draw->AddLine(a,b,blocked ? red:cyan,thickness);
        if(i%4==0) draw->AddCircleFilled(b,2*thickness,blocked ? red:cyan,12);
    }
    auto end=screen(path.points[path.count-1]);
    if(ghost) {
        auto p=screen(path.points[std::min(path.count-1,18)]);
        draw->AddCircleFilled(p,9*thickness,IM_COL32(170,150,255,115));
        draw->AddCircle(p,6*thickness,IM_COL32(230,220,255,240),20,2);
    }
    draw->AddCircle(end,5*thickness,blocked ? red:cyan,24,thickness);
    if(path.target) {
        auto goal=screen(*path.target);
        draw->AddCircle(goal,7*thickness,IM_COL32(203,167,255,165),24,thickness);
        draw->AddLine({goal.x-3*thickness,goal.y},{goal.x+3*thickness,goal.y},IM_COL32(203,167,255,165),thickness);
        draw->AddLine({goal.x,goal.y-3*thickness},{goal.x,goal.y+3*thickness},IM_COL32(203,167,255,165),thickness);
    }
    const auto& text=i18n::get(language);
    std::string label=path.searched ? text.plannedRoute:text.projectedMove;
    if(path.searched) label+="  "+std::to_string(path.safeFrames)+'/'+std::to_string(prediction::maxFrames);
    auto pos=screen({10,432});
    draw->AddText({pos.x+1,pos.y+1},IM_COL32(0,0,0,220),label.c_str());
    draw->AddText(pos,blocked ? red:cyan,label.c_str());
    draw->PopClipRect();
}
// Selection is local to the render thread. A subpage is remembered per tab.
int menuTab=0,menuPage[3]{};
void draw() {
    if(!controls::state.menu) return;
    std::lock_guard lock(controls::state.mutex); auto& state=controls::state;
    const auto& text=i18n::get(state.language);
    const auto& ui=i18n::panel(state.language);
    auto* viewport=ImGui::GetMainViewport();
    constexpr float width=736, height=486;
    const float scale=std::clamp(std::min((viewport->Size.x-16)/width,(viewport->Size.y-16)/height),.4f,1.f);
    static const ImGuiStyle baseStyle=ImGui::GetStyle();
    auto& style=ImGui::GetStyle(); style=baseStyle; style.ScaleAllSizes(scale);
    ImGui::GetIO().FontGlobalScale=scale;
    static ImVec2 lastSize{};
    if(lastSize.x!=viewport->Size.x || lastSize.y!=viewport->Size.y) {
        ImGui::SetNextWindowPos(viewport->GetCenter(),ImGuiCond_Always,{.5f,.5f});
        lastSize=viewport->Size;
    }
    ImGui::SetNextWindowSize({width*scale,height*scale},ImGuiCond_Always);
    if(!ImGui::Begin("Scarlet Assist",nullptr,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoCollapse)) {
        ImGui::End(); return;
    }
    const auto start=ImGui::GetWindowPos();
    auto* dl=ImGui::GetWindowDrawList();
    const auto at=[&](float x,float y) {ImGui::SetCursorPos({x*scale,y*scale});};
    const auto pos=[&](float x,float y) {return ImVec2{start.x+x*scale,start.y+y*scale};};
    const auto color=[](ImGuiCol c) {return ImGui::GetColorU32(c);};
    const auto mint=style.Colors[ImGuiCol_CheckMark], dim=style.Colors[ImGuiCol_TextDisabled];
    const ImVec4 accent{.76f,.59f,1,1}, warn{1,.6f,.5f,1};
    auto line=[&](float x,float y,float end,float bottom) {
        dl->AddLine(pos(x,y),pos(end,bottom),color(ImGuiCol_Border));
    };
    auto wrap=[&](float x,float y,float edge,const char* message,ImVec4 ink) {
        at(x,y); ImGui::PushTextWrapPos(edge*scale);
        ImGui::TextColored(ink,"%s",message); ImGui::PopTextWrapPos();
    };
    auto hide=[&] {state.capture=-1; state.menu=false;};
    dl->AddRectFilled(pos(1,1),pos(width-1,27),color(ImGuiCol_ChildBg),4*scale,ImDrawFlags_RoundCornersTop);
    at(5,2);
    if(ImGui::InvisibleButton("##collapse",{25*scale,23*scale})) hide();
    dl->AddTriangleFilled(pos(11,10),pos(23,10),pos(17,18),
                          ImGui::IsItemHovered() ? color(ImGuiCol_CheckMark):color(ImGuiCol_Text));
    constexpr auto title="Scarlet Assist";
    at((width-ImGui::CalcTextSize(title).x/scale)*.5f,5); ImGui::TextUnformatted(title);
    at(width-15-ImGui::CalcTextSize(text.hide).x/scale,5);
    ImGui::TextDisabled("%s",text.hide);
    if(ImGui::IsItemClicked()) hide();
    auto tabs=[&](int row,int& current,const char* const* labels,int count) {
        ImGui::PushID(20+row);
        float y=35+33.f*row;
        at(12,y);
        for(int i=0;i<count;++i) {
            if(i) ImGui::SameLine(0,5*scale);
            bool selected=current==i;
            ImGui::PushStyleColor(ImGuiCol_Button,style.Colors[selected ? ImGuiCol_Header:ImGuiCol_ChildBg]);
            if(ImGui::Button(labels[i],{0,24*scale})) {
                if(current!=i) state.capture=-1;
                current=i;
            }
            ImGui::PopStyleColor();
            if(selected) {
                auto a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax();
                dl->AddRectFilled({a.x,b.y-2*scale},b,ImGui::GetColorU32(accent));
            }
        }
        line(6,y+24,width-6,y+24);
        ImGui::PopID();
    };
    tabs(0,menuTab,ui.tabs.data(),3);
    {
        static ULONGLONG studioErrUntil=0;
        const char* studioTip=state.language==i18n::Language::Polish ?
            "Otwiera Scarlet Studio: czarna skrzynka, analizator powtórek i diagnostyka wersji gry.":
            state.language==i18n::Language::Russian ?
            "Открывает Scarlet Studio: чёрный ящик, анализатор повторов и проверка версии игры.":
            "Opens Scarlet Studio: black box player, replay analyzer and game version guard.";
        const char* missingTip=state.language==i18n::Language::Polish ?
            "Nie znaleziono scarlet_studio.exe obok DLL.":
            state.language==i18n::Language::Russian ?
            "scarlet_studio.exe не найден рядом с DLL.":
            "scarlet_studio.exe not found next to the DLL.";
        const bool showErr=GetTickCount64()<studioErrUntil;
        at(width-148.f,35.f);
        ImGui::PushStyleColor(ImGuiCol_Button,showErr ? ImVec4{.42f,.16f,.16f,1}:style.Colors[ImGuiCol_Button]);
        if(ImGui::Button("Scarlet Studio",{136*scale,24*scale})) {
            if(!launchStudio()) studioErrUntil=GetTickCount64()+3000;
            else studioErrUntil=0;
        }
        ImGui::PopStyleColor();
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s",showErr ? missingTip:studioTip);
    }
    tabs(1,menuPage[menuTab],ui.pages.data()+menuTab*2,2);
    const int page=2*menuTab+menuPage[menuTab];
    ImGui::PushID(40+page);
    const char* help=ui.modeHelp;
    line(366,103,366,441);
    auto explain=[&](const char* tip) {
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) || ImGui::IsItemFocused()) help=tip;
    };
    auto heading=[&](float x,float y,const char* label) {at(x,y);ImGui::TextColored(accent,"%s",label);};
    heading(14,106,page==0 ? ui.features:ui.pages[page]);
    if(page==0) {
        for(int i=0;i<4;++i) {
            auto& b=state.bindings[i]; ImGui::PushID(i);
            at(14,131+i*28.f);
            if(ImGui::Checkbox(text.names[i],&b.enabled) && b.enabled) state.ghost=state.cue=false;
            explain(text.descriptions[i]);
            auto label=keyName(b.key);
            if(b.hold) {at(190,134+i*28.f);ImGui::TextDisabled("%s",text.hold);}
            at(282,131+i*28.f);
            if(ImGui::Button(label.c_str(),{70*scale,21*scale})) {menuPage[0]=1;state.capture=i;}
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s  /  %s",label.c_str(),ui.pages[1]);
            ImGui::PopID();
        }
        line(14,244,352,244);
        at(14,254); ImGui::TextColored(accent,"%s",text.profileLabel);
        const auto curProf=state.profile();
        const std::array<std::pair<controls::Profile,const char*>,3> presets{{
            {controls::Profile::OneCC,text.profileOneCC},
            {controls::Profile::Record,text.profileRecord},
            {controls::Profile::Training,text.profileTraining}
        }};
        for(int i=0;i<3;++i) {
            ImGui::PushID(100+i);
            at(106+i*84.f,251);
            bool selected=curProf==presets[i].first;
            if(selected) ImGui::PushStyleColor(ImGuiCol_Button,style.Colors[ImGuiCol_Header]);
            if(ImGui::Button(presets[i].second,{78*scale,22*scale})) {
                state.applyProfile(presets[i].first);
                state.hitboxes.clear();
                controls::save();
            }
            if(selected) ImGui::PopStyleColor();
            ImGui::PopID();
        }
        line(14,279,352,279); heading(14,286,ui.options);
        bool score=state.scoreMode;
        at(14,311);
        if(ImGui::Checkbox(text.scoreMode,&score)) {state.setScoreMode(score);controls::save();}
        explain(text.scoreModeHelp);
        at(14,340); ImGui::BeginDisabled(!state.scoreMode);
        bool rage=state.rageEnabled();
        if(ImGui::Checkbox(text.rage,&rage)) {state.rage=score && rage;controls::save();}
        explain(text.rageHelp); ImGui::EndDisabled();
        at(14,369);
        if(ImGui::Checkbox(text.oneCC,&state.oneCC)) controls::save();
        explain(text.oneCCHelp);
        at(14,398);
        if(ImGui::Checkbox(text.humanizer,&state.humanizer)) controls::save();
        explain((state.rageEnabled() || state.oneCC) ? ui.modeHelp:text.humanizerHelp);
        at(14,422);
        const int lang=int(state.language);
        ImGui::Checkbox(lang==1?"Autoplay w tle (okno, beta)":lang==2?"Фоновый Autoplay (окно, бета)":"Background Autoplay (windowed, beta)",&state.background);
        explain(lang==1?"Włącz F5 jako przełącznik. Zostaw grę w oknie bez minimalizacji. Wróć do gry i naciśnij F9, aby zatrzymać.":
                lang==2?"Включите F5 как переключатель. Не сворачивайте окно игры. Вернитесь и нажмите F9 для остановки.":
                "Enable F5 as a toggle. Keep the game window open. Return to the game and press F9 to stop.");
    } else if(page==1) {
        help=state.capture>=0 ? text.captureHelp:ui.keysHelp;
        for(int i=0;i<4;++i) {
            auto& b=state.bindings[i]; ImGui::PushID(i);
            float y=139+72.f*i;
            at(14,y); ImGui::TextUnformatted(text.names[i]);
            at(14,y+24); ImGui::SetNextItemWidth(158*scale);
            int mode=b.hold ? 1:0; const char* modes[]={text.toggle,text.hold};
            if(ImGui::Combo("##mode",&mode,modes,2)) {
                b.hold=mode==1; b.enabled=false; b.blocked=state.held(b.key); state.capture=-1; controls::save();
            }
            at(182,y+24); auto label=state.capture==i ? text.capture:keyName(b.key);
            if(state.capture==i) ImGui::PushStyleColor(ImGuiCol_Button,style.Colors[ImGuiCol_ButtonActive]);
            bool clicked=ImGui::Button(label.c_str(),{170*scale,0});
            if(state.capture==i) ImGui::PopStyleColor();
            if(clicked) state.capture=state.capture==i ? -1:i;
            ImGui::PopID();
        }
    } else if(page==2) {
        help=ui.visualHelp;
        at(14,133);
        if(ImGui::Checkbox(text.enemyHitboxes,&state.showEnemyHitboxes)) {state.hitboxes.clear();controls::save();}
        at(14,160);
        if(ImGui::Checkbox(text.spellHitboxes,&state.showSpellHitboxes)) {state.hitboxes.clear();controls::save();}
        at(14,187);
        if(ImGui::Checkbox(text.playerHitbox,&state.showPlayerHitbox)) {state.hitboxes.clear();controls::save();}
        at(14,214);
        if(ImGui::Checkbox(text.pocLine,&state.showPocLine)) controls::save();
        at(14,239);
        const int lang=int(state.language);
        if(ImGui::Checkbox(lang==1 ? "Tylko groźne":lang==2 ? "Только угрозы":"Near threats",&state.dangerOnly)) {
            if(state.dangerOnly) state.showSpellHitboxes=true;
            state.hitboxes.clear(); controls::save();
        }
        at(182,238); ImGui::SetNextItemWidth(168*scale);
        if(ImGui::SliderInt("##radius",&state.dangerRadius,12,320,"%d px",ImGuiSliderFlags_AlwaysClamp)) controls::save();
        line(14,269,352,269); heading(14,273,ui.legendLabel);
        constexpr ImU32 colors[]={IM_COL32(105,255,158,245),IM_COL32(255,77,64,245),
                                  IM_COL32(255,121,221,245),IM_COL32(255,220,82,210)};
        for(int i=0;i<5;++i) {
            float y=305+27.f*i;
            if(i<2) dl->AddRect(pos(16+i*2.f,y-7+i*2.f),pos(34-i*2.f,y+7-i*2.f),colors[i],0,0,1.8f*scale);
            else if(i<4) dl->AddCircle(pos(25,y),7*scale,colors[i],18,1.8f*scale);
            else {
                dl->AddLine(pos(14,y),pos(36,y),IM_COL32(255,208,96,190),1.6f*scale);
                dl->AddCircleFilled(pos(25,y),3.5f*scale,IM_COL32(255,255,255,245),14);
                dl->AddCircle(pos(25,y),4.5f*scale,IM_COL32(92,235,213,245),14,1.2f*scale);
            }
            at(46,y-8); ImGui::TextUnformatted(ui.legend[i]);
        }
    } else if(page==3) {
        help=ui.routeHelp;
        at(14,139);
        if(ImGui::Checkbox(text.prediction,&state.showPrediction)) {state.prediction.count=0;controls::save();}
        at(14,171);
        if(ImGui::Checkbox(text.showHud,&state.showHud)) controls::save();
        const int lang=int(state.language);
        auto tr=[&](const char* pl,const char* en,const char* ru){return lang==1?pl:lang==2?ru:en;};
        static bool editing=false,advanced=false,extraPanel=false;
        at(182,166);
        if(ImGui::Button(advanced?tr("Wróć","Back","Назад"):tr("Asysta +","Assist +","Помощь +"),{166*scale,23*scale})) advanced=!advanced;
        if(advanced) {
            at(190,138);
            if(ImGui::Button(extraPanel?"< Asysta +":"HUD / REC >",{158*scale,22*scale})) extraPanel=!extraPanel;
        }
        if(advanced && extraPanel) {
            bool changed=false;
            at(14,199);
            if(ImGui::Checkbox("Ghost Autoplay",&state.ghost)) {
                state.cue=state.ghost;
                if(state.ghost) {
                    for(auto& b:state.bindings) b.enabled=b.active=false;
                    state.retry=state.resume=state.skipDialogue=state.skipCredits=false;state.resetMode=0;
                    controls::skipFrame=controls::promptFrame=0;controls::backgroundArmed=false;controls::clearVirtualKeys();
                }
            }
            at(186,199);changed|=ImGui::Checkbox("Countdown",&state.countdown);
            at(14,224);changed|=ImGui::Checkbox("Live Stats",&state.liveStats);
            at(186,224);if(ImGui::Checkbox("Auto REC",&state.recordAuto)) {changed=true;state.recError=false;}
            at(14,249);changed|=ImGui::Checkbox("Profile kart",&state.cardProfiles);
            ImGui::BeginDisabled(state.cue || !state.knownMenu || !controls::backgroundHooksReady());
            at(186,249);ImGui::SetNextItemWidth(158*scale);
            ImGui::Combo("##restart",&state.resetMode,"Restart OFF\0Stage Restart\0" "1CC Restart\0");
            ImGui::EndDisabled();
            auto slider=[&](int y,const char* label,int& v,int a,int b){
                at(14,float(y));ImGui::SetNextItemWidth(210*scale);
                changed|=ImGui::SliderInt(label,&v,a,b,"%d",ImGuiSliderFlags_AlwaysClamp);
            };
            slider(276,"1CC HIT",state.lossLimit,1,9);slider(302,"HUD X %",state.hudX,0,100);
            slider(328,"HUD Y %",state.hudY,0,100);slider(354,"Scale %",state.hudSize,60,175);
            slider(380,"Alpha %",state.hudAlpha,15,100);
            if(changed) controls::savePlus();
        } else if(advanced) {
            auto before=std::array{state.dps,state.steady,state.zones,state.meter};
            at(14,206);ImGui::Checkbox("Boss DPS Priority",&state.dps);
            at(14,234);ImGui::Checkbox("Anti-Jitter",&state.steady);
            at(14,262);ImGui::Checkbox(tr("Safe Zone (strefy)","Safe Zone","Безопасные зоны"),&state.zones);
            at(14,290);ImGui::Checkbox(tr("Danger Meter (zagrożenie)","Danger Meter","Индикатор угрозы"),&state.meter);
            ImGui::BeginDisabled(state.cue || !state.knownMenu || !controls::backgroundHooksReady());
            if(before!=std::array{state.dps,state.steady,state.zones,state.meter}) controls::savePlus();
            at(14,318);ImGui::Checkbox("Auto Restart (Spell Practice)",&state.retry);
            at(14,346);ImGui::Checkbox("Auto Continue",&state.resume);
            ImGui::EndDisabled();
            wrap(14,378,346,state.knownMenu?tr("Continue zużywa próbę. F9 wyłącza automaty. Restart tylko na tę sesję.","Continue spends a credit. F9 stops automation. Session only.","Continue тратит попытку. F9 выключает автоматику."):tr("Nieznany układ menu gry.","Unknown menu layout.","Неизвестное меню."),dim);
        } else {

        at(14,199);
        if(ImGui::Button(editing ? tr("Wróć","Back","Назад"):tr("Trasy i strefy Extra","Extra routes & zones","Маршруты Extra"),{335*scale,21*scale})) editing=!editing;
        if(editing) {
            auto& routes=state.routes;
            help=tr("Kliknij punkty na mapie. Nagrywaj zapisuje ruch na wybranej karcie. Zakończ przyciskiem Zapisz.",
                    "Click the map to add waypoints. Record tracks the selected card. Finish with Save.",
                    "Нажмите на карту. Запись отслеживает движение на выбранной карте. Завершите сохранением.");
            at(14,225); ImGui::SetNextItemWidth(335*scale);
            ImGui::BeginDisabled(routes.recording>=0);
            if(ImGui::BeginCombo("##spell",extraProfiles[routes.editor].name.data())) {
                for(int i=0;i<int(extraProfiles.size());++i)
                    if(ImGui::Selectable(extraProfiles[i].name.data(),routes.editor==i)) routes.editor=i;
                ImGui::EndCombo();
            }
            ImGui::EndDisabled();
            auto& r=routes.cards[routes.editor];
            at(14,253); auto orig=ImGui::GetCursorScreenPos(); float zoom=scale*.405f;
            auto to=[&](Vec p){return ImVec2{orig.x+zoom*p.x,orig.y+zoom*p.y};};
            dl->AddRectFilled(orig,to({384,448}),IM_COL32(10,11,22,255),4);
            for(int y=64;y<448;y+=64) dl->AddLine(to({0,float(y)}),to({384,float(y)}),IM_COL32(50,46,74,200));
            if(ImGui::InvisibleButton("##routeMap",{384*zoom,448*zoom}) && routes.recording<0) {
                auto p=ImGui::GetIO().MousePos;
                r.add({(p.x-orig.x)/zoom,(p.y-orig.y)/zoom});
                controls::saveRoute(routes.editor);
            }
            for(size_t i=0;i<r.points.size();++i) {
                auto pt=to(r.points[i]);
                if(i) dl->AddLine(to(r.points[i-1]),pt,IM_COL32(197,152,255,190),1.4f);
                dl->AddCircle(pt,r.radius*zoom,IM_COL32(92,235,213,220),20);
                dl->AddCircleFilled(pt,2.4f*scale,i?IM_COL32(92,235,213,255):IM_COL32(255,195,90,255));
            }
            at(180,254);
            if(ImGui::Checkbox(tr("Używaj","Enable","Включить"),&r.enabled)) controls::saveRoute(routes.editor);
            at(180,284); ImGui::SetNextItemWidth(169*scale);
            if(ImGui::SliderInt("##zone",&r.radius,4,48,"R = %d px",ImGuiSliderFlags_AlwaysClamp)) controls::saveRoute(routes.editor);
            at(180,315); ImGui::Text("%zu / 32",r.points.size());
            bool rec=routes.recording>=0;
            at(180,340);
            if(ImGui::Button(rec?tr("Zapisz","Save","Сохранить"):tr("Nagrywaj","Record","Записать"),{169*scale,22*scale})) {
                if(rec) controls::saveRoute(routes.editor);
                routes.recording=rec?-1:routes.editor;
            }
            ImGui::BeginDisabled(rec || r.points.empty());
            at(180,370);
            if(ImGui::Button(tr("Cofnij punkt","Remove last","Убрать точку"),{169*scale,22*scale})) {
                r.points.pop_back(); controls::saveRoute(routes.editor);
            }
            at(180,400);
            if(ImGui::Button(tr("Wyczyść trasę","Clear path","Очистить"),{169*scale,22*scale})) {
                r.points.clear(); controls::saveRoute(routes.editor);
            }
            ImGui::EndDisabled();
        } else {
            at(14,228);
            ImGui::BeginDisabled(state.routes.recording>=0);
            if(ImGui::Button(tr("Przeładuj trasy","Reload routes","Обновить маршруты"),{176*scale,22*scale}))
                state.reloadStatus=controls::reloadRoutes()?1:-1;
            ImGui::EndDisabled();
            if(state.reloadStatus) {
                at(198,230);
                ImGui::TextColored(state.reloadStatus>0?mint:warn,"%s",state.reloadStatus>0?
                    tr("Wczytano","Loaded","Загружено"):tr("Brak lub błąd","Missing / invalid","Нет данных"));
            }
            at(14,264);
            if(!state.cue) state.ghost=false;
            if(ImGui::Checkbox(tr("Sufler kierunku","Direction hint","Подсказка движения"),&state.cue) && state.cue) {
                for(auto& b:state.bindings) b.enabled=b.active=false;
                state.retry=state.resume=false;controls::promptFrame=0;state.skipDialogue=state.skipCredits=false;state.cueTime=0;
                controls::skipFrame=0;controls::backgroundArmed=false;controls::clearVirtualKeys();
            }
            explain(tr("Tylko wskazówka ruchu. Kółko oznacza stój. Wyłącza automaty i pomijanie.",
                       "Arrow only. A ring means stay. Disables automation and skipping.",
                       "Только стрелка. Круг означает остановку. Автоматика отключена."));
            ImGui::BeginDisabled(state.cue || !controls::backgroundHooksReady());
            at(14,295);ImGui::Checkbox(tr("Pomijaj dialogi","Skip dialogue","Пропуск диалогов"),&state.skipDialogue);
            at(14,324);ImGui::Checkbox(tr("Pomijaj zakończenie i napisy","Skip ending and credits","Пропуск финала и титров"),&state.skipCredits);
            ImGui::EndDisabled();
            wrap(14,360,346,state.cue ? tr("Sufler aktywny. F5-F8 wyłączone. F9 zatrzymuje suflera.",
                "Hint only. F5-F8 disabled. F9 stops hints.","Подсказка активна. F5-F8 отключены. F9 для остановки.") :
                tr("Przewijanie używa Ctrl i Z tylko w grze. F9 wyłącza pomijanie.",
                   "Fast-forward uses Ctrl and Z in game only. F9 stops skipping.",
                   "Перемотка через Ctrl и Z только в игре. F9 отключает пропуск."),dim);
        }
    }
    } else if(page==4) {
        help=ui.langHelp;
        constexpr const char* languages[]={"English","Polski","Русский"};
        for(int i=0;i<3;++i) {
            at(14,140+i*36.f);
            if(ImGui::RadioButton(languages[i],int(state.language)==i)) {
                state.language=i18n::valid(i);controls::save();
            }
        }
    } else {
        help=text.holdHelp;
        at(14,140); ImGui::TextUnformatted("Scarlet Assist");
        at(14,168); ImGui::TextDisabled("Touhou 6 New Classic");
        at(14,218); ImGui::Text("%s   %s",text.author,app::author);
        at(14,246); ImGui::Text("%s   %s",text.version,app::version);
        wrap(14,295,347,ui.langHelp,dim);
    }
    heading(381,106,ui.info);
    const char* levels[]={"Easy","Normal","Hard","Lunatic","Extra"};
    const char* level=state.difficulty>=0 && state.difficulty<5 ? levels[state.difficulty]:(state.lunatic ? "Lunatic":"--");
    for(int i=0;i<6;++i) {
        float y=133+24.f*i;
        at(381,y); ImGui::TextUnformatted(ui.stats[i]); at(508,y);
        if(i==0) ImGui::TextColored(mint,"%d / 128",state.power);
        if(i==1) ImGui::Text("%d",state.bombs);
        if(i==2) ImGui::Text("%d",state.bullets);
        if(i==3) ImGui::Text("%d",state.lasers);
        if(i==4) ImGui::TextUnformatted(level);
        if(i==5) wrap(508,y,721,state.pattern.empty() ? "--":state.pattern.c_str(),style.Colors[ImGuiCol_Text]);
    }
    at(381,288); ImGui::TextUnformatted(text.lastHitLabel);
    wrap(508,288,721,state.lastHit.empty() ? "--":state.lastHit.c_str(),state.lastHit.empty() ? dim:warn);
    if(ImGui::IsItemHovered()) help=text.blackBoxHelp;
    line(381,326,722,326); heading(381,336,ui.hint);
    wrap(381,360,719,help,dim);
    const char* status=state.stopped ? text.stopped:(state.ready ? text.ready:(state.status.empty()?text.starting:text.error));
    at(381,418); ImGui::TextColored(state.ready && !state.stopped && !state.saveFailed ? mint:warn,"%s",state.saveFailed ? text.saveError:status);
    if(!state.ready && !state.status.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s",state.status.c_str());
    ImGui::PopID();
    line(6,446,width-6,446);
    at(12,454); if(ImGui::Button(text.stopAll,{0,24*scale})) controls::stopAll();
    ImGui::SameLine(213*scale); ImGui::TextDisabled("%s",text.pausedHelp);
    ImGui::End();
}
bool initializationFailed=false;
bool initialize(IDXGISwapChain* chain) {
    DXGI_SWAP_CHAIN_DESC desc{}; if(FAILED(chain->GetDesc(&desc))) return false;
    DWORD pid=0; GetWindowThreadProcessId(desc.OutputWindow,&pid); if(pid!=GetCurrentProcessId()) return false;
    if(FAILED(chain->GetDevice(IID_PPV_ARGS(&device)))) return false;
    device->GetImmediateContext(&context); window=desc.OutputWindow; controls::gameWindow=window;
    IMGUI_CHECKVERSION(); ImGui::CreateContext(); auto& io=ImGui::GetIO(); io.IniFilename=nullptr; io.LogFilename=nullptr;
    wchar_t fonts[MAX_PATH]{}; GetWindowsDirectoryW(fonts,MAX_PATH);
    std::string font=(std::filesystem::path(fonts)/"Fonts"/"segoeui.ttf").string();
    static const ImWchar ranges[]={0x20,0x024f,0x0400,0x052f,0};
    io.Fonts->AddFontFromFileTTF(font.c_str(),16,nullptr,ranges);
    theme();
    if(!ImGui_ImplWin32_Init(window) || !ImGui_ImplDX11_Init(device,context)) { log("ImGui backend initialization failed"); return false; }
    SetLastError(0); originalWndProc=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(windowProc)));
    if(!originalWndProc) { log("WndProc initialization failed"); return false; }
    activeChain=chain; makeTarget(chain); log("ImGui initialized on game D3D11 swapchain"); return true;
}
HRESULT STDMETHODCALLTYPE present(IDXGISwapChain* chain,UINT interval,UINT flags) {
    {
        std::lock_guard lock(renderMutex);
        if(!(flags&DXGI_PRESENT_TEST)) {
            if(!activeChain && !initializationFailed && !initialize(chain)) { initializationFailed=true; controls::status("Panel initialization failed; restart game."); }
            if(activeChain==chain && (target || makeTarget(chain))) {
                ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
                drawDanger(); drawHitboxes(); drawPrediction(); drawCue(); drawHud(); draw(); ImGui::Render();
                ID3D11RenderTargetView* oldTargets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{}; ID3D11DepthStencilView* depth=nullptr;
                context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,oldTargets,&depth);
                context->OMSetRenderTargets(1,&target,nullptr); ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
                context->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,oldTargets,depth);
                for(auto* old:oldTargets) if(old) old->Release();
                if(depth) depth->Release();
            }
        }
    }
    return originalPresent(chain,interval,flags);
}
HRESULT STDMETHODCALLTYPE resize(IDXGISwapChain* chain,UINT count,UINT width,UINT height,DXGI_FORMAT format,UINT flags) {
    std::lock_guard lock(renderMutex);
    if(chain==activeChain && target) { target->Release(); target=nullptr; }
    return originalResize(chain,count,width,height,format,flags);
}
DWORD WINAPI engine(void*) { char name[]="scarlet_assist"; char* args[]={name}; int code=assistMain(1,args); if(!code) { std::lock_guard lock(controls::state.mutex); controls::state.stopped=true; controls::state.ready=false; } return 0; }
DWORD WINAPI bootstrap(void*) {
    try {
        if(selfModule) {
            wchar_t modPath[MAX_PATH]{};
            if(GetModuleFileNameW(selfModule,modPath,MAX_PATH)) dllDir=std::filesystem::path(modPath).parent_path();
        }
        controls::load(); log((std::string("Starting Scarlet Assist ")+app::version).c_str());
        WNDCLASSW wc{}; wc.lpfnWndProc=DefWindowProcW; wc.hInstance=GetModuleHandleW(nullptr); wc.lpszClassName=L"ScarletAssistD3DProbe";
        RegisterClassW(&wc); HWND dummy=CreateWindowW(wc.lpszClassName,L"",WS_OVERLAPPEDWINDOW,0,0,64,64,nullptr,nullptr,wc.hInstance,nullptr);
        DXGI_SWAP_CHAIN_DESC desc{}; desc.BufferCount=1; desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM; desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.OutputWindow=dummy; desc.SampleDesc.Count=1; desc.Windowed=TRUE; desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
        IDXGISwapChain* chain=nullptr; ID3D11Device* probe=nullptr; ID3D11DeviceContext* probeContext=nullptr;
        HRESULT result=D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&desc,&chain,&probe,nullptr,&probeContext);
        if(FAILED(result)) throw std::runtime_error("Cannot create D3D11 hook probe");
        auto** table=*reinterpret_cast<void***>(chain); void* presentAddress=table[8]; void* resizeAddress=table[13];
        if(MH_Initialize()!=MH_OK || MH_CreateHook(presentAddress,reinterpret_cast<void*>(&present),reinterpret_cast<void**>(&originalPresent))!=MH_OK ||
           MH_CreateHook(resizeAddress,reinterpret_cast<void*>(&resize),reinterpret_cast<void**>(&originalResize))!=MH_OK) throw std::runtime_error("Cannot prepare rendering hooks");
        probeContext->Release(); probe->Release(); chain->Release(); DestroyWindow(dummy); UnregisterClassW(wc.lpszClassName,wc.hInstance);
        if(MH_EnableHook(resizeAddress)!=MH_OK || MH_EnableHook(presentAddress)!=MH_OK) throw std::runtime_error("Cannot enable rendering hooks");
        log("D3D11 hooks enabled");
        installBackgroundInputHooks();
        HANDLE worker=CreateThread(nullptr,0,engine,nullptr,0,nullptr); if(worker) CloseHandle(worker); else controls::status("Cannot start assist thread");
    } catch(const std::exception& e) { controls::status(e.what()); log(e.what()); }
    return 0;
}
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,LPVOID) {
    if(reason==DLL_PROCESS_ATTACH) { selfModule=module; DisableThreadLibraryCalls(module); HANDLE thread=CreateThread(nullptr,0,bootstrap,nullptr,0,nullptr); if(thread) CloseHandle(thread); else return FALSE; }
    return TRUE;
}




