#pragma once
#include "blackbox.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>

template<class Require> void blackboxTests(Require require) {
    blackbox::Recorder rec;
    const std::vector<Enemy> boss{{{192,100},{},{48,48},1000,true,true,true}};
    const std::vector<Bullet> shots{{{192,350},{0,2},3,10,1,0x0080u}};
    // Ring keeps last 300 unique simulation frames and ignores duplicate polls.
    for(uint32_t f=1;f<=310;++f) {
        rec.record(f,2,122,4,128,3,0,false,{192,350},5,2.5f,1.25f,true,{0,-1},true,14,1.2f,3200,
                   "ST_ECLDATA7_SUB36_0","Laevateinn",4,"Extra",Vec{26,198},boss,shots,{});
        rec.record(f,2,122,4,128,3,0,false,{99,99},5,2.5f,1.25f,true,{1,0},false,0,0.f,9999,
                   "DUP","DUP",0,"Dup",std::nullopt,{},{},{});
    }
    require(rec.size()==blackbox::Recorder::capacity,"Blackbox ring caps at 300 unique frames");
    require(rec.atChronological(0).frame==11 && rec.latest()->frame==310 && rec.latest()->player.x==192,
            "Blackbox wraps chronologically and skips duplicate simulation frames");
    // Classify reaim bullet, laser trail, wide blade and body contact.
    auto bh=rec.classify({192,352},1.25f,{},shots,{},311,"Laevateinn",4);
    require(bh.cause=="reaim" && bh.hasDecision && bh.safeFrames==14,"Blackbox identifies re-aiming bullet hit with safeFrames");
    require(bh.format(1).find("Laevateinn")!=std::string::npos && bh.format(0).find("Reaim")!=std::string::npos,
            "Blackbox formats hit summaries in Polish and English");
    Laser blade; blade.origin={192,50}; blade.angle=1.5707963f; blade.end=blade.maxLength=400;
    blade.width=24; blade.phase=1; blade.duration=800;
    auto lh=rec.classify({192,200},1.25f,{},{},{blade},311,"Laevateinn",4);
    require(lh.cause=="blade","Blackbox identifies wide rotating blade hit");
    auto eh=rec.classify({192,105},1.25f,boss,{},{},311,"",0);
    require(eh.cause=="body","Blackbox identifies enemy body contact hit");
    // Flush writes trace-compatible output and prunes old files beyond maxFiles.
    auto dir=std::filesystem::temp_directory_path()/("scarlet-bb-test-"+std::to_string(GetCurrentProcessId()));
    std::error_code ec;
    std::filesystem::remove_all(dir,ec);
    std::filesystem::create_directories(dir,ec);
    for(int i=0;i<3;++i) {
        std::ofstream old(dir/("death_20200101_00000"+std::to_string(i)+"_000.txt"));
        old<<"old\n";
    }
    auto written=rec.flush(dir,"Scarlet Assist test",lh,3);
    require(!written.empty() && std::filesystem::exists(written),"Blackbox flushes death recording to disk");
    std::ifstream in(written);
    std::ostringstream ss; ss<<in.rdbuf();
    std::string content=ss.str();
    require(content.find("# HIT cause=blade")!=std::string::npos &&
            content.find("\nT 310 ")!=std::string::npos &&
            content.find("\nD 1 Extra ")!=std::string::npos &&
            content.find("\nB 192 350 ")!=std::string::npos,
            "Blackbox dump contains hit header, frame, decision and bullet records");
    size_t kept=0;
    for(const auto& e:std::filesystem::directory_iterator(dir,ec))
        if(e.path().filename().string().starts_with("death_")) ++kept;
    require(kept==3,"Blackbox retains only the newest maxFiles recordings");
    std::filesystem::remove_all(dir,ec);
}
