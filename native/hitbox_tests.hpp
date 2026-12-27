#pragma once
#include "hitboxes.hpp"

template<typename Require>
void hitboxTests(Require require) {
    hitboxes::Frame frame;
    std::vector<Enemy> enemies{
        {{192,100},{},{60,30},900,true,true,true},
        {{60,120},{},{24,24},10,false,false,true},
        {{80,120},{},{24,24},10,false,true,false},
        {{80,120},{},{24,24},0,false,true,true},
        {{90,120},{},{24,24},5,false,false,false}
    };
    std::vector<Bullet> shots{
        {{30,40},{1,0},3},{{40,40},{},2,0,2},{{50,40},{},3,0,5},{{500,40},{},3}
    };
    Laser beam;
    beam.origin={20,80}; beam.start=5; beam.end=180; beam.maxLength=100; beam.width=16;
    beam.phase=1; beam.speed=10; beam.turn=.02f; beam.drift={2,0};
    Laser warning=beam; warning.angle=1.570796327f; warning.phase=0;
    Laser fading=beam; fading.phase=2;
    frame.capture(true,false,enemies,shots,{beam});
    require(frame.enemies.size()==4 && frame.bullets.empty() && frame.lasers.empty(),
            "Enemy-only overlay ignores shots, beams and inactive enemies");
    const auto& target=frame.enemies[0]; const auto& body=frame.enemies[1];
    require(!target.contact && target.min.x==162 && target.max.y==115 &&
            body.contact && body.min.x==172 && body.max.y==110,
            "Boss damage and body contact use separate unpadded rectangles");
    require(frame.enemies[2].contact && !frame.enemies[3].contact,
            "Collidable and damageable flags work independently");
    frame.capture(false,true,enemies,shots,{beam,warning,fading});
    require(frame.enemies.empty() && frame.bullets.size()==2 && frame.bullets[0].radius==3 &&
            !frame.bullets[0].warning && frame.bullets[1].warning,
            "Spell outlines separate active and spawning shots, skip cancelled shots and clear enemy data");
    require(frame.lasers.size()==2 && !frame.lasers[0].warning && frame.lasers[1].warning,
            "Laser overlay distinguishes warning and active phases and drops fading beams");
    const auto& h=frame.lasers[0]; const auto& v=frame.lasers[1];
    require(h.a.x==100 && h.a.y==76 && h.c.x==200 && h.c.y==84,
            "Beam uses present length cap and quarter-width on each side");
    require(std::abs(v.a.x-24)<.001f && std::abs(v.a.y-160)<.001f &&
            std::abs(v.c.x-16)<.001f && std::abs(v.c.y-260)<.001f,
            "Rotated warning uses its current angle without a predicted sweep");
    frame.capture(false,true,enemies,shots,{beam,warning},false,{42,40},1.25f,12);
    require(!frame.havePlayer && frame.bullets.size()==1 && !frame.bullets[0].warning && frame.lasers.empty(),
            "Danger filter works independently and hides spawning bullets and distant lasers");
    frame.capture(false,true,enemies,shots,{beam,warning},false,{170,93},1.25f,10);
    require(frame.lasers.size()==1 && frame.bullets.empty(),"Danger radius measures distance from the active beam edge");
    frame.capture(false,false,enemies,shots,{beam});
    require(frame.enemies.empty() && frame.bullets.empty() && frame.lasers.empty() && !frame.havePlayer,
            "Pausing or disabling both overlays clears all hitboxes");
    frame.capture(false,false,enemies,shots,{beam},true,{192,360},1.25f);
    require(frame.havePlayer && frame.player.x==192 && frame.player.y==360 && frame.playerRadius==1.25f && frame.enemies.empty(),
            "Player hitbox captures independently from enemy and spell overlays");
    frame.capture(false,false,enemies,shots,{beam},true,{192,360},0.f);
    require(!frame.havePlayer,"Zero player radius is ignored safely");
}
