#pragma once
#include "behavior.hpp"
#include "humanizer.hpp"
#include "prediction.hpp"
#include <cstdint>

// Full routes are searched again every simulation tick. Safety outranks the
// preferred firing lane or pickup; the first action alone is sent to the game.
namespace navigation {
inline constexpr int horizon=50, probeFrames=60, beamWidth=14;
inline constexpr int numSteps=10;
inline constexpr std::array<int,numSteps> stepDurations{{1,2,3,4,5,6,7,7,7,8}};
inline constexpr int gridBlock=5, gridBlocks=probeFrames/gridBlock;
struct BeamSlice {
    Vec a,b; float begin,end,radius;
    Vec normal;
    BeamSlice(Vec from,Vec to,float first,float last,float r)
        :a(from),b(to),begin(first),end(last),radius(r) {
        Vec axis=subtract(b,a);
        float inv=1.f/std::max(.001f,std::hypot(axis.x,axis.y));
        normal={-axis.y*inv,axis.x*inv};
    }
};
struct ForecastBullet { Vec p,v; float radius; int age; uint16_t state; float uncertaintyPad=0.f; };
struct Frame { std::vector<ForecastBullet> bullets; std::vector<BeamSlice> beams; };
// In the Laevateinn snapshot, horizontal rows at ages 5, 10, ... 30
// move at 0.4, 0.5, ... 0.9 px/tick. Older rows top out at 2.22.
// Only extrapolate the accelerating rows, not the initial 0.3-speed drift.
inline Bullet predictRow(const Bullet& b,int frame) {
    float speed=std::abs(b.v.x);
    if(b.age<=0 || std::abs(b.radius-2.f)>.01f || std::abs(b.v.y)>.001f ||
       speed>=2.22f || std::abs(speed-(.3f+.02f*b.age))>.001f)
        return {{b.p.x+b.v.x*frame,b.p.y+b.v.y*frame},b.v,b.radius};
    int ticks=std::min(frame,96-b.age);
    float distance=speed*ticks+.01f*ticks*(ticks-1)+2.22f*(frame-ticks);
    return {{b.p.x+std::copysign(distance,b.v.x),b.p.y+b.v.y*frame},
            {std::copysign(speed+.02f*ticks,b.v.x),b.v.y},b.radius};
}
// A pair keeps rotating after it crosses, when the wall on either
// side can become a trap. Staggered or unrelated beams stay independent.
inline bool oppositeBeams(const Laser& a,const Laser& b) {
    if(a.phase==2 || a.phase!=b.phase || std::abs(a.turn)<=.004f || std::abs(b.turn)<=.004f ||
       a.turn*b.turn>=0 || a.end-a.start<=220 || b.end-b.start<=220 ||
       std::abs(a.drift.x-b.drift.x)>.1f || std::abs(a.drift.y-b.drift.y)>.1f) return false;
    Vec diff=subtract(a.origin,b.origin);
    return dot(diff,diff)<=16.f && laserWindow(a).first==laserWindow(b).first;
}
inline bool closingBeams(const Laser& a,const Laser& b) {
    if(!oppositeBeams(a,b)) return false;
    const auto [from,until]=laserWindow(a);
    const float cross=std::remainder(b.angle-a.angle,6.283185307f)/(a.turn-b.turn);
    return cross>from && cross<std::min(until,laserWindow(b).second) &&
           std::sin(a.angle+from*a.turn)>=.8f && std::sin(b.angle+from*b.turn)>=.8f;
}
struct Forecast {
    std::array<Frame,probeFrames> frames;
    // Index swept bullet bounds in five-frame blocks across the full forecast.
    static constexpr int cell=48, cols=8, rows=10;
    using Grid=std::array<std::vector<unsigned>,cols*rows>;
    std::vector<Grid> grids;
    struct Telegraph { Vec a,b; float radius; int activates; Vec trailing{}; };
    std::vector<Telegraph> telegraphs;
    struct ClosingPair {
        Vec pivot, left, right;
        float pad, reach;
        int activates;
    };
    std::vector<ClosingPair> pairs;
    struct WallSweep { Vec pivot; float y, side; int until; };
    std::vector<WallSweep> walls;
    bool hasLasers=false;
    struct ContactBox { Vec center, velocity, half; };
    std::vector<ContactBox> bodies;
    void addContactBoxes(const std::vector<Enemy>& enemies) {
        for(const auto& e:enemies) if(e.collidable && e.life>0)
            bodies.push_back({e.p,e.v,{e.size.x/3.f,e.size.y/3.f}});
    }
    void indexBullets(size_t bulletCount) {
        grids.resize(gridBlocks);
        for(int block=0;block<gridBlocks;++block) {
            auto& grid=grids[block];
            const int f0=block*gridBlock;
            for(unsigned i=0;i<bulletCount;++i) {
                float minX=1e9f,maxX=-1e9f,minY=1e9f,maxY=-1e9f,maxR=0;
                for(int f=f0;f<f0+gridBlock;++f) {
                    const auto& b=frames[f].bullets[i];
                    minX=std::min({minX,b.p.x,b.p.x+b.v.x});
                    maxX=std::max({maxX,b.p.x,b.p.x+b.v.x});
                    minY=std::min({minY,b.p.y,b.p.y+b.v.y});
                    maxY=std::max({maxY,b.p.y,b.p.y+b.v.y});
                    maxR=std::max(maxR,b.radius+b.uncertaintyPad);
                }
                float span=maxR+45;
                auto clampCol=[&](float x){return int(std::clamp(x/cell,0.f,float(cols-1)));};
                auto clampRow=[&](float y){return int(std::clamp(y/cell,0.f,float(rows-1)));};
                int left=clampCol(minX-span),right=clampCol(maxX+span);
                int top=clampRow(minY-span),bottom=clampRow(maxY+span);
                for(int y=top;y<=bottom;++y) for(int x=left;x<=right;++x)
                    grid[y*cols+x].push_back(i);
            }
        }
    }
    Forecast(const std::vector<Bullet>& bullets,const std::vector<Laser>& lasers,bool predictTrails=false,Vec playerPos={192,365},bool oneCC=false) {
        struct Trail { Laser ray; int delay, lifetime; };
        std::vector<Trail> emitters;
        // NC Laevateinn's rotating warning creates damaging short-lived rays
        // BEFORE its own phase becomes active. Extrapolate this observed trail,
        // rather than interpreting the warning interval as empty space.
        for(const auto& parent:lasers) if(predictTrails && parent.phase!=2 && parent.duration>8) {
            for(const auto& child:lasers) if((child.phase==1 || (child.phase==0 && child.startTime==1)) &&
                child.duration>0 && child.duration<=8 && child.width<parent.width &&
                std::hypot(child.origin.x-parent.origin.x,child.origin.y-parent.origin.y)<80 &&
                std::abs(std::remainder(child.angle-parent.angle,6.283185307f))<.4f) {
                Laser emitter=parent;
                emitter.width=child.width;
                emitter.start=child.start;
                emitter.end=child.end;
                emitter.maxLength=child.maxLength;
                emitters.push_back({emitter,int(laserWindow(child).first),child.duration}); break;
            }
        }
        // A stopped curtain may relaunch without a warning (Perfect Freeze).
        // Isolated idle projectiles and the virtual enemy circles do not qualify.
        auto stopped=[](const Bullet& b) {
            return b.state==1 && !b.hasPhysics() && b.radius<=8 && dot(b.v,b.v)<.0025f;
        };
        const bool frozen=oneCC && !predictTrails && bullets.size()>=12 &&
            std::count_if(bullets.begin(),bullets.end(),stopped)>=12;
        for(int frame=0;frame<probeFrames;++frame) frames[frame].bullets.resize(bullets.size());
        for(size_t i=0;i<bullets.size();++i) {
            const auto& b=bullets[i];
            if(!b.hasPhysics() && !predictTrails) {
                const float pad=frozen && stopped(b) ? 4.f:0.f;
                for(int frame=0;frame<probeFrames;++frame)
                    frames[frame].bullets[i]={{b.p.x+b.v.x*frame,b.p.y+b.v.y*frame},b.v,b.radius,b.age,1,pad};
            } else if(!b.hasPhysics()) {
                for(int frame=0;frame<probeFrames;++frame) {
                    auto pb=predictRow(b,frame);
                    frames[frame].bullets[i]={pb.p,pb.v,pb.radius,b.age,1};
                }
            } else {
                Bullet cur=b;
                if(cur.state!=1 && cur.age<0) cur.age=0;
                const bool isReaim=(b.exFlags & 0x0080u)!=0;
                bool reaimed=false;
                for(int frame=0;frame<probeFrames;++frame) {
                    Bullet next=stepBullet(cur,playerPos);
                    if(isReaim && next.exCounter!=cur.exCounter) reaimed=true;
                    // Keep the integrated position after an acceleration or
                    // turn finishes. Never jump back to the original ray.
                    uint16_t activeState=(cur.state==1 || frame>=(oneCC ? 1:2)) ? uint16_t(1) : cur.state;
                    float uncertaintyPad=(oneCC && reaimed) ? std::min(5.f,1.5f+.12f*frame):0.f;
                    frames[frame].bullets[i]={cur.p,{next.p.x-cur.p.x,next.p.y-cur.p.y},cur.radius,cur.age,activeState,uncertaintyPad};
                    cur=next;
                }
            }
        }
        // One warning per beam, independent of the number of moving bullets.
        const auto live=std::count_if(lasers.begin(),lasers.end(),[](const auto& l){return l.phase!=2;});
        hasLasers=live!=0;
        for(const auto& laser:lasers) {
            if(laser.phase==2) continue;
            const auto [from,until]=laserWindow(laser);
            // Reserve enough height to escape when the two rays open out
            // towards the walls. Use the projected endpoint of a finite beam.
            if(!predictTrails && live>=2 && laser.width<64 && laser.end-laser.start>220 &&
               std::abs(laser.turn)>.004f && until>1 && until<=90 &&
               std::any_of(lasers.begin(),lasers.end(),[&](const auto& b){return oppositeBeams(laser,b);})) {
                const float endAngle=laser.angle+laser.turn*until;
                const float side=laser.turn>0 ? -1.f:1.f;
                const float dx=side*std::cos(endAngle),dy=std::sin(endAngle);
                const Vec pivot{laser.origin.x+laser.drift.x*until,laser.origin.y+laser.drift.y*until};
                const float space=side<0 ? pivot.x-8:376-pivot.x;
                const float end=laser.end+laser.speed*until, start=std::max(laser.start,end-laser.maxLength);
                if(dx>.1f && dy>.5f && space>std::max(0.f,dx*start) && space<dx*end) {
                    constexpr float roomForTurn=23.f;
                    const float y=pivot.y+(space*dy-laser.width*.25f-roomForTurn)/dx;
                    if(y<340) walls.push_back({pivot,std::clamp(y,170.f,340.f),side,int(until)});
                }
            }
            if(laser.phase==0 && from>0.f && from<float(probeFrames)) {
                auto [a,b]=laserSegment(laser,from);
                // A shrinking gap between two rays is a dead end. Crossing a
                // warning now is safer than hiding between the rays until fire.
                // Only match co-located beams that cross while both are live.
                bool closing=false;
                if(std::abs(laser.turn)>.004f && laser.end-laser.start>220) for(const auto& mate:lasers) {
                    if(!closingBeams(laser,mate)) continue;
                    const float own=laser.angle+from*laser.turn, other=mate.angle+from*mate.turn;
                    closing=true;
                    if(laser.turn>0) pairs.push_back({
                        {laser.origin.x+from*laser.drift.x,laser.origin.y+from*laser.drift.y},
                        {-std::sin(other),std::cos(other)}, {std::sin(own),-std::cos(own)},
                        std::max(laser.width,mate.width)*.25f, std::min(laser.end,mate.end),int(from)});
                    break;
                }
                if(closing) continue;
                telegraphs.push_back({a,b,laser.width*.25f,int(std::ceil(from))});
                // Prefer the side a single fast beam moves away from. This
                // is a soft cost, so a safe exit on the other side can win.
                if(!predictTrails && live==1 && laser.width<64 && laser.end-laser.start>220 &&
                   std::abs(laser.turn)>.004f && std::abs(laser.turn)*(laser.end-laser.start)>3.5f) {
                    const float angle=laser.angle+from*laser.turn;
                    const float sign=laser.turn>0 ? 1.f:-1.f;
                    telegraphs.back().trailing={sign*std::sin(angle),-sign*std::cos(angle)};
                }
                if(std::abs(laser.turn)>.001f) {
                    const float dt=std::min(14.f,float(std::max(0,laser.duration))*.35f);
                    for(float frac:{.5f,1.f}) {
                        if(dt*frac>1.f && from+dt*frac<float(probeFrames)) {
                            auto [sa,sb]=laserSegment(laser,from+dt*frac);
                            telegraphs.push_back({sa,sb,laser.width*.25f,int(std::ceil(from))});
                        }
                    }
                }
            }
        }
        for(int frame=0;frame<probeFrames;++frame) {
            auto& out=frames[frame];
            for(const auto& laser:lasers) {
                auto [from,until]=laserWindow(laser);
                float end=std::min(float(frame+1),until);
                const float slice=laser.turn || laser.speed || laser.drift.x || laser.drift.y ? .25f:1.f;
                for(float t=std::max(float(frame),from);t<end;t+=slice) {
                    float stop=std::min(t+slice,end);
                    auto [a,b]=laserSegment(laser,(t+stop)*.5f);
                    float reach=std::max(std::abs(laser.start),std::abs(laser.end))+std::abs(laser.speed)*stop;
                    float motion=(std::hypot(laser.drift.x,laser.drift.y)+std::abs(laser.speed)+std::abs(laser.turn)*reach)*(stop-t)*.5f;
                    out.beams.push_back({a,b,t-frame,stop-frame,laser.width*.25f+motion});
                }
            }
            for(const auto& [emitter,delay,lifetime]:emitters) for(int lag=delay;lag<=delay+lifetime;++lag) {
                float at=float(frame-lag);
                if(at<0) continue;
                if(at>=laserWindow(emitter).second) continue;
                auto [a,b]=laserSegment(emitter,at+.5f);
                float reach=std::max(std::abs(emitter.start),std::abs(emitter.end));
                float motion=(std::hypot(emitter.drift.x,emitter.drift.y)+std::abs(emitter.turn)*reach)*.5f;
                out.beams.push_back({a,b,0,1,emitter.width*.25f+motion});
            }
        }
        // The index uses the integrated position at each tick, including
        // accelerating sword rows. A dense trail must still fit a game tick.
        if(bullets.size()>=48) indexBullets(bullets.size());
    }
    float clearance(Vec p,Vec next,int frame,float radius,bool useUncertaintyPad=false) const {
        float best=24;
        // Laevateinn leaves a narrow passage above the real contact rectangle.
        // Sweep the relative displacement on both axes. Bounding each axis
        // separately is conservative at corners, even over a fast crossing.
        for(const auto& body:bodies) {
            Vec a{p.x-body.center.x-frame*body.velocity.x,p.y-body.center.y-frame*body.velocity.y};
            Vec b{a.x+(next.x-p.x)-body.velocity.x,a.y+(next.y-p.y)-body.velocity.y};
            auto gap=[](float x0,float x1,float extent) {
                return std::max(std::min(x0,x1),std::min(-x0,-x1))-extent;
            };
            best=std::min(best,std::max(gap(a.x,b.x,body.half.x),gap(a.y,b.y,body.half.y))-radius);
            if(best<=0) return best;
        }
        const auto& f=frames[frame];
        const std::vector<unsigned>* local=nullptr;
        if(!grids.empty() && radius<=11 && std::abs(next.x-p.x)<=10 && std::abs(next.y-p.y)<=10 &&
           p.x>=0 && p.x<cols*cell && p.y>=0 && p.y<rows*cell)
            local=&grids[frame/gridBlock][int(p.y/cell)*cols+int(p.x/cell)];
        const auto count=local ? local->size():f.bullets.size();
        for(size_t i=0;i<count;++i) {
            const auto& b=f.bullets[local ? (*local)[i]:i];
            const float effR=b.radius+(useUncertaintyPad ? b.uncertaintyPad:0.f);
            Vec r=subtract(b.p,p), u{b.v.x-next.x+p.x,b.v.y-next.y+p.y};
            float reach=effR+radius+best;
            if(std::min(r.x,r.x+u.x)>reach || std::max(r.x,r.x+u.x)<-reach ||
               std::min(r.y,r.y+u.y)>reach || std::max(r.y,r.y+u.y)<-reach) continue;
            float q=dot(u,u),t=q>0 ? std::clamp(-dot(r,u)/q,0.f,1.f):0;
            Vec closest{r.x+u.x*t,r.y+u.y*t};
            float dist=std::sqrt(dot(closest,closest))-effR-radius;
            if(b.state!=1) dist=std::max(dist,.5f);
            best=std::min(best,dist);
            if(best<=0) return best;
        }
        for(const auto& b:f.beams) {
            // Same-side line distance is a lower bound for segment distance.
            // Skip far slices, including their four endpoint distance tests.
            float da=dot(subtract(p,b.a),b.normal),db=dot(subtract(next,b.a),b.normal);
            float reach=b.radius+radius+best+.01f;
            if((da>reach && db>reach) || (da<-reach && db<-reach)) continue;
            auto at=[&](float t) { return Vec{p.x+(next.x-p.x)*t,p.y+(next.y-p.y)*t}; };
            best=std::min(best,segmentDistance(at(b.begin),at(b.end),b.a,b.b)-b.radius-radius);
            if(best<=0) return best;
        }
        return best;
    }
    float telegraphPenalty(Vec p,Vec next,int frame,float radius,bool oneCC=false) const {
        float penalty=0;
        // Only discourage lingering right before activation. Never block a route
        // from sprinting across a harmless early warning beam to escape a scissor.
        const int look=oneCC ? 14:12;
        const float margin=oneCC ? 6.f:3.f;
        const float weight=oneCC ? 1.0f:.45f;
        for(const auto& w:walls) {
            float lateral=w.side*(next.x-w.pivot.x);
            if(frame<w.until && lateral>0) {
                // Leave room for sideways dodges on the climb.
                float deficit=next.y-w.y-1.6f*(w.until-frame);
                penalty+=.13f*std::clamp(lateral/32.f,0.f,1.f)*std::max(0.f,deficit);
            }
        }
        for(const auto& pair:pairs) {
            if(frame>=pair.activates || pair.activates-frame>30) continue;
            Vec d=subtract(next,pair.pivot);
            if(d.y<=0 || d.y>pair.reach+radius) continue;
            // Prefer either exterior, never mandate a particular direction.
            // This is a soft cost, so a bullet can still veto either exit.
            float outside=std::max(dot(d,pair.left),dot(d,pair.right));
            penalty+=.38f*std::max(0.f,pair.pad+radius+8.f-outside);
        }
        for(const auto& tg:telegraphs) {
            if(frame>=tg.activates) continue;
            if((tg.trailing.x || tg.trailing.y) && tg.activates-frame<=30) {
                Vec d=subtract(next,tg.a),axis=subtract(tg.b,tg.a);
                float forward=dot(d,axis),lag=dot(d,tg.trailing);
                if(forward>0 && forward<dot(axis,axis))
                    penalty+=.15f*std::clamp(tg.radius+radius+8.f-lag,0.f,22.f);
            }
            if(tg.activates-frame>look) continue;
            float dist=segmentDistance(p,next,tg.a,tg.b)-tg.radius-radius;
            if(dist<margin) penalty+=weight*(margin-std::max(dist,-2.f));
        }
        return penalty;
    }
};
struct Decision { Direction direction{}; bool focus=false; int safeFrames=0; float margin=0; prediction::Path path{}; };
struct OrbitLane {
    Vec center{}; float radius=90, direction=0;
    bool timed=false;
    bool guideOnly=false;
    std::array<Vec,horizon> waypoints{};
};
struct Step { int8_t x=0,y=0; bool focus=false; };
struct Node {
    Vec p{};
    Direction first{},last{};
    bool firstFocus=false,lastFocus=false;
    float cost=0,margin=24,futurePenalty=0,rank=0;
    float pickupGain=0;
    unsigned collected=0;
    int survived=0;
    std::array<Step,numSteps> steps{};
};
// In a dense wave several paths to the same target can collect different
// items. Project each reachable pickup once per tick, then score actual contact
// along every candidate route, counting each item at most once per path.
struct PointRoute {
    static constexpr int limit=16, rageLimit=20;
    struct Drop { Vec p; float gain; };
    std::array<std::array<Drop,rageLimit>,horizon> future;
    int count=0;
    bool climbing, powerMode, rageMode;
    static bool enabled(scoring::Rules rules,bool bomb,Objective objective,bool rage=false) {
        if(bomb) return false;
        if(rage) return objective==Objective::Sweep || objective==Objective::Collect ||
            (!rules.spell && objective==Objective::Attack);
        return rules.lunatic && !rules.spell &&
            (objective==Objective::Sweep || objective==Objective::Collect);
    }
    PointRoute(const std::vector<Item>& items,Vec player,float speed,Objective objective,bool power=false,
               bool rage=false,scoring::Rules rules={true,false})
        :climbing(objective==Objective::Sweep),powerMode(power),rageMode(rage) {
        const int cap=rage ? rageLimit:limit;
        const float crossing=std::max(0.f,player.y-126)/std::max(1.f,speed)+2;
        struct Candidate { float time; const Item* item; };
        std::array<Candidate,rageLimit> nearby{};
        for(const auto& item:items) {
            if((powerMode ? !redPower(item.type):(rage ? (item.type!=1 && item.type!=3 && item.type!=5):item.type!=1)) || !scoring::available(item)) continue;
            float t=scoring::catchTime(player,speed,item,horizon+1);
            if(t>horizon) continue;
            int i=count;
            while(i>0 && nearby[i-1].time>t) {
                if(i<cap) nearby[i]=nearby[i-1];
                --i;
            }
            if(i<cap) nearby[i]={t,&item};
            count=std::min(count+1,cap);
        }
        for(int i=0;i<count;++i) {
            const auto& item=*nearby[i].item;
            const bool canWait=climbing && scoring::expires(item,464)>crossing;
            for(int f=0;f<horizon;++f) {
                Vec pos=scoring::position(item,float(f+1));
                float gain=0;
                if(powerMode) {
                    gain=item.type==4 ? 30.f:item.type==2 ? (rage ? 22.f:18.f):(rage ? 8.f:6.f);
                } else if(item.type==5) {
                    gain=24.f;
                } else if(item.type==3) {
                    gain=16.f;
                } else {
                    float points=rules.lunatic ? float(scoring::lunaticPoints(pos.y)):rules.value(1,pos.y,128)*1000.f;
                    if(canWait) points-=rules.lunatic ? 200000.f:rules.value(1,rules.holdY(),128)*1000.f;
                    gain=points/(rage ? 30000.f:36000.f);
                }
                future[f][i]={pos,gain};
            }
        }
    }
    void visit(Node& node,Vec p,int frame) const {
        const unsigned mask=(1u<<count)-1u;
        if(powerMode && p.y<128 && node.collected!=mask)
            node.pickupGain=std::min(node.pickupGain+(rageMode ? 22.f:16.f),rageMode ? 40.f:30.f);
        if(p.y<128) node.collected=mask;
        if(node.collected==mask) return;
        for(int i=0;i<count;++i) {
            if(node.collected & (1u<<i)) continue;
            const auto& d=future[frame][i];
            if(std::abs(p.x-d.p.x)>scoring::grab || std::abs(p.y-d.p.y)>scoring::grab) continue;
            node.collected|=1u<<i;
            node.pickupGain=std::clamp(node.pickupGain+d.gain,-8.f,powerMode ? (rageMode ? 40.f:30.f):(rageMode ? 12.f:6.f));
        }
    }
};
// A near pass is only an opportunity. The game decides whether it awards
// graze. Count incoming bullets once per first step, never bodies or lasers.
inline float grazeBonus(const std::vector<Bullet>& bullets,Vec p,Vec v,float radius,bool rage=false) {
    int count=0;
    const int cap=rage ? 5:3;
    const float frames=rage ? 5.f:4.f;
    for(const auto& b:bullets) {
        if(b.state!=1) continue;
        Vec start=subtract(b.p,p),relative=subtract(b.v,v);
        float reach=b.radius+radius+14;
        if(dot(start,start)<=reach*reach || dot(start,relative)>=0) continue;
        Vec end{start.x+frames*relative.x,start.y+frames*relative.y};
        if(pointSegmentDistance({},start,end)<=reach && ++count==cap) break;
    }
    return (rage ? .65f:.55f)*count;
}
inline Decision choose(Vec p,float fast,float slow,float radius,const Forecast& forecast,Vec target,
                       Direction wanted,bool preferSlow,bool forcedSlow,Direction previous={},float turnCost=.22f,
                       std::optional<OrbitLane> orbitLane=std::nullopt,bool capturePath=false,
                       const Humanizer* human=nullptr,const std::vector<Bullet>* graze=nullptr,
                       const PointRoute* points=nullptr,bool allowEdgeTarget=false,bool urgentTarget=false,
                       bool lunaticMode=false,const Enemy* firing=nullptr,bool recovery=false,bool rage=false,bool oneCC=false,
                       std::optional<bool> previousFocus=std::nullopt,bool urgentEscape=false) {
    std::vector<Node> beam(1); beam[0].p=p; beam[0].last=previous;
    Node fallback=beam.front();
    const bool shortOrbit=orbitLane && !orbitLane->guideOnly;
    const int width=(oneCC && !recovery && !shortOrbit) ? 16:beamWidth;
    const int layerSteps=shortOrbit ? 9:numSteps;
    const int layerHorizon=recovery ? (oneCC ? 20:16):shortOrbit ? 36:horizon;
    const int layerProbe=recovery ? (oneCC ? 24:20):shortOrbit ? 36:probeFrames;
    static constexpr std::array<int,numSteps> recoveryOneCCSteps{{1,1,1,1,2,2,3,3,3,3}};
    auto stepLenAt=[&](int layer) {
        return recovery ? (oneCC ? recoveryOneCCSteps[layer]:(layer<4 ? 1:2)):shortOrbit ? 4:stepDurations[layer];
    };
    auto decision=[&](const Node& node,int safeFrames) {
        prediction::Path path;
        if(capturePath) {
            Vec at=p; path.points[0]=at; path.count=1;
            int frame=0;
            for(int layer=0;layer<layerSteps && frame<std::max(1,safeFrames);++layer) {
                const auto step=safeFrames ? node.steps[layer]:Step{int8_t(node.first.x),int8_t(node.first.y),node.firstFocus};
                Vec v=velocity({step.x,step.y},step.focus ? slow:fast);
                for(int k=0;k<stepLenAt(layer) && frame<std::max(1,safeFrames);++k,++frame) {
                    at={std::clamp(at.x+v.x,8.f,376.f),std::clamp(at.y+v.y,16.f,432.f)};
                    path.points[path.count++]=at;
                }
            }
        }
        path.safeFrames=safeFrames; path.focus=node.firstFocus; path.searched=true; path.target=target;
        return Decision{node.first,node.firstFocus,safeFrames,node.margin,path};
    };
    const bool useUncertaintyPad=oneCC && !recovery;
    const float padRadius=radius+(recovery ? 0.f:(oneCC ? (lunaticMode ? 1.4f:1.25f):(lunaticMode ? 1.f:.8f)));
    std::vector<Node> candidates;
    candidates.reserve(width*18);
    beam.reserve(width);
    int start=0;
    for(int layer=0;layer<layerSteps;++layer) {
        const int stepLen=stepLenAt(layer);
        candidates.clear();
        for(const auto& parent:beam) for(int focus=forcedSlow ? 1:0;focus<=1;++focus)
        for(int x=-1;x<=1;++x) for(int y=-1;y<=1;++y) {
            Node node=parent; Direction d{x,y};
            if(capturePath) node.steps[layer]={int8_t(x),int8_t(y),bool(focus)};
            if(layer==0) { node.first=d; node.firstFocus=bool(focus); }
            Vec v=velocity(d,focus ? slow:fast);
            bool safe=true;
            for(int f=start;f<start+stepLen;++f) {
                Vec next{std::clamp(node.p.x+v.x,8.f,376.f),std::clamp(node.p.y+v.y,16.f,432.f)};
                float room=forecast.clearance(node.p,next,f,padRadius,useUncertaintyPad);
                if(room<=0) { safe=false; break; }
                node.margin=std::min(node.margin,room); ++node.survived;
                if(f==0 && !shortOrbit) {
                    // A late sample or a missed input poll can hold the first
                    // direction for one extra tick. Prefer a tolerant exit,
                    // but still allow a precise one-frame tap if necessary.
                    Vec held{std::clamp(next.x+v.x,8.f,376.f),std::clamp(next.y+v.y,16.f,432.f)};
                    float spare=forecast.clearance(next,held,1,radius,useUncertaintyPad);
                    node.cost+=spare<=0 ? (oneCC ? 600.f:400.f):std::max(0.f,(oneCC ? 3.5f:2.f)-spare)*(oneCC ? 3.5f:2.f);
                    if(oneCC && !recovery) {
                        Vec held2{std::clamp(held.x+v.x,8.f,376.f),std::clamp(held.y+v.y,16.f,432.f)};
                        float spare2=forecast.clearance(held,held2,2,radius,useUncertaintyPad);
                        node.cost+=spare2<=0 ? 120.f:std::max(0.f,2.f-spare2)*2.f;
                    }
                }
                // Continuous safety pressure: gentle comfort margin outside 6px (10px in 1CC), steep repulsion inside.
                node.cost+=shortOrbit ? 2.f/(room+1.f)
                    : (urgentEscape ? (2.6f/(room+1.f)+(room<6.f ? .18f*(6.f-room):0.f))
                    : (oneCC ? (3.2f/(room+1.f)+(room<10.f ? .45f*(10.f-room):0.f))
                             : (1.8f/(room+1.f)+(room<6.f ? .2f*(6.f-room):0.f))));
                if(!forecast.telegraphs.empty() || !forecast.pairs.empty() || !forecast.walls.empty())
                    node.cost+=forecast.telegraphPenalty(node.p,next,f,padRadius,oneCC);
                Vec waypoint=orbitLane && orbitLane->timed ? orbitLane->waypoints[f]:target;
                if(points) points->visit(node,next,f);
                float weight=shortOrbit ? (orbitLane->timed ? .025f:.003f):
                    points && points->climbing ? .028f:
                    urgentTarget ? .018f:.012f;
                Vec delta=subtract(next,waypoint);
                float dist=std::sqrt(dot(delta,delta));
                if(firing && f<32) {
                    // Firing vertically means a long return to the bottom
                    // should not delay getting into a moving target's lane.
                    float flight=std::clamp((next.y-firing->p.y)/20.f,1.f,22.f);
                    float x=std::clamp(firing->p.x+firing->v.x*(f+1+flight),8.f,376.f);
                    float gap=std::max(0.f,std::abs(next.x-x)-firing->size.x*.4f);
                    dist+=(rage && firing->boss ? 1.8f:1.6f)*gap;
                    if(!firing->boss) weight=.074f;
                    else if(rage) weight=.075f;
                    if(next.y<firing->p.y+32) dist+=1.2f*(firing->p.y+32-next.y);
                }
                // A short power detour expires if taken too slowly.
                if(!firing && !shortOrbit && urgentEscape) weight=.10f;
                else if(!firing && !shortOrbit && urgentTarget) weight=.080f;
                if(recovery) weight=0;
                if(!shortOrbit) {
                    if(f>=4) dist=std::max(0.f,dist-4.f);
                    if(f>=12) weight*=.45f;
                }
                node.cost+=weight*dist;
                if(shortOrbit) {
                    Vec before=subtract(node.p,orbitLane->center),after=subtract(next,orbitLane->center);
                    node.cost+=.035f*std::abs(std::hypot(after.x,after.y)-orbitLane->radius);
                    if(orbitLane->direction && !orbitLane->timed) {
                        float turn=std::remainder(std::atan2(after.y,after.x)-std::atan2(before.y,before.x),6.283185307f);
                        node.cost+=.08f*std::max(0.f,1.2f-orbitLane->direction*turn*orbitLane->radius);
                    }
                }
                float edgeX=std::min(next.x-8.f,376.f-next.x);
                float edgeY=std::min(next.y-16.f,432.f-next.y);
                float edge=std::min(edgeX,edgeY);
                const bool targetNearEdge=allowEdgeTarget && (target.x<44.f || target.x>340.f || target.y<44.f || target.y>404.f);
                if(targetNearEdge) {
                    float edgeCheck=edge;
                    if(target.y<=20.f && target.x<=12.f) edgeCheck=std::min(376.f-next.x,432.f-next.y);
                    else if(target.y<=20.f) edgeCheck=std::min(edgeX,432.f-next.y);
                    else if(target.x<=12.f) edgeCheck=std::min(376.f-next.x,edgeY);
                    node.cost+=.06f*std::max(0.f,6.f-edgeCheck);
                }
                else node.cost+=(oneCC ? .24f:.12f)*std::max(0.f,(oneCC ? 24.f:(firing ? 8.f:14.f))-edge);
                if(!allowEdgeTarget && !shortOrbit) {
                    if(oneCC) {
                        if(next.y>406.f && target.y<=406.f) node.cost+=.16f*(next.y-406.f);
                        if(edgeX<42.f && next.y>370.f) node.cost+=.25f*(42.f-edgeX);
                    } else {
                        if(next.y>396.f && target.y<=396.f) node.cost+=.08f*(next.y-396.f);
                        if(edgeX<28.f && next.y>385.f) node.cost+=.14f*(28.f-edgeX);
                    }
                }
                node.p=next;
            }
            if(node.survived>fallback.survived || (node.survived==fallback.survived && node.cost<fallback.cost)) fallback=node;
            if(!safe) continue;
            if(d!=parent.last) node.cost+=turnCost;
            if(layer>0 && bool(focus)!=parent.lastFocus) node.cost+=(!shortOrbit && (urgentTarget || !preferSlow)) ? .05f:.1f;
            if(layer==0) {
                if(d!=wanted) node.cost+=.12f;
                if(bool(focus)!=preferSlow) node.cost+=(!shortOrbit && (urgentTarget || !preferSlow)) ? .04f:.15f;
                if(!shortOrbit && !forecast.hasLasers && !oneCC && previousFocus && bool(focus)!=*previousFocus) node.cost+=.06f;
                // Prefer a focused first shot if the projected firing lane is
                // already in reach. Never trade away an escape or a laser flank.
                if(focus && rage && firing && firing->boss && !forecast.hasLasers && node.margin>5.f &&
                   std::abs(node.p.x-target.x)<=16.f)
                    node.cost-=oneCC ? .22f:.38f;
            }
            node.last=d; node.lastFocus=bool(focus);
            node.futurePenalty=0;
            // Look past the current step (and beyond horizon at the final layer)
            // so we avoid flying into closing dead-end pockets.
            const int futureStart=node.survived;
            const int futureEnd=layer+1==layerSteps ? layerProbe : layerHorizon;
            for(int future=futureStart;future<futureEnd;future+=(shortOrbit || future-futureStart<12 ? 4:8)) {
                Vec continued=node.p;
                if(shortOrbit && orbitLane->timed && future<layerHorizon) continued=orbitLane->waypoints[future];
                else if(shortOrbit && orbitLane->direction && future<layerHorizon) {
                    Vec relative=subtract(node.p,orbitLane->center); float distance=std::hypot(relative.x,relative.y);
                    float angle=std::atan2(relative.y,relative.x)+orbitLane->direction*(node.lastFocus ? slow:fast)*(future-node.survived)/std::max(distance,32.f);
                    continued={orbitLane->center.x+distance*std::cos(angle),orbitLane->center.y+distance*std::sin(angle)};
                }
                float room=forecast.clearance(continued,continued,future,padRadius,useUncertaintyPad);
                if(layer+1==layerSteps && room<5.f && !shortOrbit) {
                    // Probe nearby escape exits at the end of the 50-frame lookahead.
                    float bestExit=room;
                    for(Vec off:{Vec{-14,0},Vec{14,0},Vec{0,-14},Vec{0,14}}) {
                        Vec mid{std::clamp(continued.x+off.x*.5f,8.f,376.f),std::clamp(continued.y+off.y*.5f,16.f,432.f)};
                        Vec esc{std::clamp(continued.x+off.x,8.f,376.f),std::clamp(continued.y+off.y,16.f,432.f)};
                        float ray=std::min(forecast.clearance(mid,mid,future,padRadius,useUncertaintyPad),forecast.clearance(esc,esc,future,padRadius,useUncertaintyPad));
                        bestExit=std::max(bestExit,ray);
                    }
                    if(bestExit<=0.f) node.futurePenalty+=oneCC ? 18.f:12.f;
                    else if(bestExit<5.f) node.futurePenalty+=(oneCC ? 3.f:2.f)*(5.f-bestExit);
                } else {
                    node.futurePenalty+=std::max(0.f,12-room)*(oneCC ? 6.f:4.f)/float(future-node.survived+8);
                }
            }
            candidates.push_back(node);
        }
        if(candidates.empty()) break;
        for(auto& n:candidates) {
            Vec end=orbitLane && orbitLane->timed ? orbitLane->waypoints[std::min(layerHorizon-1,n.survived-1)]:target;
            float future=n.futurePenalty*((oneCC || forecast.hasLasers) ? 1.f:((firing || points) ? .35f:1.f));
            float gain=n.pickupGain;
            if(gain>0) gain*=oneCC ? std::clamp((n.margin-3.f)/5.f,0.f,1.f):std::clamp((n.margin-1.f)/3.f,0.f,1.f);
            Vec delta=subtract(n.p,end);
            n.rank=n.cost+future+(recovery ? 0.f:.04f*std::sqrt(dot(delta,delta)))-gain;
        }
        auto rank=[](const Node& n) {return n.rank;};
        std::stable_sort(candidates.begin(),candidates.end(),[&](const Node& a,const Node& b){return rank(a)<rank(b);});
        beam.clear();
        std::array<bool,9> seenFirst{};
        auto firstIdx=[](Direction d) { return (d.x+1)*3+(d.y+1); };
        auto tryPush=[&](const Node& candidate) {
            for(const auto& kept:beam) if(candidate.first==kept.first && candidate.firstFocus==kept.firstFocus) {
                Vec delta=subtract(candidate.p,kept.p);
                if(dot(delta,delta)<(recovery ? 4.f:64.f)) return;
            }
            beam.push_back(candidate);
        };
        if(!shortOrbit && layer+1<layerSteps) {
            for(const auto& candidate:candidates) {
                int idx=firstIdx(candidate.first);
                if(seenFirst[idx]) continue;
                seenFirst[idx]=true;
                beam.push_back(candidate);
                if(beam.size()==size_t(width)) break;
            }
            // Preserve extreme spatial escape flanks (left, right, up, down) so the
            // beam never collapses into a single closing scissor or curtain pocket.
            if(beam.size()+4<=size_t(width)) {
                const Node *minX=nullptr,*maxX=nullptr,*minY=nullptr,*maxY=nullptr;
                for(const auto& c:candidates) {
                    if(!minX || c.p.x<minX->p.x) minX=&c;
                    if(!maxX || c.p.x>maxX->p.x) maxX=&c;
                    if(!minY || c.p.y<minY->p.y) minY=&c;
                    if(!maxY || c.p.y>maxY->p.y) maxY=&c;
                }
                for(const Node* extreme:{minX,maxX,minY,maxY}) {
                    if(!extreme || beam.size()==size_t(width)) continue;
                    bool already=false;
                    for(const auto& kept:beam) {
                        Vec delta=subtract(extreme->p,kept.p);
                        if(dot(delta,delta)<256.f) { already=true; break; }
                    }
                    if(!already) beam.push_back(*extreme);
                }
            }
        }
        for(const auto& candidate:candidates) {
            if(beam.size()==size_t(width)) break;
            tryPush(candidate);
        }
        if(layer+1==layerSteps) {
            const Node* best=&beam.front();
            const float grazeFloor=rage ? 7.f:8.f;
            const bool canGraze=!oneCC && graze && best->margin>=grazeFloor;
            const float humanFloor=lunaticMode ? 7.f:5.f;
            const bool canHuman=!oneCC && human && !urgentTarget && best->margin>=humanFloor;
            if(canHuman || canGraze) {
                const float floor=canGraze ? grazeFloor:std::min(best->margin,6.f);
                const float limit=rank(*best)+(rage ? 1.4f:1.2f);
                std::array<float,18> bonuses;
                bonuses.fill(-1);
                auto adjusted=[&](const Node& n) {
                    float cost=rank(n);
                    if(canHuman) cost+=human->penalty(n.first,n.firstFocus,p,target,preferSlow);
                    if(canGraze) {
                        auto& bonus=bonuses[(n.first.x+1)*3+n.first.y+1+9*n.firstFocus];
                        if(bonus<0) bonus=grazeBonus(*graze,p,velocity(n.first,n.firstFocus ? slow:fast),radius,rage);
                        cost-=bonus;
                    }
                    return cost;
                };
                for(const auto& n:candidates) {
                    if(rank(n)>limit) break;
                    if(n.margin>=floor && adjusted(n)<adjusted(*best)) best=&n;
                }
            }
            return decision(*best,best->survived);
        }
        start+=stepLen;
    }
    if(!recovery && fallback.survived<12) {
        // A padded search can reject every first step even when the real
        // player still fits. Search the swept segments at the real radius,
        // with smaller steps and no item, attack, style or graze rewards.
        auto exit=choose(p,fast,slow,radius,forecast,target,{},preferSlow,forcedSlow,
                         previous,0,{},capturePath,nullptr,nullptr,nullptr,true,false,lunaticMode,nullptr,true,false,oneCC);
        if(exit.safeFrames>fallback.survived) return exit;
    } else if(points && fallback.survived>=12) {
        auto exit=choose(p,fast,slow,radius,forecast,target,wanted,preferSlow,forcedSlow,
                         previous,turnCost,orbitLane,capturePath,nullptr,nullptr,nullptr,allowEdgeTarget,urgentTarget,lunaticMode,nullptr,false,rage,oneCC);
        if(exit.safeFrames>fallback.survived) return exit;
    }
    if(fallback.survived==0) {
        const bool alreadyInside=forecast.clearance(p,p,0,radius)<=0;
        float best=-std::numeric_limits<float>::infinity();
        for(int focus=forcedSlow ? 1:0;focus<=1;++focus)
        for(int x=-1;x<=1;++x) for(int y=-1;y<=1;++y) {
            Direction d{x,y}; Vec v=velocity(d,focus ? slow:fast);
            Vec next{std::clamp(p.x+v.x,8.f,376.f),std::clamp(p.y+v.y,16.f,432.f)};
            float room=alreadyInside
                ? forecast.clearance(next,next,1,radius)
                : std::min(forecast.clearance(p,next,0,radius),forecast.clearance(next,next,1,radius));
            float score=room-.005f*std::hypot(next.x-target.x,next.y-target.y);
            if(score>best) { best=score; fallback.first=d; fallback.firstFocus=bool(focus); }
        }
    }
    return decision(fallback,fallback.survived);
}
} // namespace navigation

