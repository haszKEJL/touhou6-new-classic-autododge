#include "studio_export.hpp"
#include "studio_training.hpp"
#include "studio_route_tuner.hpp"
#include "studio_tas.hpp"
#include "studio_compare.hpp"
#include "studio_scenario.hpp"
#include "studio_window.hpp"
#include "session_stats.hpp"
#include "studio_archive.hpp"
#include "studio_analysis.hpp"
#include "assist34.hpp"
#include "analyzer.hpp"
#include "live3.hpp"
#include "studio_plus.hpp"
#include "replay_tests.hpp"
#include <iostream>
namespace fs=std::filesystem;
int main(int argc,char** argv) try {
    int passed=0;
    auto require=[&](bool ok,const std::string& msg) { if(!ok) throw std::runtime_error(msg); ++passed; };
    auto dir=fs::absolute("build/studio3")/("test_"+std::to_string(GetCurrentProcessId())+"_"+std::to_string(GetTickCount64()));
    fs::create_directories(dir);
    using namespace replay;
    for(uint16_t ver:{0x010f,0x0200}) {
        auto bytes=replay_test_util::makeSynthetic(ver,0,2,2,1000,0,55,5,120,2,3,
            {{0,kLeft,0},{1,kRight,kLeft},{2,kLeft,kRight},{4,0x303,kLeft},{5,kBomb,0x303},{6,0,kBomb},{67,kShot,0},{180,0,kShot}});
        Source source;
        auto r=parseBytes(bytes,"fixture.rpy",&source);
        r.filePath=dir/"fixture.rpy";
        deck::Player p;p.init(r,std::move(source),nullptr,dir);
        auto& d=p.doc;
        require(d.encode(r)==bytes,"lossless");
        auto& k=p.track().keys;
        require(p.track().stats.events.size()>=1 && p.track().stats.all.actions>2,"events");
        for(auto tool:{edit::Tool::Dialogue,edit::Tool::Smooth,edit::Tool::Bomb}) d.apply(0,[&](auto& x){edit::filter(x,0,10,tool);});
        require(k[1]==kLeft && !k[4] && !k[5],"bulk edits");
        d.copy(0,0,3);d.paste(0,10);
        require(k[11]==kLeft,"paste");
        edit::Stroke move{edit::Gesture::Move,11,10,13,kLeft};
        d.apply(0,[&](auto& x){move.apply(x,21);});
        require(k[21]==kLeft && !k[11],"move");
        int a=0,b=0;
        require(d.history(false,a,b) && !k[21] && k[11]==kLeft,"undo");
        require(d.history(true,a,b) && k[21]==kLeft,"redo");
        std::strcpy(d.date,"02/29/24");std::strcpy(d.name,"STUDIO");
        auto copy=d.save(r,dir),again=d.save(r,dir);
        require(copy!=again && parseFile(again).playerName=="STUDIO","exclusive");
        require(edit::expand(parseFile(copy).stages[0])==k,"encoded keys");
        require(edit::validDate("02/29/24") && !edit::validDate("02/29/25"),"date");
        p.rebuild(r,nullptr);
        p.seek(10);p.beginTake(1);p.tick(5.1f/60,kDown|kFocus,r,nullptr);p.endTake(r,nullptr);
        require(k[10]==(kDown|kFocus) && k[14]==k[10] && k[15]!=k[14],"manual takeover");
        auto fork=p.tree.fork(d,r,5,10);
        require(fs::is_regular_file(fork),"branch save");
        p.restore(r,nullptr,nullptr);require(!p.track().keys[10],"root");
        p.restore(r,nullptr,&p.tree.nodes.back());require(p.track().keys[10]==(kDown|kFocus),"restore branch");
        for(int i=0;i<5;++i){p.seek(0);p.tempo=i;p.toggle();p.tick(.2f,0,r,nullptr);require(p.f==int(12*p.speeds[i]),"transport");}
        capture::Writer w;w.open(dir,5);
        for(int i=0;i<180;++i) {
            State s; s.simulationFrame=i;s.player={192,365};s.fast=5;s.slow=2.5f;s.radius=1.25f;s.scene=2;s.dialogue=false;
            s.spell=i<60?10:21;s.playerState=i==90?2:0;
            s.enemies={Enemy{{192,72},{},{32,32},300,true,true,true}};
            s.bullets={Bullet{{150.f+i,340},{1,0},4}};
            Laser l{};l.origin={64,90};l.phase=1;l.end=l.maxLength=180;l.width=15;l.duration=180;s.lasers={l};
            w.append(s,0);
        }
        w.finish();
        p.tapes[5].attach(capture::read(w.file,5));
        p.rebuild(r,&r);
        require(p.a.tape.cards.size()==2 && p.a.tape.cards[1].misses==1 && p.a.tape.cards[0].end==60,"card split");
        require(p.a.tape.get(42)->bullets.size()==1 && p.a.tape.get(42)->enemies[0].boss && p.a.tape.get(42)->lasers[0].width==15,"srec");
        require(std::any_of(p.events.begin(),p.events.end(),[](auto& e){return e.frame==90 && e.label=="Miss (REC)";}),"measured miss");
        require(p.a.tape.get(42) && !p.a.tape.get(-1) && !p.a.tape.get(180),"time bounds");
        require(deck::phaseJump(*p.a.tape.rec,32,1)==60 && deck::phaseJump(*p.a.tape.rec,120,-1)==60,"phase navigation");
        bool rejected=false;
        try {capture::read(w.file,3);} catch(const std::exception&){rejected=true;}
        require(rejected,"wrong stage");
        p.seek(70);p.tempo=2;p.beginTake(2);p.tick(.05f,0,r,nullptr);p.endTake(r,nullptr);
        require(!(p.track().keys[70]&kBomb) && p.f==73,"bot");
        if(argc>1 && std::string(argv[1])=="--media" && ver==0x0200) {
            clip::Export out;
            for(bool gif:{false,true}) {
                out.start({p.a,p.b,{true,true,true,true,true},p.track().keys,12,71,5,gif,dir});
                out.wait(); std::cout<<out.info()<<"\n";
                require(out.success && out.done==60,"export");
            }
        }
    }
    capture::Recent history;
    for(int i=0;i<1321;++i) {
        State f;f.simulationFrame=i;f.scene=2;f.player={float(i%280),250};
        f.bullets.push_back({{72,72},{1,1},2});
        if(i!=1201) history.push(std::move(f),2);
    }
    require(history.first()==120 && history.last()==1320 && history.frames.size()==1200,"live 20s rolling buffer");
    capture::Review review;review.freeze(history);
    review.seek(1201);
    require(review.current()->number()==1200 && review.current()->phase==2,"rewind skips missing samples");
    review.step(1); require(review.current()->number()==1202,"forward to real sample");
    review.step(-1);review.toggle();review.tick(.25f,4);
    require(review.current()->number()==1260 && review.playing,"4x buffer");
    review.tick(.25f,4);require(review.current()->number()==1320 && !review.playing,"stop at buffer end");
    State restarted;restarted.simulationFrame=5;history.push(std::move(restarted),0);
    require(history.frames.size()==1 && review.current()->number()==1320,"independent frozen history");
    auto copy=review.frozen.recording();
    capture::Track segment;segment.attach(copy);
    require(!segment.get(1201) && segment.get(1202) && segment.get(1202)->bullets.size()==1 && segment.get(1202)->extraPhase==2,"review to recording");
    review.freeze({});require(!review.active(),"back to live");
    capture::Recording hit;
    hit.hit.frame=75;
    capture::Frame fr;fr.frame=75;fr.player={192,365};fr.radius=1.25f;
    fr.bullets.push_back({{168,365},{4,0},4,0,1,0});
    fr.bullets.push_back({{190,365},{2,0},4,0,1,128});
    hit.frames.push_back(fr);
    auto h=deck::impact(hit);
    require(h.type=='B' && h.object==1 && h.matches==1 && h.flags==128 && h.speed==2,"impact bullet");
    hit.frames.front().bullets.clear();
    Laser beam{};beam.origin={170,365};beam.phase=1;beam.end=beam.maxLength=50;beam.width=20;
    hit.frames.front().lasers.push_back(beam);
    require(deck::impact(hit).type=='L',"impact beam");
    hit.frames.front().lasers.clear();
    hit.frames.front().enemies.push_back({{192,365},{},{36,36},20,true,true,true});
    require(deck::impact(hit).type=='E',"impact boss");
    require(deck::firstUnsafe(hit)==-1,"ignore manual safe0");
    hit.frames.front().autoMove=true;require(deck::firstUnsafe(hit)==0,"safe0");
    edit::Keys keys(3600);
    keys[0]=kLeft|kFocus;keys[1]=kRight|kFocus;keys[1800]=kBomb;
    edit::Analysis stats;stats.rebuild(keys,4);
    require(stats.bins.size()==2 && stats.bins.front().turns==1 && stats.all.apm()==4 && stats.all.shift==2,"APM / reversals / Shift");
    training::Batch batch;
    batch.start(16,30);batch.wait();
    auto results=batch.snapshot();
    require(batch.done==256 && results.size()==16 && results.front().runs==16 && batch.failure().empty(),"multi worker");
    auto trace=fs::path("build/laev261-live.txt");
    if(fs::is_regular_file(trace)) {
        auto r=blackbox_player::loadFile(trace);
        auto tail=training::tail(r,30);
        require(!tail.empty(),"real trace");
        capture::Track attempts;
        attempts.importRuns(std::make_shared<capture::Recording>(std::move(r)));
        require(!attempts.runs.empty() && !attempts.cards.empty(),"trace attempts");
        std::cout<<"Trace runs: "<<attempts.runs.size()<<"\n";
        for(int i=0;i<int(attempts.runs.size());++i) {
            attempts.select(i);
            auto first=attempts.rec->frames.front().frame;
            require(attempts.get(first) && attempts.get(first)->scene==2 && !attempts.get(int(first)-1),"selected attempt");
        }
        batch.start(1,30,{tail});batch.wait();
        require(batch.done==16 && batch.snapshot()[0].runs==1 && batch.failure().empty(),"tuning");
    }
    int real=0;
    for(auto path:listReplays(build_guard::detectSteamGamePath().parent_path()/L"replay")) {
        Source src;auto r=parseFile(path,&src);
        require(r.checksumValid,"real replay checksum 0x0C..0x0F");
        edit::Document d;d.init(r,std::move(src));
        std::ifstream in(path,std::ios::binary);
        std::vector<uint8_t> v((std::istreambuf_iterator<char>(in)),{});
        require(d.encode(r)==v,"real byte roundtrip");
        for(int i=0;i<int(r.stages.size());++i) {
            d.apply(i,[](auto& k){if(!k.empty()) k[k.size()/2]^=kRight;});
            auto single=parseBytes(d.encode(r,i));
            require(single.checksumValid && single.stages.size()==1 && single.stages[0].stageNumber==r.stages[i].stageNumber,"single stage");
        }
        require(parseBytes(d.encode(r)).checksumValid && parseBytes(d.encode(r)).stages.size()==r.stages.size(),"multi-stage"); ++real;
    }
    // Extra route tuner on synthetic Laevateinn .srec segment.
    capture::Recording extraRec;
    for(int i=0;i<120;++i) {
        capture::Frame fr; fr.frame=uint32_t(i); fr.scene=2; fr.spell=122; fr.spellKey="ST_ECLDATA7_SUB36_0";
        fr.fast=4; fr.slow=2; fr.radius=1.25f; fr.player={192,360};
        fr.enemies={Enemy{{192,80},{},{40,40},2000,true,true,true}};
        fr.bullets={blackbox::CompactBullet{{192,260},{0,2},6,i,1,0}};
        extraRec.frames.push_back(fr);
    }
    auto segs=route_tuner::extractCardSegments(extraRec,"ST_ECLDATA7_SUB36_0");
    require(segs.size()==1 && segs[0].size()==120,"route tuner extract segments");
    auto routeRep=route_tuner::analyzeSegments(4,segs);
    require(routeRep.valid && !routeRep.waypoints.empty() && routeRep.radius>=12 && routeRep.radius<=24,"route tuner waypoints");
    const auto iniFile=dir/"route_test.ini";
    route_tuner::saveToIni(iniFile,routeRep);
    wchar_t iniBuf[512]{};
    GetPrivateProfileStringW(L"Extra",L"Route4",L"",iniBuf,512,iniFile.c_str());
    require(std::wstring(iniBuf).starts_with(L"1 "),"route tuner saved to INI format");
    // TAS Optimizer: never degrades below baseline, escapes lethal bullet column.
    training::Sample tasFrames;
    edit::Keys badKeys(60,replay::kUp);
    for(int i=0;i<60;++i) {
        capture::Frame fr; fr.frame=uint32_t(i); fr.scene=2; fr.fast=4; fr.slow=2; fr.radius=1.5f; fr.player={192,360};
        fr.enemies={Enemy{{192,120},{},{48,48},2000,true,true,true}};
        fr.bullets={blackbox::CompactBullet{{192,float(220+i*3)},{0,3},8,i,1,0}};
        tasFrames.push_back(fr);
    }
    auto tasSafe=tas::optimize(tasFrames,{192,360},badKeys,0,0,{tas::Goal::Safety,25,2.0f});
    require(tasSafe.valid && tasSafe.improved && tasSafe.best.survived && !tasSafe.baseline.survived,"tas safety escapes lethal bullet");
    auto tasFast=tas::optimize(tasFrames,{192,360},badKeys,0,0,{tas::Goal::Speed,25,1.0f});
    require(tasFast.valid && tasFast.best.score>=tasFast.baseline.score && tasFast.best.survived,"tas speed survives and keeps shot");
    training::Sample longRun;
    for(int i=0;i<720;++i) {
        capture::Frame f;f.frame=1+i;f.scene=2;f.fast=4;f.slow=2;f.radius=1.25f;f.player={192,360};
        f.bullets.push_back({{192,280.f+1.5f*i},{0,1.5f},3,i,1,0});longRun.push_back(f);
    }
    edit::Keys full(720,kShot);full[704]|=kBomb|kSkip;
    tas::Options testOpt;testOpt.iterations=10;testOpt.threads=1;
    auto single=tas::optimize(longRun,{192,360},full,1,100,testOpt);
    testOpt.threads=4;
    tas::Job tj;tj.start(longRun,{192,360},full,1,100,testOpt);tj.wait();auto multiple=tj.snapshot();
    require(multiple && multiple->valid && multiple->workers==4 && multiple->endFrame==819,"TAS whole 720");
    require(single.bestKeys==multiple->bestKeys && single.history==multiple->history,"same seed same path on 1 / 4 threads");
    require(multiple->bestPath.size()==721 && multiple->originalPath.size()<721 && multiple->best.survived,"TAS path ends on hit");
    require((multiple->bestKeys[704]&(kBomb|kSkip))==(kBomb|kSkip),"TAS preserves special keys");
    std::stop_source stop;stop.request_stop();
    require(!tas::optimize(longRun,{192,360},full,0,0,testOpt,nullptr,stop.get_token()).valid,"TAS cancellation");
    struct SampleCanvas {
        std::vector<std::pair<Vec,Vec>> lines;
        void line(Vec a,Vec b,ImU32,float){lines.emplace_back(a,b);}
    };
    capture::Frame forecastFrame;
    forecastFrame.bullets.push_back({{50,20},{2,3},3,0,1,0});
    Laser warning;warning.origin={100,150};warning.angle=.5f;warning.turn=.01f;
    warning.end=warning.maxLength=200;warning.phase=0;warning.startTime=20;warning.duration=90;
    forecastFrame.lasers.push_back(warning);
    for(int h:{0,10,30,60}) {
        SampleCanvas cv;board::forecast(cv,forecastFrame,h);
        require(!h?cv.lines.empty():(cv.lines[0].second.x==50+h*2 && cv.lines[0].second.y==20+h*3 &&
                (h==10 ? cv.lines.size()==2 : cv.lines.size()>2 && std::abs(cv.lines[2].second.x-laserSegment(warning,20).second.x)<.001f)),
                "prediction and laser warning horizon");
    }
    scenario::Editor sandbox;
    auto& pat=sandbox.pattern;pat.validate();
    require(pat.at(0).bullets.size()==20 && pat.at(40).bullets.size()>20 && pat.at(40).bullets.size()<=40 && pat.at(0).enemies[0].boss,"boss and waves");
    require(pat.at(99).lasers.empty() && pat.at(100).lasers[0].phase==0 && pat.at(150).lasers[0].phase==1 &&
            pat.at(300).lasers.empty() && pat.at(149).lasers[0].angle<pat.at(150).lasers[0].angle,"rotating laser timing");
    auto scn=pat.save(dir);
    require(scenario::Pattern::load(scn).encode()==pat.encode() && pat.save(dir)!=scn,"SCN round-trip and safe copies");
    bool badFile=false;
    try {auto file=edit::writeUnique(dir,L"bad",L".scn",{'x'});scenario::Pattern::load(file);}
    catch(...){badFile=true;}
    require(badFile,"malformed SCN");
    pat.parts.clear();pat.enabled=false;pat.length=60;sandbox.start(false);sandbox.step(kLeft|kFocus);
    require(sandbox.pos.x==190 && sandbox.running,"manual focus");
    while(sandbox.running) sandbox.step(kRight);
    require(sandbox.finished && sandbox.cursor==59 && !sandbox.hit,"manual practice complete");
    sandbox.start(true);while(sandbox.running) sandbox.step(0);
    require(sandbox.finished && !sandbox.hit,"bot practice complete");
    scenario::Source wall;wall.pos=pat.spawn;pat.parts.push_back(wall);sandbox.start(false);sandbox.step(0);
    require(sandbox.hit && !sandbox.running && sandbox.cursor==0,"practice hit detection");
    auto common=longRun;common.resize(150);common[75].dialogue=true;
    auto cmp=compare_engines::compare(common);
    require(cmp.pairs==2 && cmp.frames==149 && cmp.older.safe>0 && cmp.current.safe>0,"same segments and reset across gaps");
    if(argc>1 && std::string(argv[1])!="--media") {
        compare_engines::Job pair;pair.start(capture::openRecording(argv[1]));pair.worker.join();
        require(!pair.live && pair.error.empty() && pair.result.pairs,"two engine versions on user trace");
        auto& res=pair.result;
        std::cout<<"Compared "<<res.pairs<<" segments, "<<res.frames<<" frames. 2.6.0 "<<res.older.passed<<" passed, "
                 <<res.older.safe<<" safe. 3.0.0 "<<res.current.passed<<" passed, "<<res.current.safe<<" safe.\n";
    }
    {
        assist34::Menu m;
        require(!m.step({1,1,35,0},100) && !m.step({1,1,47,0},300),"never accept return or save");
        require(m.step({1,1,48,2},320)==2 && !m.step({1,1,60,2},500),"one retry pulse");
        require(!m.step({2,2,2,0},510) && !m.step({2,2,22,0},830) && m.step({2,2,31,0},1010)==4,"move off default no");
        require(!m.step({2,2,59,0},1400) && !m.step({2,1,1,0},1440) && m.step({2,1,11,0},1610)==2,"only confirm yes after change");
        require(!m.step({},1800) && !m.step({2,4,50,0},2100),"cancel at scene change");
        State s;s.fast=4;s.slow=2;s.radius=1.25f;s.player={192,384};s.scene=2;s.active=true;s.dialogue=false;s.power=128;
        assist34::Map map;map.sample(s,true,100);
        require(map.risk==0 && map.cells[10],"clear zone");
        s.bullets.push_back({{192,384},{0,1},4,5,1,0});
        map.sample(s,true,150);
        require(map.risk>.9f && !map.cells[16*16+8],"immediate impact");
        s.bullets.clear();s.enemies.push_back({{270,90},{1,0},{42,42},1200,true,true,true});
        AutoPilot ap;ap.bossPriority=ap.steady=true;
        ap.decide(s,{},1,false,false,false,false);
        require(ap.intent.target && ap.intent.target->x==275,"lead boss lane");
        s.enemies.front().p.x=189;
        ap.decide(s,{},2,false,false,false,false);
        require(ap.intent.target && ap.intent.target->x==192,"anti-jitter dead band");
        scenario::Editor e;e.pattern.spawn=e.pattern.boss;e.retry=true;e.start(false);e.step(0);
        require(e.running && e.cursor==0 && e.retries==1,"training restart");
        deck::Player player;player.doc.tracks.emplace_back();player.track().keys.assign(60,kShot);
        auto rec=std::make_shared<capture::Recording>();
        for(int i=0;i<60;i++) {
            capture::Frame f;f.player={192,384};f.frame=i;f.scene=2;f.radius=1.25f;f.fast=4;f.slow=2;
            f.enemies.push_back({{i<30?192.f:280.f,80},{},{42,42},200,true,true,true});
            f.bullets.push_back({{192,304.f+2*i},{0,2},3,i,1,0});
            rec->frames.push_back(f);
        }
        player.a.tape.attach(rec);player.a.rebuild(player.track().keys,0);
        live3::Restart restart;
        require(!restart.step(true,true,false,2,100) && restart.step(true,true,false,2,200)==8,"1cc threshold");
        require(!restart.step(true,false,true,2,260) && restart.step(true,false,true,2,640)==16,"pause then R");
        require(!restart.step(false,false,true,2,660) && !restart.phase,"cancel restart");
        live3::Stats meter;
        s.simulationFrame=1;s.bullets.push_back({{192,350},{0,2},4,10,1,0});
        meter.update(s,true,true);require(meter.eta>0 && meter.eta<20,"countdown");
        s.simulationFrame++;s.playerState=2;meter.update(s,false,false);meter.update(s,false,false);
        require(meter.hits==1,"unique deaths");
        s.playerState=0;s.spell=33;s.bullets.clear();
        live3::Session live;
        for(int i=1;i<=70;i++){s.simulationFrame=i;live.record(dir/"Auto",s,3,true,0);}
        s.spell=34;++s.simulationFrame;live.record(dir/"Auto",s,3,true,0);live.close();
        analyzer::Atlas atlas;atlas.scan(dir/"Auto");
        require(!live.failed && atlas.files==2 && atlas.cards.size()==2 && atlas.save(dir/"tmp.ini")==1,"split and profiles");
        require(analyzer::branches(player.a,10,20).size()==17,"decision tree");
        require(analyzer::lead(player.a,37,51)>=0,"reaction analyzer");
        analyzer::Batch batch;
        batch.run(player.a,player.track().keys,0,59);
        require(batch.fixed==1 && batch.after==0 && batch.before>0,"batch repair");
        {
            auto two=std::make_shared<capture::Recording>(*rec);
            for(int i=60;i<120;++i) {
                auto f=rec->frames[i-60];f.frame=i;
                f.bullets.clear();
                if(i==100) for(int x=8;x<=376;x+=8) f.bullets.push_back({{float(x),384.f},{},4,10,1,0});
                two->frames.push_back(f);
            }
            deck::Route r;r.tape.attach(two);edit::Keys keys(120,replay::kShot);r.rebuild(keys,0);
            batch.run(r,keys,0,119);
            require(batch.before>1 && batch.after<batch.before && batch.fixed>0,"two collision windows");
        }
        auto fire=analysis34::fire(player,0,59);
        require(fire.aligned==30 && fire.off==30 && fire.first==30,"on-target seconds and position loss");
        auto paths=analysis34::escapes(player.a.tape,10,{192,384},30);
        require(paths.size()==5 && paths[0].safe==30 && paths[0].margin>0,"escape ranking");
        auto hit=analysis34::contact(player,40);require(hit>=36 && hit<=41,"contact near selected frame");
        auto [lo,hi]=analysis34::repairRange(player,hit);
        auto rep=tas::optimize(training::Sample(rec->frames.begin()+lo,rec->frames.begin()+hi+1),{192,384},
          edit::Keys(hi-lo+1,kShot),0,lo,{tas::Goal::Safety,10,2});
        require(rep.improved && !rep.baseline.survived && rep.best.survived,"repair a simulated collision");
        std::cout<<"Repair f"<<hit<<" : "<<rep.baseline.frames<<" -> "<<rep.best.frames<<"/"<<rep.best.total<<" safe frames.\n";
    }
    session_stats::Meter meter;
    meter.sample(10,0,true,false);meter.sample(10,0,true,false);meter.sample(13,0,true,false);
    meter.sample(14,1,true,false);meter.sample(15,2,true,false);
    meter.sample(16,2,false,true);meter.sample(16,2,false,true);
    meter.sample(20,2,true,false);meter.sample(100,2,false,false);meter.sample(120,2,true,false);
    require(meter.rows[0].observed==2 && meter.rows[0].missed==2 && meter.rows[1].observed==1 &&
            meter.rows[2].hits==1 && meter.rows[2].missed==0 && meter.rows[2].observed==3,"session measurement, gaps, hits and pause");
    {session_stats::Writer writer(dir/"meter");writer.publish(meter);}
    session_stats::Meter savedSession;
    require(savedSession.read(dir/"meter"/"autoplay.txt") && savedSession.rows[2].hits==1,"session round trip");
    WINDOWPLACEMENT wp{};
    std::istringstream good("-1270 40 1220 720 1"),bad("-188 0 0 720 1");
    require(studio_window::decode(good,wp) && wp.rcNormalPosition.right==-50 && wp.showCmd==SW_SHOWMAXIMIZED &&
            !studio_window::decode(bad,wp),"window placement and bad input");
    plus::Tools library;library.root=dir/"Studio";
    for(int i=1;i<=6;++i) {
        capture::Writer writer;writer.open(dir/"ReplayEdit"/"Recordings",i);
        for(int j=0;j<20;++j) {
            State f;f.simulationFrame=j;f.player={192,365};f.fast=4;f.slow=2;f.radius=1.25f;f.scene=2;f.dialogue=false;
            if(j>=3 && j<=16) {f.spell=i+10;f.spellKey="ST_ECLDATA"+std::to_string(i)+"_SUB14_0";}
            if(i==6 && j==7) f.playerState=2;
            writer.append(f,0);
        }
        writer.finish();
        auto rec=capture::openRecording(writer.file);auto cards=capture::analyze(*rec);
        require(cards.size()==3 && cards[1].name.starts_with("Stage "+std::to_string(i)+" / #") &&
                cards[1].start==3 && !cards[1].partial && cards[1].end==17 && cards[0].partial,"story spell boundaries");
    }
    library.load({},{});library.load({},{});
    require(library.skippedCaptures==0 && library.cardStats.size()==6 &&
        library.cardStats.at("Stage 6 / #16 / SUB14_0")==std::make_pair(0,1),"index all stages once, exclude partial");
    best_runs::Archive archive;
    auto game=dir/"game",archiveDir=dir/"Archive";
    auto sampleReplay=[&](unsigned score){return replay_test_util::makeSynthetic(0x0200,0,0,3,score,0,55,5,120,2,3,
        {{0,kLeft,0},{1,kRight,kLeft},{2,kLeft,kRight},{180,0,kShot}});};
    edit::writeUnique(game,L"a",L".rpy",sampleReplay(100));
    auto winner=sampleReplay(200);edit::writeUnique(game,L"b",L".rpy",winner);
    auto invalid=sampleReplay(400);invalid[12]^=1;edit::writeUnique(game,L"bad",L".rpy",invalid);
    archive.scan(game,archiveDir);archive.scan(game,archiveDir,true);
    auto valid=listReplays(archiveDir);
    require(archive.copies==1 && valid.size()==1 && archive.invalid==1 && valid[0].filename().string().starts_with("Lunatic_ReimuA_"),"archive valid record only");
    std::ifstream saved(valid[0],std::ios::binary);
    require(std::vector<uint8_t>((std::istreambuf_iterator<char>(saved)),{})==winner,"archive unchanged bytes");
    edit::writeUnique(game,L"c",L".rpy",sampleReplay(201));archive.scan(game,archiveDir);
    require(archive.copies==2 && listReplays(archiveDir).size()==2,"archive retains previous record");
    if(real) {
        best_runs::Archive actual;auto in=build_guard::detectSteamGamePath().parent_path()/L"replay";
        actual.scan(in,dir/"RealRecords");actual.scan(in,dir/"RealRecords",true);
        require(actual.copies>0 && actual.invalid==0 && int(listReplays(dir/"RealRecords").size())==actual.copies,"real records dedup");
        std::cout<<"Archive test: "<<actual.copies<<" groups in "<<real<<" real files\n";
    }
    std::cout<<"PASS "<<passed<<" checks, "<<real<<" real replay files (CRC + lossless + route tuner + TAS)\n";
    return 0;
} catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
