#pragma once
#include "studio_board.hpp"

namespace clip {
namespace fs=std::filesystem;
inline fs::path encoder() {
    wchar_t exe[32768]{};
    if(GetModuleFileNameW(nullptr,exe,32768)) {
        auto adjacent=fs::path(exe).parent_path()/L"ffmpeg.exe";
        if(fs::is_regular_file(adjacent)) return adjacent;
    }
    wchar_t value[32768]{};
    if(!GetEnvironmentVariableW(L"PATH",value,32768)) return {};
    std::wistringstream paths(value);
    std::wstring name;
    while(std::getline(paths,name,L';')) {
        if(name.size()>=2 && name.front()=='"' && name.back()=='"') name=name.substr(1,name.size()-2);
        fs::path dir(name);
        std::error_code ec;
        if(dir.is_absolute() && fs::is_regular_file(dir/L"ffmpeg.exe",ec)) return dir/L"ffmpeg.exe";
    }
    return {};
}
// Offscreen drawing only. The encoder receives exactly these pixels, never the desktop or game audio.
class Surface {
    HDC dc=CreateCompatibleDC(nullptr);
    HBITMAP image=nullptr;
    HGDIOBJ original=nullptr;
    static COLORREF rgb(ImU32 c){return RGB(c&255,(c>>8)&255,(c>>16)&255);}
    static int px(float x){return int(std::clamp(x,-5000.f,5000.f));}
public:
    static constexpr int width=384,height=496;
    void* bits=nullptr;
    Surface(){
        BITMAPINFO info{};
        auto& b=info.bmiHeader; b.biSize=sizeof(b); b.biWidth=width; b.biHeight=-height;
        b.biPlanes=1; b.biBitCount=32; b.biCompression=BI_RGB;
        if(dc) image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!image) {if(dc) DeleteDC(dc); throw std::runtime_error("Nie można przygotować obrazu.");}
        original=SelectObject(dc,image);
        SetBkMode(dc,TRANSPARENT);
        SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
        SelectObject(dc,GetStockObject(DC_PEN));
    }
    ~Surface(){SelectObject(dc,original);DeleteObject(image);DeleteDC(dc);}
    void rect(Vec a,Vec b,ImU32 c) {
        RECT r{px(a.x),px(a.y),px(b.x),px(b.y)};
        SetDCBrushColor(dc,rgb(c)); FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    }
    void circle(Vec p,float r,ImU32 c,bool filled=true) {
        SetDCPenColor(dc,rgb(c));SetDCBrushColor(dc,rgb(c));
        SelectObject(dc,GetStockObject(filled?DC_BRUSH:HOLLOW_BRUSH));
        Ellipse(dc,px(p.x-r),px(p.y-r),px(p.x+r+1),px(p.y+r+1));
    }
    void line(Vec a,Vec b,ImU32 c,float w=1) {
        HPEN pen=w>1?CreatePen(PS_SOLID,px(w),rgb(c)):nullptr;
        if(pen) SelectObject(dc,pen);
        else SetDCPenColor(dc,rgb(c));
        MoveToEx(dc,px(a.x),px(a.y),nullptr); LineTo(dc,px(b.x),px(b.y));
        if(pen){SelectObject(dc,GetStockObject(DC_PEN));DeleteObject(pen);}
    }
    void text(Vec p,const char* s,ImU32 c) {
        SetTextColor(dc,rgb(c)); TextOutA(dc,px(p.x),px(p.y),s,int(std::strlen(s)));
    }
    void hud(int f,int stage,uint32_t m) {
        rect({0,448},{width,height},IM_COL32(27,25,48,255));
        char label[80];
        std::snprintf(label,sizeof(label),"SCARLET    STAGE %d    %s    f %d",stage,replay::formatClock(f).c_str(),f);
        text({8,452},label,board::white);
        constexpr const char* names[]={"UP","DOWN","LEFT","RIGHT","Z","X","SHIFT"};
        for(int i=0;i<7;++i) {
            float x=8+i*53.f; bool on=m&edit::lanes[i];
            rect({x,470},{x+49,491},on?board::aqua:board::lineColor);
            text({x+4,473},names[i],on?board::dark:board::white);
        }
        GdiFlush();
    }
};
struct Job {
    deck::Route a,b;
    board::Layer layer;
    edit::Keys keys;
    int start,end,stage;
    bool gif;
    fs::path dir;
    bool noPad=false;
};
class Export {
    std::jthread worker;
    std::mutex guard;
    std::string message;
    void status(std::string s) {std::lock_guard lock(guard);message=std::move(s);}
    void encode(Job& job,std::stop_token token) {
        if(job.start<0 || job.end<job.start || job.end>=int(job.keys.size())) throw std::runtime_error("Sprawdź zakres.");
        auto exe=encoder();
        if(exe.empty()) throw std::runtime_error("Brak FFmpeg. Umieść ffmpeg.exe obok Studio lub w PATH.");
        fs::create_directories(job.dir);
        auto file=job.dir/(L"Stage"+std::to_wstring(job.stage)+L"_"+std::to_wstring(job.start)+L"_"+std::to_wstring(GetTickCount64())+(job.gif?L".gif":L".mp4"));
        auto temp=file;temp+=L".partial";
        if(fs::exists(temp) || fs::exists(file)) throw std::runtime_error("Plik już istnieje.");
        std::wstring cmd=L"\""+exe.wstring()+L"\" -v error -nostdin -n -f rawvideo -pix_fmt bgra -s 384x496 -r 60 -i pipe:0 -an ";
        cmd+=job.gif ? L"-vf fps=30 -loop 0 -f gif ":L"-c:v libx264 -preset veryfast -pix_fmt yuv420p -movflags +faststart -f mp4 ";
        cmd+=L"\""+temp.wstring()+L"\"";
        Surface canvas;
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        Handle input(nullptr),output(nullptr);
        if(!CreatePipe(&input.value,&output.value,&sa,0) || !SetHandleInformation(output.value,HANDLE_FLAG_INHERIT,0))
            throw std::runtime_error("Błąd połączenia z FFmpeg.");
        Handle nullFile(CreateFileW(L"NUL",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr));
        STARTUPINFOW si{}; si.cb=sizeof(si); si.dwFlags=STARTF_USESTDHANDLES;
        si.hStdInput=input.value;si.hStdOutput=si.hStdError=nullFile.value;
        PROCESS_INFORMATION pi{};
        if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi))
            throw std::runtime_error("Nie można uruchomić FFmpeg.");
        Handle process(pi.hProcess);CloseHandle(pi.hThread);
        CloseHandle(input.value);input.value=nullptr;
        bool ok=true;
        int deaths=0,bombs=0,shoot=0;bool dead=false;
        for(int i=job.start;i<=job.end && !token.stop_requested();++i) {
            board::playback(canvas,job.a,job.b,i,job.layer);
            canvas.hud(i,job.stage,job.keys.at(i));
            if(job.noPad) {
                canvas.rect({0,448},{384,496},board::dark);
                auto text="REC   Stage "+std::to_string(job.stage)+"    f "+std::to_string(i-job.a.tape.offset);
                canvas.text({10,461},text.c_str(),board::white); GdiFlush();
            }
            auto fr=job.a.tape.get(i);
            if(fr) {deaths+=fr->playerState==2 && !dead;dead=fr->playerState==2;}
            auto key=job.keys.at(i);
            shoot+=bool(key&replay::kShot);
            bombs+=bool(key&replay::kBomb) && (!i || !(job.keys[i-1]&replay::kBomb));
            char stats[100];
            if(job.noPad) std::snprintf(stats,sizeof stats,"HIT %d   BULLETS %d",deaths,fr?int(fr->bullets.size()):0);
            else std::snprintf(stats,sizeof stats,"HIT %s   X %d   Z %d%%",fr?std::to_string(deaths).c_str():"--",bombs,int(100.*shoot/(i-job.start+1)));
            canvas.rect({190,448},{384,469},board::dark);canvas.text({194,452},stats,board::gold);GdiFlush();
            DWORD n=0;
            constexpr DWORD size=Surface::width*Surface::height*4;
            if(!WriteFile(output.value,canvas.bits,size,&n,nullptr) || n!=size){ok=false;break;}
            done=i-job.start+1;
        }
        CloseHandle(output.value); output.value=nullptr;
        if(WaitForSingleObject(process.value,30000)!=WAIT_OBJECT_0) {
            TerminateProcess(process.value,1); WaitForSingleObject(process.value,2000); ok=false;
        }
        DWORD result=1;GetExitCodeProcess(process.value,&result);
        if(!ok || result || token.stop_requested() || !fs::exists(temp) || !fs::file_size(temp)) {
            DeleteFileW(temp.c_str());
            throw std::runtime_error(token.stop_requested()?"Eksport anulowany.":"Błąd FFmpeg. Sprawdź miejsce i obsługę GIF / libx264.");
        }
        if(!MoveFileW(temp.c_str(),file.c_str())) throw std::runtime_error("Błąd nazwy klipu.");
        auto u=file.u8string(); status(std::string(u.begin(),u.end()));
        success=true;
    }
public:
    int total=0;
    std::atomic_int done{0};
    std::atomic_bool busy{false},success{false};
    std::string info(){std::lock_guard lock(guard);return message;}
    void cancel(){if(worker.joinable())worker.request_stop();}
    void wait(){if(worker.joinable())worker.join();}
    ~Export(){cancel();wait();}
    void start(Job job) {
        if(busy) return;
        wait(); total=job.end-job.start+1;done=0;success=false;busy=true;status("Eksport...");
        try {worker=std::jthread([this,j=std::move(job)](std::stop_token token) mutable {
            try {encode(j,token);} catch(const std::exception& e){status(e.what());}
            busy=false;
        });} catch(...) {busy=false;status("Brak zasobów do eksportu.");throw;}
    }
};
} // namespace clip
