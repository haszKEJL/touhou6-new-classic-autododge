#pragma once
#include <windows.h>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <condition_variable>
#include <thread>
#include <mutex>

// A session counts only observed autoplay combat. An observed hit is attributed
// to the immediately preceding combat frame even if the game has disabled input.
namespace session_stats {
struct Mode {uint64_t observed=0,missed=0,hits=0;};
struct Meter {
    std::array<Mode,3> rows{};
    int previous=-1;
    uint32_t last=0;
    bool started=false;
    void sample(uint32_t frame,int mode,bool fight,bool hit) {
        if(hit && previous>=0 && frame>=last && frame-last<=4) ++rows[previous].hits;
        if(!fight || hit || mode<0 || mode>=int(rows.size())) {previous=-1;return;}
        if(started && frame==last) return;
        auto& m=rows[mode];++m.observed;
        if(previous==mode && frame>last && frame-last<=600) m.missed+=frame-last-1;
        started=true;last=frame;previous=mode;
    }
    bool read(const std::filesystem::path& file) {
        std::ifstream in(file);
        std::string id;decltype(rows) next{};
        if(!(in>>id) || id!="AP1") return false;
        for(auto& row:next) if(!(in>>row.observed>>row.missed>>row.hits)) return false;
        rows=next;return true;
    }
};
// Keep file access off the game input loop.
class Writer {
    std::mutex guard;
    std::condition_variable cv;
    Meter pending{};
    bool changed=false,stop=false;
    std::jthread worker;
public:
    explicit Writer(std::filesystem::path dir):worker([this,dir]{
        try {
            std::filesystem::create_directories(dir);
            auto temp=dir/("autoplay_"+std::to_string(GetCurrentProcessId())+".tmp");
            auto file=dir/L"autoplay.txt";
            for(;;) {
                std::unique_lock lock(guard);
                cv.wait(lock,[&]{return stop || changed;});
                if(!changed && stop) return;
                auto m=pending;changed=false;lock.unlock();
                std::ofstream out(temp);
                out<<"AP1\n";
                for(auto& s:m.rows) out<<s.observed<<" "<<s.missed<<" "<<s.hits<<"\n";
                out.close();
                if(out) MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING);
            }
        } catch(...) {} // Diagnostics must not interrupt gameplay.
    }) {}
    void publish(const Meter& m) {
        {std::lock_guard lock(guard);pending=m;changed=true;}
        cv.notify_one();
    }
    ~Writer(){
        {std::lock_guard lock(guard);stop=true;}
        cv.notify_one();
    }
};
}
