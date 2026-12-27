#pragma once
#include "blackbox_player.hpp"
#include <chrono>

template<class Require> void blackboxPlayerTests(Require require) {
    blackbox::Recorder rec;
    const std::vector<Enemy> boss{{{192,80},{},{48,48},2000,true,true,true}};
    const std::vector<Bullet> shots{{{192,330},{0,3},4,10,1,0x0080u},{{180,320},{0,2},4,5,1,0}};
    for(uint32_t f=100;f<105;++f) {
        rec.record(f,2,122,4,128,3,0,false,{192,360},5.f,2.f,1.25f,true,{1,0},false,22,1.5f,2400,
                   "ST_ECLDATA7_SUB36_0","Laevateinn",4,"Extra",Vec{220,360},boss,shots,{});
    }
    auto hit=rec.classify({192,360},1.25f,boss,shots,{},105,"Laevateinn",4);
    auto dir=std::filesystem::temp_directory_path()/("scarlet-bbp-test-"+std::to_string(GetCurrentProcessId()));
    std::error_code ec;
    std::filesystem::remove_all(dir,ec);
    auto file=rec.flush(dir,"Scarlet Assist 2.8.0 auto=1 score=1 rage=1 1cc=1 human=0 fast=5.0 slow=2.0",hit,5);
    require(!file.empty(),"Blackbox player test writes fixture file");

    auto loaded=blackbox_player::loadFile(file);
    require(loaded.frames.size()==5 && loaded.hasDecisions && loaded.hit.card=="Laevateinn" && loaded.hit.phase==4,
            "Blackbox player parses header, hit metadata and 5 frames");
    require(loaded.frames[0].fast==5.f && loaded.frames[0].slow==2.f && loaded.frames[0].bullets.size()==2,
            "Blackbox player restores recorded speeds and bullets");
    require(loaded.frames[0].hasTarget && loaded.frames[0].target.x==220.f && loaded.frames[0].safeFrames==22,
            "Blackbox player restores recorded target and safeFrames");

    blackbox_player::recomputeAll(loaded,true,true,true,false);
    require(loaded.recomputed.size()==5 && loaded.recomputed.back().valid && loaded.recomputed.back().path.count>=2,
            "Blackbox player recomputes real AutoPilot routes across frames");

    auto files=blackbox_player::listBlackboxFiles(dir);
    require(files.size()==1,"Blackbox player discovers death_*.txt files");
    std::filesystem::remove_all(dir,ec);
}
