#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <objidl.h>
#include <gdiplus.h>
#include <d3d11.h>
#include <dxgi.h>
#include <filesystem>
#include <string>
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "studio_ui.hpp"
#include "studio_window.hpp"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);

namespace {
studio::AppState* activeStudio=nullptr;
WINDOWPLACEMENT saved{};
ID3D11Device* gDevice=nullptr;
ID3D11DeviceContext* gContext=nullptr;
IDXGISwapChain* gSwapChain=nullptr;
ID3D11RenderTargetView* gRtv=nullptr;

void cleanupTarget() { if(gRtv) { gRtv->Release(); gRtv=nullptr; } }
void createTarget() {
    ID3D11Texture2D* back=nullptr;
    if(SUCCEEDED(gSwapChain->GetBuffer(0,IID_PPV_ARGS(&back)))) {
        gDevice->CreateRenderTargetView(back,nullptr,&gRtv);
        back->Release();
    }
}
bool createDevice(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount=2;
    sd.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow=hwnd;
    sd.SampleDesc.Count=1;
    sd.Windowed=TRUE;
    sd.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL level{};
    const D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL_11_0,D3D_FEATURE_LEVEL_10_0};
    HRESULT hr=D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,levels,2,
                                             D3D11_SDK_VERSION,&sd,&gSwapChain,&gDevice,&level,&gContext);
    if(FAILED(hr)) {
        hr=D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,levels,2,
                                         D3D11_SDK_VERSION,&sd,&gSwapChain,&gDevice,&level,&gContext);
    }
    if(FAILED(hr)) return false;
    createTarget();
    return true;
}
void cleanupDevice() {
    cleanupTarget();
    if(gSwapChain) { gSwapChain->Release(); gSwapChain=nullptr; }
    if(gContext) { gContext->Release(); gContext=nullptr; }
    if(gDevice) { gDevice->Release(); gDevice=nullptr; }
}
std::filesystem::path pickOpenFile(HWND owner,const wchar_t* filter,const wchar_t* title) {
    wchar_t buf[MAX_PATH]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize=sizeof(ofn);
    ofn.hwndOwner=owner;
    ofn.lpstrFilter=filter;
    auto captures=build_guard::defaultStateFolder()/L"ReplayEdit"/L"Recordings";
    std::error_code ec;
    auto patterns=build_guard::defaultStateFolder()/L"ReplayEdit"/L"Scenarios";
    if(std::wcsstr(filter,L".scn") && std::filesystem::is_directory(patterns,ec))
        ofn.lpstrInitialDir=patterns.c_str();
    if(std::wcsstr(filter,L".srec") && std::filesystem::is_directory(captures,ec))
        ofn.lpstrInitialDir=captures.c_str();
    ofn.lpstrFile=buf;
    ofn.nMaxFile=MAX_PATH;
    ofn.lpstrTitle=title;
    ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&ofn) ? std::filesystem::path(buf):std::filesystem::path{};
}
std::filesystem::path pickSaveFile(HWND owner,const wchar_t* defaultName,const wchar_t* title) {
    wchar_t buf[MAX_PATH]{};
    if(defaultName) wcsncpy(buf,defaultName,MAX_PATH-1);
    OPENFILENAMEW ofn{};
    ofn.lStructSize=sizeof(ofn);
    ofn.hwndOwner=owner;
    ofn.lpstrFilter=L"Text report (*.txt)\0*.txt\0All files\0*.*\0";
    ofn.lpstrFile=buf;
    ofn.nMaxFile=MAX_PATH;
    ofn.lpstrTitle=title;
    ofn.lpstrDefExt=L"txt";
    ofn.Flags=OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR;
    return GetSaveFileNameW(&ofn) ? std::filesystem::path(buf):std::filesystem::path{};
}
LRESULT WINAPI wndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_DROPFILES) {
        auto drop=reinterpret_cast<HDROP>(wp);
        for(UINT i=0;activeStudio && i<std::min(32u,DragQueryFileW(drop,0xffffffff,nullptr,0));++i) {
            wchar_t name[32768]{};
            if(DragQueryFileW(drop,i,name,32768)) activeStudio->drops.emplace_back(name);
        }
        DragFinish(drop);return 0;
    }
    if(ImGui_ImplWin32_WndProcHandler(hwnd,msg,wp,lp)) return true;
    if(msg==WM_GETMINMAXINFO) {
        auto* limits=reinterpret_cast<MINMAXINFO*>(lp);
        limits->ptMinTrackSize={std::min<LONG>(1160,GetSystemMetrics(SM_CXSCREEN)),std::min<LONG>(680,GetSystemMetrics(SM_CYSCREEN))};
        return 0;
    }
    if(msg==WM_SIZE && gDevice && wp!=SIZE_MINIMIZED) {
        cleanupTarget();
        gSwapChain->ResizeBuffers(0,LOWORD(lp),HIWORD(lp),DXGI_FORMAT_UNKNOWN,0);
        createTarget();
        return 0;
    }
    if(msg==WM_KILLFOCUS && activeStudio && activeStudio->player.take && activeStudio->replayA)
        activeStudio->player.endTake(*activeStudio->replayA,activeStudio->other());
    if(msg==WM_CLOSE && activeStudio) {
        if((activeStudio->player.doc.unsaved || activeStudio->player.take) && !activeStudio->confirmDiscard()) return 0;
        if((activeStudio->clip.busy || activeStudio->live.running || activeStudio->training.live || activeStudio->tasJob.live || activeStudio->routeTuner.live || activeStudio->comparison.live) &&
           MessageBoxW(hwnd,L"Zatrzymać trwające zadania i zamknąć Studio?",L"Scarlet Studio",MB_YESNO|MB_DEFBUTTON2)!=IDYES) return 0;
        studio_window::save(activeStudio->stateDir/"Studio"/"window.txt",hwnd,activeStudio->tools.full?&saved:nullptr);
    }
    if(msg==WM_KILLFOCUS && activeStudio) activeStudio->editor.running=false;
    if(msg==WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
void saveBoardPNG(studio::AppState& app) {
        auto& p=app.player;
        clip::Surface image;
        board::playback(image,p.a,p.b,p.f,app.tools.options(p));
        if(p.bot && p.predicted==p.f) for(int i=1;i<p.decision.path.count;i++)
            image.line(p.decision.path.points[i-1],p.decision.path.points[i],board::gold,2);
        image.hud(p.f,p.track().number,p.track().keys.at(p.f));
        auto dir=app.destination()/L"PNG";
        std::filesystem::create_directories(dir);
        auto file=dir/(L"S"+std::to_wstring(p.track().number)+L"_f"+std::to_wstring(p.f)+L"_"+std::to_wstring(GetTickCount64())+L".png");
        if(std::filesystem::exists(file)) throw std::runtime_error("Plik PNG już istnieje.");
        ULONG_PTR token{};Gdiplus::GdiplusStartupInput config;
        if(Gdiplus::GdiplusStartup(&token,&config,nullptr)!=Gdiplus::Ok) throw std::runtime_error("Brak GDI+.");
        bool ok=false;
        {
            Gdiplus::Bitmap bmp(384,496,384*4,PixelFormat32bppRGB,static_cast<BYTE*>(image.bits));
            UINT n=0,size=0;Gdiplus::GetImageEncodersSize(&n,&size);
            std::vector<BYTE> buffer(size);
            auto enc=reinterpret_cast<Gdiplus::ImageCodecInfo*>(buffer.data());
            if(size && Gdiplus::GetImageEncoders(n,size,enc)==Gdiplus::Ok)
                for(UINT i=0;i<n;++i) if(!wcscmp(enc[i].MimeType,L"image/png"))
                    ok=bmp.Save(file.c_str(),&enc[i].Clsid,nullptr)==Gdiplus::Ok;
        }
        Gdiplus::GdiplusShutdown(token);
        if(!ok) throw std::runtime_error("Nie można zapisać PNG.");
        p.message=studio::pathUtf8(file);
}
} // namespace