struct SweepSurvival {
    bool active=false,flankReached=false,wideSword=false;
    int side=-1;
    Vec pivot{};
    uint32_t seen=0;
    unsigned lastSlot=0;
    std::optional<Vec> update(Vec player,const std::vector<Laser>& lasers,uint32_t frame) {
        const Laser* sword=nullptr;
        // Activate flanking escape for wide sweeping beams (e.g. Laevateinn) OR
        // fast rotating beams whose tip sweeps faster than player speed near the bottom.
        for(const auto& laser:lasers) if(laser.phase!=2 && laser.end-laser.start>220 && laser.origin.y<280 &&
            (laser.width>=64 || (std::abs(laser.turn)>.004f && std::abs(laser.turn)*std::abs(laser.end-laser.start)>3.5f))) {
            if(!sword || laser.width>sword->width) sword=&laser;
        }
        if(sword) {
            if(!active || sword->slot!=lastSlot || frame-seen>2) {
                side=player.x<sword->origin.x ? -1:1;
                if(sword->width<64) {
                    // For thin fast rotating beams (including inward scissor pairs),
                    // check whether crossing to the nearer flank is actually shorter
                    // and avoids getting pinned against the edge behind the boss.
                    float flankL=std::clamp(sword->origin.x-145.f,28.f,356.f);
                    float flankR=std::clamp(sword->origin.x+145.f,28.f,356.f);
                    float costL=std::abs(flankL-player.x)+std::max(0.f,80.f-std::abs(flankL-sword->origin.x))*2.5f;
                    float costR=std::abs(flankR-player.x)+std::max(0.f,80.f-std::abs(flankR-sword->origin.x))*2.5f;
                    // For paired rays it is the distance to the outside of
                    // the cone, not to the *clamped* flank, that matters.
                    const bool paired=std::any_of(lasers.begin(),lasers.end(),[&](const auto& other) {
                        return navigation::closingBeams(*sword,other);
                    });
                    if(!paired) side=costL<=costR ? -1:1;
                }
                flankReached=false;
            }
            active=true; pivot=sword->origin; seen=frame; lastSlot=sword->slot; wideSword=sword->width>=64;
        } else if(active && frame-seen>(wideSword ? 45u:16u)) active=false;
        if(!active) return std::nullopt;
        float flank=std::clamp(pivot.x+side*145.f,28.f,356.f);
        if(std::abs(player.x-flank)<28 || player.y<pivot.y-35) flankReached=true;
        // Never send the player to y=72 behind thin boss lasers where 360-degree
        // rings pin them to the top wall (y=16). Keep a safe horizontal flank lane.
        if(flankReached) return Vec{flank,wideSword ? 40.f:std::clamp(pivot.y+120.f,180.f,260.f)};
        return Vec{flank,wideSword ? std::clamp(pivot.y+90.f,150.f,280.f):std::clamp(pivot.y+120.f,180.f,260.f)};
    }
};
