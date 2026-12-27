#pragma once
#include "studio_training.hpp"
#include <random>

namespace tas {
enum class Goal { Safety, Speed };
struct Options {
    Goal goal=Goal::Safety;
    int iterations=60;
    float minMargin=2.0f;
    uint32_t seed=0x5CA71337u;
    int threads=0;
};
struct Eval {
    bool survived=false;
    int frames=0, total=0, hitsOnTarget=0, reversals=0;
    float minClearance=0, meanClearance=0, score=0;
};
struct Report {
    Goal goal=Goal::Safety;
    int stage=0, startFrame=0, endFrame=0;
    edit::Keys originalKeys, bestKeys;
    Eval baseline, best;
    std::vector<float> history;
    std::vector<Vec> originalPath,bestPath;
    int workers=1;
    bool improved=false, valid=false;
};

inline Eval evaluate(const training::Sample& frames,Vec startPos,const edit::Keys& keys,const Options& opt,std::stop_token token={}) {
    Eval ev;
    const int n=int(std::min(frames.size(),keys.size()));
    ev.total=n;
    if(!n) return ev;
    Vec p=startPos;
    float minD=1e6f;
    double sumD=0;
    int prevX=0, prevY=0, lastChange=0;
    for(int i=0;i<n;++i) {
        if(token.stop_requested()) return {};
        const auto& f=frames[size_t(i)];
        const uint32_t m=keys[size_t(i)];
        const int dx=replay::detail::dirAxisX(m), dy=replay::detail::dirAxisY(m);
        if(i>0) {
            if(((dx!=0 && prevX!=0 && dx==-prevX) || (dy!=0 && prevY!=0 && dy==-prevY)) && i-lastChange<=2)
                ++ev.reversals;
            if(dx!=prevX || dy!=prevY) lastChange=i;
        }
        prevX=dx; prevY=dy;
        const float spd=(m&replay::kFocus) ? f.slow:f.fast;
        const Vec to=deck::advance(p,m,spd);
        const float d=deck::swept(f,p,to);
        minD=std::min(minD,d);
        sumD+=std::clamp(d,-40.f,80.f);
        if(d<=0.f) break;
        if((m&replay::kShot)!=0) {
            bool aligned=false;
            for(const auto& e:f.enemies) if(e.damageable && e.life>0 && e.p.y<to.y) {
                float halfW=std::max(18.f,e.size.x*0.55f);
                if(std::abs(to.x-e.p.x)<=halfW) { aligned=true; break; }
            }
            if(aligned) ++ev.hitsOnTarget;
        }
        p=to;
        ++ev.frames;
    }
    ev.survived=(ev.frames==n);
    ev.minClearance=(minD<1e5f) ? minD:0.f;
    ev.meanClearance=float(sumD/double(std::max(1,std::min(ev.frames+1,n))));
    if(!ev.survived) {
        ev.score=-100.f*float(n-ev.frames)+std::max(-50.f,ev.minClearance);
    } else if(opt.goal==Goal::Safety) {
        ev.score=100000.f+std::min(ev.minClearance,40.f)*200.f+std::min(ev.meanClearance,60.f)*25.f-float(ev.reversals)*1.5f;
    } else {
        if(ev.minClearance<opt.minMargin) {
            ev.score=50000.f+ev.minClearance*500.f+float(ev.hitsOnTarget)*4800.f/n;
        } else {
            ev.score=100000.f+float(ev.hitsOnTarget)*120.f+std::min(ev.minClearance,24.f)*25.f+
                     std::min(ev.meanClearance,40.f)*5.f-float(ev.reversals)*2.f;
        }
    }
    return ev;
}

inline edit::Keys botRollout(const training::Sample& frames,Vec startPos,const edit::Keys& base,float pad,float weight,std::stop_token token={}) {
    edit::Keys out=base;
    AutoPilot bot;
    bot.turnWeight=weight;
    Vec p=startPos;
    for(size_t i=0;i<frames.size() && i<out.size();++i) {
        if(token.stop_requested()) return {};
        const auto& f=frames[i];
        navigation::Decision dec;
        uint32_t mask=deck::botKeys(bot,f,p,dec,pad);
        out[i]=(out[i]&~edit::padMask)|(mask&edit::padMask)|(out[i]&replay::kBomb);
        p=deck::advance(p,out[i],dec.focus ? f.slow:f.fast);
    }
    return out;
}

inline void mutate(edit::Keys& keys,const edit::Keys& orig,std::mt19937& rng,Goal goal) {
    static constexpr uint32_t kDirs[9]={
        0,replay::kUp,replay::kDown,replay::kLeft,replay::kRight,
        replay::kUp|replay::kLeft,replay::kUp|replay::kRight,
        replay::kDown|replay::kLeft,replay::kDown|replay::kRight
    };
    const int n=int(keys.size());
    if(!n) return;
    std::uniform_int_distribution<int> opDist(0,3);
    std::uniform_int_distribution<int> posDist(0,n-1);
    std::uniform_int_distribution<int> lenDist(1,std::min(20,n));
    std::uniform_int_distribution<int> dirDist(0,8);
    constexpr uint32_t kMoveMask=replay::kUp|replay::kDown|replay::kLeft|replay::kRight;
    const int edits=1+(int(rng())&1);
    for(int e=0;e<edits;++e) {
        int op=opDist(rng);
        int start=posDist(rng);
        int len=lenDist(rng);
        int end=std::min(n,start+len);
        if(op==0 || op==1) {
            uint32_t dir=kDirs[dirDist(rng)];
            for(int i=start;i<end;++i) keys[size_t(i)]=(keys[size_t(i)]&~kMoveMask)|dir;
        } else if(op==2) {
            bool focus=(rng()&1)!=0;
            for(int i=start;i<end;++i) {
                if(focus) keys[size_t(i)]|=replay::kFocus;
                else keys[size_t(i)]&=~replay::kFocus;
            }
        } else {
            // Shift a transition edge left/right by 1..3 frames to tighten timing.
            int shift=(rng()&1) ? 1+int(rng()%3):-(1+int(rng()%3));
            auto src=keys[size_t(start)];
            int toA=std::clamp(start+shift,0,n-1);
            int toB=std::clamp(end+shift,0,n);
            if(toA<toB) for(int i=toA;i<toB;++i) keys[size_t(i)]=(keys[size_t(i)]&~kMoveMask)|(src&kMoveMask);
        }
    }
    for(int i=0;i<n;++i) {
        if(goal==Goal::Speed) keys[size_t(i)]|=replay::kShot;
        // Preserve original bomb state and non-pad bits.
        keys[size_t(i)]=(keys[size_t(i)]&~replay::kBomb)|(orig[size_t(i)]&replay::kBomb);
    }
}

inline int threadCount(int requested) {
    return requested?std::clamp(requested,1,8):int(std::clamp(std::thread::hardware_concurrency()/2,1u,8u));
}
// Workers own distinct candidate slots. Selection and random mutations always
// run on one thread so the same seed produces the same path for any thread count.
template<class Work> void parallel(size_t begin,size_t end,int count,std::stop_token token,Work work) {
    std::atomic_size_t next{begin};
    std::mutex guard;std::exception_ptr failure;
    auto run=[&] {
        try {
            while(!token.stop_requested()) {
                auto i=next.fetch_add(1);
                if(i>=end) break;
                work(i);
            }
        } catch(...) {
            std::lock_guard lock(guard); failure=std::current_exception();next=end;
        }
    };
    std::vector<std::jthread> workers;
    for(int i=1;i<count && size_t(i)<end-begin;++i) workers.emplace_back(run);
    run();
    workers.clear();
    if(failure) std::rethrow_exception(failure);
}
inline std::vector<Vec> trace(const training::Sample& frames,Vec pos,const edit::Keys& keys,int survived) {
    std::vector<Vec> path{pos};
    for(int i=0;i<std::min(survived+1,int(frames.size()));++i) {
        pos=deck::advance(pos,keys[i],keys[i]&replay::kFocus?frames[i].slow:frames[i].fast);
        path.push_back(pos);
    }
    return path;
}
inline Report optimize(const training::Sample& frames,Vec startPos,const edit::Keys& origKeys,
                       int stage,int startFrame,const Options& opt,
                       std::atomic_int* progress=nullptr,std::stop_token token={}) {
    Report rep;
    rep.goal=opt.goal;
    rep.stage=stage;
    rep.startFrame=startFrame;
    rep.endFrame=startFrame+int(frames.size())-1;
    if(frames.size()<2 || origKeys.size()!=frames.size()) return rep;
    if(token.stop_requested()) return {};
    rep.workers=threadCount(opt.threads);
    rep.originalKeys=origKeys;
    rep.baseline=evaluate(frames,startPos,origKeys,opt,token);
    rep.best=rep.baseline;
    rep.bestKeys=origKeys;
    rep.valid=true;

    constexpr size_t kPop=20;
    constexpr size_t kElites=4;
    struct Candidate { edit::Keys keys; Eval ev; };
    std::vector<Candidate> pop(kPop);
    pop[0]={origKeys,rep.baseline};
    constexpr float pads[]{0,0,.75f,1.25f},weights[]{1,1,1.5f,1};
    parallel(1,kElites,rep.workers,token,[&](size_t i){
        auto k=botRollout(frames,startPos,origKeys,pads[i],weights[i],token);
        if(opt.goal==Goal::Speed) for(auto& v:k) v|=replay::kShot;
        pop[i].keys=std::move(k);
    });
    if(token.stop_requested()) return {};
    std::mt19937 rng(opt.seed);
    for(size_t i=kElites;i<kPop;++i) {
        pop[i].keys=pop[rng()%kElites].keys;
        mutate(pop[i].keys,origKeys,rng,opt.goal);
    }
    auto rate=[&](size_t first){
        parallel(first,kPop,rep.workers,token,[&](size_t i){
            pop[i].ev=evaluate(frames,startPos,pop[i].keys,opt,token);
        });
    };
    rate(1);
    const int iters=std::clamp(opt.iterations,10,200);
    std::uniform_int_distribution<size_t> eliteDist(0,kElites-1);
    std::uniform_int_distribution<size_t> cutDist(1,origKeys.size()-1);
    for(int gen=0;gen<iters;++gen) {
        if(token.stop_requested()) return {};
        std::stable_sort(pop.begin(),pop.end(),[](const auto& a,const auto& b){ return a.ev.score>b.ev.score; });
        if(pop.front().ev.score>rep.best.score) {
            rep.best=pop.front().ev;
            rep.bestKeys=pop.front().keys;
        }
        rep.history.push_back(rep.best.score);
        if(progress) progress->store(gen+1);
        if(gen+1==iters) break;
        std::vector<Candidate> next;
        next.reserve(kPop);
        for(size_t i=0;i<kElites;++i) next.push_back(pop[i]);
        while(next.size()<kPop) {
            edit::Keys child=pop[eliteDist(rng)].keys;
            if((rng()%3)==0) {
                const auto& mate=pop[eliteDist(rng)].keys;
                size_t cut=cutDist(rng);
                std::copy(mate.begin()+cut,mate.end(),child.begin()+cut);
            }
            mutate(child,origKeys,rng,opt.goal);
            next.push_back({std::move(child),{}});
        }
        pop=std::move(next);
        rate(kElites);
    }
    if(token.stop_requested()) return {};
    rep.originalPath=trace(frames,startPos,origKeys,rep.baseline.frames);
    rep.bestPath=trace(frames,startPos,rep.bestKeys,rep.best.frames);
    rep.improved=(rep.best.score>rep.baseline.score+1e-3f && rep.bestKeys!=rep.originalKeys);
    return rep;
}

class Job {
    std::mutex guard;
    std::shared_ptr<const Report> result;
    std::string error;
    std::jthread worker;
    void run(std::stop_token token,training::Sample frames,Vec startPos,edit::Keys origKeys,
             int stage,int startFrame,Options opt) {
        try {
            auto rep=optimize(frames,startPos,origKeys,stage,startFrame,opt,&done,token);
            std::lock_guard lock(guard);
            if(!token.stop_requested() && rep.valid) result=std::make_shared<const Report>(std::move(rep));
        } catch(const std::exception& e) {
            std::lock_guard lock(guard);
            error=e.what();
        }
        live=0;
    }
public:
    int total=0;
    std::atomic_int done{0}, live{0};
    void cancel() { if(worker.joinable()) worker.request_stop(); }
    void wait() { if(worker.joinable()) worker.join(); }
    ~Job() { cancel(); wait(); }
    std::shared_ptr<const Report> snapshot() { std::lock_guard lock(guard); return result; }
    std::string failure() { std::lock_guard lock(guard); return error; }
    void start(training::Sample frames,Vec startPos,edit::Keys origKeys,int stage,int startFrame,Options opt) {
        if(live) return;
        wait();
        {
            std::lock_guard lock(guard);
            result={};
            error.clear();
        }
        total=std::clamp(opt.iterations,10,200);
        done=0;
        live=1;
        try { worker=std::jthread([this,f=std::move(frames),startPos,k=std::move(origKeys),stage,startFrame,opt](std::stop_token token){
            run(token,std::move(f),startPos,std::move(k),stage,startFrame,opt);
        }); } catch(...) {live=0;throw;}
    }
};
} // namespace tas