int WINAPI WinMain(HINSTANCE inst,HINSTANCE,LPSTR,int show) {
    WNDCLASSEXW wc{sizeof(wc),CS_CLASSDC,wndProc,0,0,inst,nullptr,LoadCursorW(nullptr,reinterpret_cast<LPCWSTR>(IDC_ARROW)),
                   nullptr,nullptr,L"ScarletStudioClass",nullptr};
    RegisterClassExW(&wc);
    std::wstring title=L"Scarlet Studio ";
    for(char c:app::version) if(c) title+=wchar_t(c);
    HWND hwnd=CreateWindowW(wc.lpszClassName,title.c_str(),WS_OVERLAPPEDWINDOW,
                            CW_USEDEFAULT,CW_USEDEFAULT,1280,780,nullptr,nullptr,wc.hInstance,nullptr);
    if(!hwnd || !createDevice(hwnd)) {
        cleanupDevice();
        UnregisterClassW(wc.lpszClassName,wc.hInstance);
        return 1;
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();
    io.IniFilename=nullptr;
    io.LogFilename=nullptr;
    wchar_t winDir[MAX_PATH]{};
    GetWindowsDirectoryW(winDir,MAX_PATH);
    auto fontPath=(std::filesystem::path(winDir)/"Fonts"/"segoeui.ttf").string();
    static const ImWchar ranges[]={0x20,0x024f,0x0400,0x052f,0x2190,0x2193,0};
    if(!io.Fonts->AddFontFromFileTTF(fontPath.c_str(),16.f,nullptr,ranges)) io.Fonts->AddFontDefault();
    studio::applyTheme();
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(gDevice,gContext);

    studio::AppState app;
    app.openFileDialog=[hwnd](const wchar_t* f,const wchar_t* t){ return pickOpenFile(hwnd,f,t); };
    app.saveFileDialog=[hwnd](const wchar_t* d,const wchar_t* t){ return pickSaveFile(hwnd,d,t); };
    app.confirmDiscard=[hwnd] {return MessageBoxW(hwnd,L"Porzucić niezapisane zmiany powtórki?",L"Scarlet Studio",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES;};
    app.initDefaults();
    activeStudio=&app;
    DragAcceptFiles(hwnd,TRUE);
    saved.length=sizeof(saved);
    app.fullscreen=[&](bool on) {
        if(on) {
            GetWindowPlacement(hwnd,&saved);
            MONITORINFO mi{};mi.cbSize=sizeof(mi);
            GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&mi);
            auto rc=mi.rcMonitor;
            SetWindowLongPtrW(hwnd,GWL_STYLE,WS_VISIBLE|WS_POPUP);
            SetWindowPos(hwnd,HWND_TOP,rc.left,rc.top,rc.right-rc.left,rc.bottom-rc.top,SWP_FRAMECHANGED);
        } else {
            SetWindowLongPtrW(hwnd,GWL_STYLE,WS_VISIBLE|WS_OVERLAPPEDWINDOW);
            if(saved.showCmd) SetWindowPlacement(hwnd,&saved);
            SetWindowPos(hwnd,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_FRAMECHANGED);
        }
    };
    app.snapshot=[&] { saveBoardPNG(app);    };

    if(!studio_window::restore(app.stateDir/"Studio"/"window.txt",hwnd)) ShowWindow(hwnd,show);
    UpdateWindow(hwnd);
    bool done=false;
    while(!done) {
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if(msg.message==WM_QUIT) done=true;
        }
        if(done) break;
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        studio::drawStudioWindow(app,io.DisplaySize,io.DeltaTime);
        ImGui::Render();
        const float clear[4]={0.045f,0.047f,0.075f,1.f};
        gContext->OMSetRenderTargets(1,&gRtv,nullptr);
        gContext->ClearRenderTargetView(gRtv,clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        gSwapChain->Present(1,0);
    }
    activeStudio=nullptr;
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    cleanupDevice();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName,wc.hInstance);
    return 0;
}
