#pragma once
#include <windows.h>
#include <filesystem>
#include <algorithm>
#include <fstream>
namespace studio_window {
inline bool decode(std::istream& in,WINDOWPLACEMENT& wp) {
    LONG x=0,y=0,w=0,h=0;int zoom=0;
    if(!(in>>x>>y>>w>>h>>zoom) || w<320 || h<200 || w>32768 || h>32768 ||
       x<-65536 || x>65536 || y<-65536 || y>65536 || (zoom!=0 && zoom!=1)) return false;
    wp={};wp.length=sizeof(wp);wp.rcNormalPosition={x,y,x+w,y+h};
    wp.showCmd=zoom?SW_SHOWMAXIMIZED:SW_SHOWNORMAL;
    return true;
}
inline void save(const std::filesystem::path& file,HWND hwnd,const WINDOWPLACEMENT* normal) {
    WINDOWPLACEMENT wp{};wp.length=sizeof(wp);
    if(normal) wp=*normal;
    else if(!GetWindowPlacement(hwnd,&wp)) return;
    auto r=wp.rcNormalPosition;
    bool zoom=wp.showCmd==SW_SHOWMAXIMIZED || (wp.showCmd==SW_SHOWMINIMIZED && (wp.flags&WPF_RESTORETOMAXIMIZED));
    std::error_code ec;std::filesystem::create_directories(file.parent_path(),ec);
    std::ofstream out(file);
    out<<r.left<<" "<<r.top<<" "<<r.right-r.left<<" "<<r.bottom-r.top<<" "<<zoom;
}
inline bool restore(const std::filesystem::path& file,HWND hwnd) {
    WINDOWPLACEMENT wp{};std::ifstream in(file);
    if(!decode(in,wp)) return false;
    auto& r=wp.rcNormalPosition;
    MONITORINFO mi{};mi.cbSize=sizeof(mi);
    if(!GetMonitorInfoW(MonitorFromRect(&r,MONITOR_DEFAULTTONEAREST),&mi)) return false;
    auto m=mi.rcWork;
    // Normal window placement uses workspace coordinates.
    OffsetRect(&m,mi.rcMonitor.left-m.left,mi.rcMonitor.top-m.top);
    LONG w=std::min(m.right-m.left,std::max(1160L,r.right-r.left));
    LONG h=std::min(m.bottom-m.top,std::max(680L,r.bottom-r.top));
    LONG x=std::clamp(r.left,m.left,m.right-w),y=std::clamp(r.top,m.top,m.bottom-h);
    r={x,y,x+w,y+h};
    return SetWindowPlacement(hwnd,&wp)!=0;
}
} // namespace studio_window
