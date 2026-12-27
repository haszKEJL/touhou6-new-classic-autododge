#include "studio.cpp"
#include "replay_tests.hpp"
int main() try {
    auto root=std::filesystem::absolute("build/studio3")/("media_"+std::to_string(GetTickCount64()));
    studio::AppState app;app.stateDir=root;
    auto r=edit::writeUnique(root,L"video",L".rpy",replay_test_util::makeSynthetic(
        0x0200u,0,2,3,200,0.01f,0xa3u,5,128,8,4,{{0,0,0},{100,replay::kShot,0},{1000,0,0}}));
    if(!app.loadReplayA(r))return 1;
    capture::Recent history;
    for(int i=0;i<800;++i) {
        State f;f.player={125,280};f.playerState=i==799?2:0;f.scene=2;f.radius=2;f.fast=4;f.slow=2;
        f.simulationFrame=i;f.spell=i<300||i>=750?-1:12;
        f.bullets.push_back({{192,float(i%440)},{0,1},6});history.push(std::move(f),0);
    }
    auto part=history.tailClip();
    if(part.first()!=200 || part.last()!=799 || part.frames.size()!=600)return 2;
    auto& p=app.player; auto& tape=p.tapes[5];tape.attach(part.recording());tape.offset=-part.first();
    app.tools.storeCards(root/"case.srec",tape);app.tools.load({r},{});
    if(app.tools.cardStats["Spell #12"].first!=1)return 3;
    p.rebuild(*app.replayA,nullptr);p.seek(120);
    saveBoardPNG(app);
    std::cout<<p.message<<"\n";
    app.clip.start({p.a,{},app.tools.options(p),p.track().keys,0,599,5,false,root,true});
    app.clip.wait();std::cout<<app.clip.info()<<std::endl;
    return app.clip.success?0:4;
} catch(const std::exception& e){std::cerr<<e.what();return 5;}
