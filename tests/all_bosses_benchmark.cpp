// Comprehensive offline Lunatic boss-fight verification for Touhou 6 New Classic.
// Covers ALL 7 stage bosses (Rumia, Cirno, Meiling, Patchouli, Sakuya, Remilia,
// and Extra Patchouli midboss + Flandre across all 16 profiles + Extra non-spell).
//
// Uses verified th06nc.exe physics:
//   - 0x0400 bounces off all 4 walls (including bottom y>=448)
//   - 0x0800 bounces off 3 walls (left/right/top only, NOT bottom)
//   - 0x0001 initial speed burst using curSpeed + 5 - age * 5/16
//   - 0x0010 linear acceleration, 0x0020 curved turn + speed acceleration
//   - 0x0040 / 0x0100 / 0x0080 slowdown + turn (0x0080 aims at LIVE player!)
//   - state 2/3/4 bullets move at 1/2, 1/2.5, 1/3 speed and may activate early (age>=1..4)
//   - LaserTracker measures turn/drift from consecutive frames (1-frame real-game lag)
//   - Exact 2/3 AABB enemy-body collision and capsule/box laser collision
//   - Occasional missed input polls, dialogue-entry traps, and corner starts
//   - Zero bombs ever used.
#include "autoplay.hpp"
#include "matrix_profiles.hpp"
#include <atomic>
#include <mutex>
#include <thread>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <vector>

static constexpr float kPi = 3.141592654f;

// Exact th06nc.exe reference bullet step (distinct from planner.hpp so bugs in
// planner.hpp are actually caught by the test!).
static Bullet gameStepBullet(Bullet b, Vec playerPos, int wakeAge) {
    if (b.state != 1) {
        float div = b.state == 2 ? 2.f : b.state == 3 ? 2.5f : 3.f;
        b.p = {b.p.x + b.v.x / div, b.p.y + b.v.y / div};
        if (++b.age >= wakeAge) {
            b.state = 1;
            b.age = 0;
        }
        return b;
    }
    int age = std::max(0, b.age);
    if (b.exFlags & 0x0001u) {
        if (age <= 16) {
            float spd = b.curSpeed + 5.f - float(age) * 5.f * 0.0625f;
            b.v = {std::cos(b.angle) * spd, std::sin(b.angle) * spd};
        } else {
            b.exFlags &= ~uint16_t(0x0001u);
        }
    } else if (b.exFlags & 0x0010u) {
        if (age < b.exDuration) {
            b.v.x += b.accel.x;
            b.v.y += b.accel.y;
            b.angle = std::atan2(b.v.y, b.v.x);
        } else {
            b.exFlags &= ~uint16_t(0x0010u);
        }
    } else if (b.exFlags & 0x0020u) {
        if (age < b.exDuration) {
            b.angle = std::remainder(b.angle + b.angVel, 2.f * kPi);
            b.curSpeed += b.speedAcc;
            b.v = {std::cos(b.angle) * b.curSpeed, std::sin(b.angle) * b.curSpeed};
        } else {
            b.exFlags &= ~uint16_t(0x0020u);
        }
    }
    if (b.exFlags & (0x0040u | 0x0100u | 0x0080u)) {
        if (b.exInterval > 0) {
            int nextStep = (b.exCounter + 1) * b.exInterval;
            if (age >= nextStep) {
                if (b.exFlags & 0x0040u) b.angle = std::remainder(b.angle + b.exAngle, 2.f * kPi);
                else if (b.exFlags & 0x0100u) b.angle = b.exAngle;
                else b.angle = std::atan2(playerPos.y - b.p.y, playerPos.x - b.p.x) + b.exAngle;
                if (++b.exCounter >= b.exLimit) b.exFlags &= ~uint16_t(0x01c0u);
                b.curSpeed = b.speed;
                b.v = {std::cos(b.angle) * b.curSpeed, std::sin(b.angle) * b.curSpeed};
            } else {
                float frac = float(age - b.exCounter * b.exInterval) / float(b.exInterval);
                float spd = b.curSpeed - b.curSpeed * frac;
                b.v = {std::cos(b.angle) * spd, std::sin(b.angle) * spd};
            }
        } else {
            b.exFlags &= ~uint16_t(0x01c0u);
        }
    } else if (b.exFlags & 0x0400u) {
        // Verified th06nc.exe: 0x0400 bounces off ALL 4 walls including bottom y>=448.
        bool bounced = false;
        if ((b.p.x < 0 && b.v.x < 0) || (b.p.x >= 384 && b.v.x > 0)) {
            b.angle = std::remainder(kPi - b.angle, 2.f * kPi);
            b.v.x = -b.v.x;
            bounced = true;
        }
        if ((b.p.y < 0 && b.v.y < 0) || (b.p.y >= 448 && b.v.y > 0)) {
            b.angle = -b.angle;
            b.v.y = -b.v.y;
            bounced = true;
        }
        if (bounced) {
            b.curSpeed = b.speed;
            b.v = {std::cos(b.angle) * b.curSpeed, std::sin(b.angle) * b.curSpeed};
            if (++b.exCounter >= b.exLimit) b.exFlags &= ~uint16_t(0x0400u);
        }
    } else if (b.exFlags & 0x0800u) {
        // Verified th06nc.exe: 0x0800 bounces off left/right/top ONLY (not bottom).
        bool bounced = false;
        if ((b.p.x < 0 && b.v.x < 0) || (b.p.x >= 384 && b.v.x > 0)) {
            b.angle = std::remainder(kPi - b.angle, 2.f * kPi);
            b.v.x = -b.v.x;
            bounced = true;
        }
        if (b.p.y < 0 && b.v.y < 0) {
            b.angle = -b.angle;
            b.v.y = -b.v.y;
            bounced = true;
        }
        if (bounced) {
            b.curSpeed = b.speed;
            b.v = {std::cos(b.angle) * b.curSpeed, std::sin(b.angle) * b.curSpeed};
            if (++b.exCounter >= b.exLimit) b.exFlags &= ~uint16_t(0x0800u);
        }
    }
    b.p = {b.p.x + b.v.x, b.p.y + b.v.y};
    ++b.age;
    return b;
}

struct BossSpec {
    const char* name;
    int stage;          // 1..7 (7 = Extra)
    int cardIndex;      // -1 = story, 0..15 = Extra spell, 16 = non-spell
    int hp;
    const char* spellKey;
};

struct HitInfo {
    int frame = -1, phase = -1, safe = -1, bullets = 0;
    const char* cause = "";
    Vec player{};
};

struct RunStats {
    int hits = 0, bulletHits = 0, laserHits = 0, bodyHits = 0;
    int bounce4Hits = 0, reaimHits = 0, spawnWakeHits = 0, curveHits = 0, freezeHits = 0;
    int peakBullets = 0, frames = 0;
    bool killed = false;
    int damage = 0, firstKill = -1, focusedFrames = 0;
    HitInfo first;
};

static bool gameLaserHit(Vec a, Vec b, float playerRadius, const Laser& l) {
    if (l.phase != 1) return false;
    Vec ax{std::cos(l.angle), std::sin(l.angle)};
    float s = std::max({0.f, l.start, l.end - l.maxLength});
    float e = std::max(s, l.end);
    Vec la{l.origin.x + ax.x * s, l.origin.y + ax.y * s};
    Vec lb{l.origin.x + ax.x * e, l.origin.y + ax.y * e};
    return segmentDistance(a, b, la, lb) <= l.width * 0.25f + playerRadius;
}

static RunStats runFight(const BossSpec& spec, int seed, bool scoreMode, bool rage, bool oneCC,
                         std::vector<double>& timings, const matrix::Pilot* profile=nullptr,
                         int level=3, bool humanizer=false) {
    // Keep the historical non-spell seed stable when extending the card list.
    const int seedIndex=spec.stage==7 && spec.cardIndex==int(extraProfiles.size()) ? 13:spec.cardIndex;
    std::mt19937 rng(uint32_t(seed * 251 + spec.stage * 1013 + (seedIndex + 3) * 97));
    auto rand01 = [&]() { return float(rng() % 10000) / 10000.f; };
    auto randRange = [&](float a, float b) { return a + (b - a) * rand01(); };

    State s{};
    s.fast = profile ? profile->fast : (seed % 3 == 0 ? 5.f : 4.f);
    s.slow = profile ? profile->slow : s.fast / 2;
    s.radius = profile ? profile->radius : 1.25f;
    s.difficulty = spec.stage==7 ? 4 : level;
    s.power = 128;
    s.bombs = 0;
    s.active = true;
    s.dialogue = false;
    s.scene = 2;
    s.player = (seed % 5 == 1) ? Vec{30.f, 410.f} : (seed % 5 == 2) ? Vec{354.f, 410.f} : Vec{192.f, 365.f};

    Enemy boss{{192.f, 108.f}, {}, {56.f, 56.f}, spec.hp, true, true, true, -2};
    s.enemies.push_back(boss);

    struct SimBullet { Bullet b; uint8_t tag; int wakeAge; };
    // tags: 0=normal, 1=reaim(0x0080), 2=bounce4(0x0400), 3=curve(0x0010/0x0020/0x0001), 4=freeze/burst, 5=bounce3(0x0800)
    struct SimLaser { Laser l; float trueTurn; Vec trueDrift; };

    std::vector<SimBullet> simBullets;
    std::vector<SimLaser> simLasers;
    struct Shot { Vec p; float speed, halfWidth, homing; int damage; };
    std::vector<Shot> shots;
    uint32_t nextSlot = 0;
    // Controlled density tiers for the stress test, not exact ECL scripts.
    // Keep the full set of aimed shots, lasers and all Extra patterns.
    int emitted=0;
    auto pushB = [&](Bullet bul, uint8_t tag, int wakeAge = 2) {
        if (s.difficulty<3 && tag!=1 && (++emitted*7)%10 >= 4+2*s.difficulty) return;
        if (simBullets.size() >= 600u) return;
        simBullets.push_back({bul, tag, wakeAge});
    };
    auto pushL = [&](Laser l, float turn, Vec drift = {}) {
        if (simLasers.size() >= 32u) return;
        l.slot = nextSlot++ % 64u;
        l.turn = 0; l.drift = {};
        simLasers.push_back({l, turn, drift});
    };

    const bool startInDialogue = (spec.stage <= 6 && seed % 4 == 0);
    if (startInDialogue) {
        s.player = {192.f, 134.f};
        s.dialogue = true;
        s.enemies[0].collidable = false;
        s.enemies[0].damageable = false;
        s.arrivingBoss = s.enemies[0];
    }

    AutoPilot pilot;
    LaserTracker tracker;
    RunStats stats;
    int invulnUntil = 0;
    int timeStopFreeze = 0;
    int freezeLaunchAt = -1;
    Direction lastDir{};
    bool lastFocus = false;
    int lastSafe = 50;
    int maxFrames = (spec.stage == 7 && spec.cardIndex >= 0) ? 720 : 1800;
    int phaseLen = 360;
    // Always exercise all four phases in matrix mode. Keep the target alive
    // after the damage threshold and count hits over the same time window.
    if(profile && spec.stage<=6) maxFrames=phaseLen*4+(startInDialogue ? 60:0);

    for (int f = 0; f < maxFrames; ++f) {
        s.simulationFrame = uint32_t(f);
        auto& e = s.enemies[0];

        if (startInDialogue && f == 58) {
            s.dialogue = false;
            s.arrivingBoss.reset();
        }
        if (startInDialogue && f == 60) {
            e.collidable = true;
            e.damageable = true;
        }
        const int af = startInDialogue ? std::max(0, f - 60) : f;
        const int phase = (spec.stage == 7 && spec.cardIndex >= 0) ? spec.cardIndex : (af / phaseLen) % 4;
        const int pf = (spec.stage == 7 && spec.cardIndex >= 0) ? af : af % phaseLen;
        s.spellKey = spec.spellKey ? spec.spellKey : "";
        s.spell = spec.stage==7 ? (spec.cardIndex<int(extraProfiles.size()) ? 118+spec.cardIndex : -1) :
                  (phase > 0 ? spec.stage * 10 + phase : -1);
        s.spellState = s.spell >= 0 ? 1 : 0;

        // Boss motion
        if (!s.dialogue && e.collidable) {
            if (spec.stage == 7 && spec.cardIndex == 4) {
                // Realistic th06nc.exe Laevateinn sweep (y=47..60, from laev18-snapshot.txt + th6_01).
                int cyc = pf % 650;
                Vec targetB{192.f, 60.f};
                if (cyc < 45) targetB = {192.f, 60.f};
                else if (cyc < 140) targetB = {192.f, 47.f};
                else if (cyc < 190) targetB = {40.f, 47.f};
                else if (cyc < 280) targetB = {348.f, 47.f};
                else if (cyc < 340) targetB = {348.f, 47.f};
                else if (cyc < 410) targetB = {104.f, 47.f};
                e.v = {std::clamp(targetB.x - e.p.x, -3.6f, 3.6f), std::clamp((targetB.y - e.p.y) * 0.2f, -2.f, 2.f)};
            } else if (spec.stage == 7 && spec.cardIndex == 7) {
                // Maze of Love: center pivot
                e.v = {std::clamp((192.f - e.p.x) * 0.12f, -3.f, 3.f), std::clamp((224.f - e.p.y) * 0.12f, -3.f, 3.f)};
            } else {
                float ampX = (spec.stage == 1 ? 85.f : spec.stage == 4 ? 95.f : 115.f);
                float tx = 192.f + std::sin(af * (0.020f + 0.002f * spec.stage) + seed) * ampX;
                float ty = 104.f + std::cos(af * 0.033f + seed * 0.5f) * 24.f;
                if (spec.stage == 5 && phase == 3 && pf % 90 == 0) tx = randRange(64.f, 320.f);
                e.v = {std::clamp((tx - e.p.x) * 0.12f, -4.0f, 4.0f), std::clamp((ty - e.p.y) * 0.12f, -2.2f, 2.2f)};
            }
            const bool sword=spec.stage==7 && spec.cardIndex==4;
            e.p.x = std::clamp(e.p.x + e.v.x, sword ? 40.f : 48.f, sword ? 348.f : 336.f);
            e.p.y = std::clamp(e.p.y + e.v.y, sword ? 47.f : 68.f, spec.stage == 7 && spec.cardIndex == 7 ? 230.f : 156.f);
        }

        // Pattern emission
        if (!s.dialogue && e.collidable && timeStopFreeze == 0) {
            if (spec.stage == 1) {
                // Stage 1: Rumia (Moonlight Ray laser, Night Bird crossing spreads, Demarcation curved rings)
                if (phase == 0) {
                    if (pf % 22 == 0) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int k = -4; k <= 4; ++k) {
                            float a = aim + k * 0.16f;
                            pushB({e.p, {std::cos(a) * 3.1f, std::sin(a) * 3.1f}, 3.2f, 0, 2, 0}, 0, 1);
                        }
                    }
                    if (pf % 28 == 14) {
                        for (int k = 0; k < 24; ++k) {
                            float a = pf * 0.08f + k * (2 * kPi / 24.f);
                            pushB({e.p, {std::cos(a) * 2.2f, std::sin(a) * 2.2f}, 4.5f, 0, 2, 0}, 0, 2);
                        }
                    }
                } else if (phase == 1) {
                    // Moonlight Ray: fast thin aimed warning lasers + rings
                    if (pf % 54 == 8) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (float off : {-0.14f, 0.14f}) {
                            Laser l{};
                            l.origin = e.p; l.angle = aim + off; l.start = 16; l.end = l.maxLength = 520;
                            l.width = 22; l.phase = 0; l.startTime = 24; l.duration = 40;
                            pushL(l, 0.0f);
                        }
                    }
                    if (pf % 18 == 0) {
                        for (int k = 0; k < 22; ++k) {
                            float a = pf * 0.06f + seed + k * (2 * kPi / 22.f);
                            pushB({e.p, {std::cos(a) * 2.4f, std::sin(a) * 2.4f}, 3.0f, 0, 2, 0}, 0, 1);
                        }
                    }
                } else if (phase == 2) {
                    // Night Bird: dense crossing counter-rotating lines
                    if (pf % 12 == 0) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        int side = (pf / 12) % 2 ? 1 : -1;
                        for (int k = 0; k < 9; ++k) {
                            float a = aim + side * (-0.5f + k * 0.125f);
                            float spd = 2.0f + k * 0.25f;
                            Bullet bul{e.p, {std::cos(a) * spd, std::sin(a) * spd}, 3.0f, 0, 2, 0x0020u};
                            bul.speed = bul.curSpeed = spd; bul.angle = a;
                            bul.angVel = side * 0.014f; bul.speedAcc = 0.01f; bul.exDuration = 36;
                            pushB(bul, 3, 2);
                        }
                    }
                } else {
                    // Demarcation: dense alternating curved rings + aimed red orbs
                    if (pf % 14 == 0) {
                        int sgn = (pf / 14) % 2 ? 1 : -1;
                        for (int k = 0; k < 28; ++k) {
                            float a = pf * 0.05f + k * (2 * kPi / 28.f);
                            Bullet bul{e.p, {std::cos(a) * 2.5f, std::sin(a) * 2.5f}, 3.2f, 0, 2, 0x0020u};
                            bul.speed = bul.curSpeed = 2.5f; bul.angle = a;
                            bul.angVel = sgn * 0.022f; bul.speedAcc = 0.012f; bul.exDuration = 40;
                            pushB(bul, 3, 1);
                        }
                    }
                    if (pf % 32 == 10) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        pushB({e.p, {std::cos(aim) * 3.6f, std::sin(aim) * 3.6f}, 6.5f, 0, 2, 0}, 0, 1);
                    }
                }
            } else if (spec.stage == 2) {
                // Stage 2: Cirno (Icicle Fall, Hailstorm, Perfect Freeze, Diamond Blizzard)
                if (phase == 0) {
                    // Dense aimed ice bursts + 0x0001 fast initial burst
                    if (pf % 16 == 0) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int k = -5; k <= 5; ++k) {
                            float a = aim + k * 0.13f;
                            Bullet bul{e.p, {std::cos(a) * 2.8f, std::sin(a) * 2.8f}, 3.2f, 0, 1, 0x0001u};
                            bul.speed = bul.curSpeed = 2.8f; bul.angle = a;
                            pushB(bul, 3, 1);
                        }
                    }
                } else if (phase == 1) {
                    // Icicle Fall (Lunatic: side streams closing in + center aimed)
                    if (pf % 10 == 0) {
                        for (int side : {-1, 1}) for (int k = 0; k < 4; ++k) {
                            float a = 1.5707963f + side * (0.28f + k * 0.19f);
                            Bullet bul{e.p, {std::cos(a) * 2.6f, std::sin(a) * 2.6f}, 2.8f, 0, 2, 0x0010u};
                            bul.accel = {-side * 0.03f, 0.028f}; bul.exDuration = 48;
                            pushB(bul, 3, 1);
                        }
                    }
                    if (pf % 20 == 5) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int k = -2; k <= 2; ++k) {
                            float a = aim + k * 0.18f;
                            pushB({e.p, {std::cos(a) * 3.5f, std::sin(a) * 3.5f}, 3.2f, 0, 2, 0}, 0, 1);
                        }
                    }
                } else if (phase == 2) {
                    // Perfect Freeze: dense spray -> freeze -> randomized re-launch!
                    if (pf % 110 < 48 && pf % 4 == 0) {
                        for (int k = 0; k < 5; ++k) {
                            float a = randRange(0.f, 2 * kPi);
                            float spd = randRange(1.8f, 4.2f);
                            pushB({e.p, {std::cos(a) * spd, std::sin(a) * spd}, 3.5f, 0, 2, 0}, 4, 2);
                        }
                    }
                    if (pf % 110 == 50) {
                        for (auto& sb : simBullets) { sb.b.v = {}; sb.b.state = 1; }
                        freezeLaunchAt = f + 34;
                    }
                    if (pf % 110 == 92) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int k = -6; k <= 6; ++k) {
                            float a = aim + k * 0.13f;
                            pushB({e.p, {std::cos(a) * 3.2f, std::sin(a) * 3.2f}, 3.5f, 0, 2, 0}, 0, 1);
                        }
                    }
                } else {
                    // Diamond Blizzard: fast random-angle icicle rain + 0x0800 wall bounces
                    if (pf % 6 == 0) {
                        for (int k = 0; k < 4; ++k) {
                            float a = randRange(0.15f, kPi - 0.15f);
                            float spd = randRange(2.4f, 3.8f);
                            Bullet bul{e.p, {std::cos(a) * spd, std::sin(a) * spd}, 3.0f, 0, 2, uint16_t(k == 0 ? 0x0800u : 0u)};
                            bul.speed = bul.curSpeed = spd; bul.angle = a; bul.exLimit = 1;
                            pushB(bul, k == 0 ? 5 : 0, 1);
                        }
                    }
                }
            } else if (spec.stage == 3) {
                // Stage 3: Hong Meiling (Rainbow Wind Chime, Colorful Rain, Flower Dream)
                if (phase == 0) {
                    if (pf % 10 == 0) {
                        int cnt = 26;
                        for (int k = 0; k < cnt; ++k) {
                            float a = pf * 0.12f + seed + k * (2 * kPi / cnt);
                            float spd = 2.6f + 0.5f * ((k % 3) == 0);
                            pushB({e.p, {std::cos(a) * spd, std::sin(a) * spd}, 3.0f, 0, 2, 0}, 0, 2);
                        }
                    }
                } else if (phase == 1) {
                    // Rainbow Wind Chime: dense multi-speed rainbow spirals
                    if (pf % 8 == 0) {
                        float base = pf * 0.18f + (pf % 32 < 16 ? 0.f : 0.1f);
                        for (int k = 0; k < 18; ++k) {
                            float a = base + k * (2 * kPi / 18.f);
                            float spd = 2.0f + (k % 4) * 0.45f;
                            pushB({e.p, {std::cos(a) * spd, std::sin(a) * spd}, 3.2f, 0, 2, 0}, 0, 1);
                        }
                    }
                } else if (phase == 2) {
                    // Colorful Rain: vertical + slanted rain + aimed knives
                    if (pf % 10 == 0) {
                        for (int k = 0; k < 16; ++k) {
                            float x = randRange(16.f, 368.f);
                            float a = 1.5707963f + randRange(-0.35f, 0.35f);
                            float spd = randRange(2.3f, 3.6f);
                            pushB({{x, 24.f}, {std::cos(a) * spd, std::sin(a) * spd}, 3.0f, 0, 2, 0}, 0, 2);
                        }
                    }
                    if (pf % 20 == 4) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int k = -3; k <= 3; ++k) {
                            float a = aim + k * 0.15f;
                            pushB({e.p, {std::cos(a) * 3.8f, std::sin(a) * 3.8f}, 2.8f, 0, 2, 0}, 0, 1);
                        }
                    }
                } else {
                    // Extreme Colorful Typhoon: counter-rotating curved walls + dense rings
                    if (pf % 9 == 0) {
                        int sgn = (pf / 9) % 2 ? 1 : -1;
                        for (int k = 0; k < 20; ++k) {
                            float a = pf * 0.09f + k * (2 * kPi / 20.f);
                            Bullet bul{e.p, {std::cos(a) * 2.5f, std::sin(a) * 2.5f}, 3.2f, 0, 2, 0x0020u};
                            bul.speed = bul.curSpeed = 2.5f; bul.angle = a;
                            bul.angVel = sgn * 0.017f; bul.speedAcc = 0.015f; bul.exDuration = 36;
                            pushB(bul, 3, 1);
                        }
                    }
                }
            } else if (spec.stage == 4) {
                // Stage 4: Patchouli Knowledge (elemental lasers, 0x0400 metal bounces, gravity/accel, Royal Flare)
                if (phase == 0) {
                    // Non-spell: multi-laser fan + aimed medium orbs
                    if (pf % 60 == 10) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int k = -2; k <= 2; ++k) {
                            Laser l{};
                            l.origin = e.p; l.angle = aim + k * 0.28f; l.start = 16; l.end = l.maxLength = 520;
                            l.width = 22; l.phase = 0; l.startTime = 24; l.duration = 36;
                            pushL(l, 0.f);
                        }
                    }
                    if (pf % 16 == 0) {
                        for (int k = 0; k < 22; ++k) {
                            float a = pf * 0.07f + k * (2 * kPi / 22.f);
                            pushB({e.p, {std::cos(a) * 2.8f, std::sin(a) * 2.8f}, 4.5f, 0, 2, 0}, 0, 1);
                        }
                    }
                } else if (phase == 1) {
                    // Metal Fatigue: 4-wall bouncing (0x0400!) dense rings!
                    if (pf % 22 == 0) {
                        float base = pf * 0.14f + seed;
                        for (int k = 0; k < 24; ++k) {
                            float a = base + k * (2 * kPi / 24.f);
                            Bullet bul{e.p, {std::cos(a) * 3.1f, std::sin(a) * 3.1f}, 3.6f, 0, 2, 0x0400u};
                            bul.speed = bul.curSpeed = 3.1f; bul.angle = a; bul.exLimit = 1;
                            pushB(bul, 2, 1);
                        }
                    }
                    if (pf % 16 == 8) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int k = -3; k <= 3; ++k) {
                            float a = aim + k * 0.17f;
                            pushB({e.p, {std::cos(a) * 3.3f, std::sin(a) * 3.3f}, 3.2f, 0, 2, 0}, 0, 1);
                        }
                    }
                } else if (phase == 2) {
                    // Agni Shine / Princess Undine: linear accel + rotating laser pair
                    if (pf % 14 == 0) {
                        for (int k = 0; k < 22; ++k) {
                            float a = pf * 0.11f + k * (2 * kPi / 22.f);
                            Bullet bul{e.p, {std::cos(a) * 1.9f, std::sin(a) * 1.9f}, 3.8f, 0, 2, 0x0010u};
                            bul.accel = {std::cos(a) * 0.04f, std::sin(a) * 0.04f + 0.015f};
                            bul.exDuration = 50;
                            pushB(bul, 3, 1);
                        }
                    }
                    if (pf % 80 == 6) {
                        for (int sgn : {-1, 1}) {
                            Laser l{};
                            l.origin = e.p; l.angle = 1.5707963f - sgn * 0.45f;
                            l.start = 20; l.end = l.maxLength = 520;
                            l.width = 24; l.phase = 0; l.startTime = 24; l.duration = 46;
                            pushL(l, sgn * 0.011f);
                        }
                    }
                } else {
                    // Silent Selene / Royal Flare: sweeping laser + dense star-like bursts
                    if (pf % 12 == 0) {
                        for (int k = 0; k < 26; ++k) {
                            float a = pf * 0.15f + k * (2 * kPi / 26.f);
                            pushB({e.p, {std::cos(a) * 2.9f, std::sin(a) * 2.9f}, 3.2f, 0, 2, 0}, 0, 1);
                        }
                    }
                    if (pf % 72 == 12) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        Laser l{};
                        l.origin = e.p; l.angle = aim - 0.35f; l.start = 20; l.end = l.maxLength = 520;
                        l.width = 36; l.phase = 0; l.startTime = 26; l.duration = 44;
                        pushL(l, 0.013f);
                    }
                }
            } else if (spec.stage == 5) {
                // Stage 5: Sakuya Izayoi (Misdirection curves, 0x0080 live re-aim, Private Square, Killing Doll 0x0400)
                if (phase == 0) {
                    if (pf % 11 == 0) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int k = -6; k <= 6; ++k) {
                            float a = aim + k * 0.125f;
                            float spd = 3.3f + 0.22f * std::abs(k);
                            pushB({e.p, {std::cos(a) * spd, std::sin(a) * spd}, 2.8f, 0, 2, 0}, 0, 1);
                        }
                    }
                    if (pf % 18 == 9) {
                        for (int k = 0; k < 30; ++k) {
                            float a = pf * 0.05f + seed + k * (2 * kPi / 30.f);
                            pushB({e.p, {std::cos(a) * 2.3f, std::sin(a) * 2.3f}, 2.8f, 0, 2, 0}, 0, 1);
                        }
                    }
                } else if (phase == 1) {
                    // Misdirection + curved cross streams
                    if (pf % 11 == 0) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int side : {-1, 1}) for (int k = 0; k < 7; ++k) {
                            float a = aim + side * (0.16f + k * 0.14f);
                            float spd = 2.8f + k * 0.22f;
                            Bullet bul{e.p, {std::cos(a) * spd, std::sin(a) * spd}, 2.8f, 0, 2, 0x0020u};
                            bul.speed = bul.curSpeed = spd; bul.angle = a;
                            bul.angVel = -side * 0.019f; bul.speedAcc = 0.022f; bul.exDuration = 48;
                            pushB(bul, 3, 1);
                        }
                    }
                } else if (phase == 2) {
                    // Stop-and-reaim (0x0080 live player!) + Private Square freeze
                    if (pf % 28 == 0) {
                        float base = randRange(0.f, 2 * kPi);
                        for (int k = 0; k < 32; ++k) {
                            float a = base + k * (2 * kPi / 32.f);
                            Bullet bul{e.p, {std::cos(a) * 3.1f, std::sin(a) * 3.1f}, 2.8f, 0, 1, 0x0080u};
                            bul.speed = bul.curSpeed = 3.1f; bul.angle = a;
                            bul.exInterval = 28; bul.exLimit = 1; bul.exAngle = 0.f;
                            pushB(bul, 1, 1);
                        }
                    }
                    if (pf % 84 == 20) {
                        timeStopFreeze = 20;
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int k = 0; k < 24; ++k) {
                            float a = aim + k * (2 * kPi / 24.f);
                            Vec sp{std::clamp(e.p.x + std::cos(a) * 64.f, 12.f, 372.f),
                                   std::clamp(e.p.y + std::sin(a) * 64.f, 20.f, 290.f)};
                            if (std::hypot(sp.x - s.player.x, sp.y - s.player.y) < 52.f) continue;
                            Bullet bul{sp, {std::cos(a) * 3.0f, std::sin(a) * 3.0f}, 2.8f, 0, 2, 0x0400u};
                            bul.speed = bul.curSpeed = 3.0f; bul.angle = a; bul.exLimit = 1;
                            pushB(bul, 2, 1);
                        }
                    }
                } else {
                    // Killing Doll (4-wall 0x0400!) + Eternal Meek aimed stream
                    if (pf % 16 == 0) {
                        for (int k = 0; k < 26; ++k) {
                            float a = pf * 0.11f + seed + k * (2 * kPi / 26.f);
                            Bullet bul{e.p, {std::cos(a) * 3.3f, std::sin(a) * 3.3f}, 2.8f, 0, 2, 0x0400u};
                            bul.speed = bul.curSpeed = 3.3f; bul.angle = a; bul.exLimit = 1;
                            pushB(bul, 2, 1);
                        }
                    }
                    if (pf % 10 == 0) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int k = -3; k <= 3; ++k) {
                            float a = aim + k * 0.16f;
                            pushB({e.p, {std::cos(a) * 4.1f, std::sin(a) * 4.1f}, 2.8f, 0, 2, 0}, 0, 1);
                        }
                    }
                }
            } else if (spec.stage == 6) {
                // Stage 6: Remilia Scarlet (Scarlet Shoot 0x0400, Demon King Cradle, Young Demon Lord, Scarlet Gensokyo)
                if (phase == 0) {
                    if (pf % 18 == 0) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int k = -5; k <= 5; ++k) {
                            float a = aim + k * 0.18f;
                            Bullet bul{e.p, {std::cos(a) * 3.8f, std::sin(a) * 3.8f}, 5.5f, 0, 2, 0x0400u};
                            bul.speed = bul.curSpeed = 3.8f; bul.angle = a; bul.exLimit = 1;
                            pushB(bul, 2, 1);
                        }
                    }
                    if (pf % 12 == 6) {
                        for (int k = 0; k < 28; ++k) {
                            float a = pf * 0.08f + seed + k * (2 * kPi / 28.f);
                            pushB({e.p, {std::cos(a) * 2.5f, std::sin(a) * 2.5f}, 2.8f, 0, 2, 0}, 0, 1);
                        }
                    }
                } else if (phase == 1) {
                    if (pf % 12 == 0) {
                        for (int k = 0; k < 24; ++k) {
                            float a = pf * 0.13f + seed + k * (2 * kPi / 24.f);
                            Bullet bul{e.p, {std::cos(a) * 2.2f, std::sin(a) * 2.2f}, 4.2f, 0, 2, 0x0010u};
                            bul.accel = {std::cos(a) * 0.045f, std::sin(a) * 0.045f}; bul.exDuration = 48;
                            pushB(bul, 3, 1);
                        }
                    }
                    if (pf % 60 == 10) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (float off : {-0.28f, 0.28f}) {
                            Laser l{};
                            l.origin = e.p; l.angle = aim + off; l.start = 20; l.end = l.maxLength = 520;
                            l.width = 28; l.phase = 0; l.startTime = 22; l.duration = 34;
                            pushL(l, 0.f);
                        }
                    }
                } else if (phase == 2) {
                    if (pf % 16 == 0) {
                        for (int k = 0; k < 26; ++k) {
                            float a = pf * 0.09f + seed + k * (2 * kPi / 26.f);
                            pushB({e.p, {std::cos(a) * 2.7f, std::sin(a) * 2.7f}, 6.0f, 0, 2, 0}, 0, 1);
                        }
                    }
                    if (pf % 30 == 14) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int k = -4; k <= 4; ++k) {
                            float a = aim + k * 0.21f;
                            Bullet bul{e.p, {std::cos(a) * 3.4f, std::sin(a) * 3.4f}, 2.8f, 0, 1, 0x0080u};
                            bul.speed = bul.curSpeed = 3.4f; bul.angle = a;
                            bul.exInterval = 24; bul.exLimit = 1;
                            pushB(bul, 1, 1);
                        }
                    }
                } else {
                    // Scarlet Gensokyo: curved petals + dual rotating lasers (tracked via LaserTracker!)
                    if (pf % 10 == 0) {
                        for (int k = 0; k < 24; ++k) {
                            float a = pf * 0.17f + seed + k * (2 * kPi / 24.f);
                            Bullet bul{e.p, {std::cos(a) * 2.4f, std::sin(a) * 2.4f}, 3.4f, 0, 2, 0x0020u};
                            bul.speed = bul.curSpeed = 2.4f; bul.angle = a;
                            bul.angVel = (pf % 20 == 0 ? 0.015f : -0.015f); bul.speedAcc = 0.018f; bul.exDuration = 42;
                            pushB(bul, 3, 1);
                        }
                    }
                    if (pf % 84 == 6) {
                        for (int sgn : {-1, 1}) {
                            Laser l{};
                            l.origin = e.p; l.angle = 1.5707963f - sgn * 0.52f;
                            l.start = 20; l.end = l.maxLength = 520;
                            l.width = 24; l.phase = 0; l.startTime = 22; l.duration = 50;
                            pushL(l, sgn * 0.016f);
                        }
                    }
                }
            } else {
                // Stage 7: Patchouli cards 0..2, Flandre 3..12, finale 13..15.
                switch (spec.cardIndex) {
                case 0: // Silent Selene
                case 2: // Philosopher's Stone
                    if (pf % 12 == 0) {
                        for (int k = 0; k < 24; ++k) {
                            float a = pf * 0.11f + k * (2 * kPi / 24.f);
                            Bullet bul{e.p, {std::cos(a) * 2.7f, std::sin(a) * 2.7f}, 3.5f, 0, 2, uint16_t(spec.cardIndex == 2 ? 0x0020u : 0u)};
                            bul.speed = bul.curSpeed = 2.7f; bul.angle = a;
                            bul.angVel = 0.012f; bul.speedAcc = 0.01f; bul.exDuration = 40;
                            pushB(bul, spec.cardIndex == 2 ? 3 : 0, 1);
                        }
                    }
                    break;
                case 1: // Royal Flare
                    if (pf % 14 == 0) {
                        for (int k = 0; k < 30; ++k) {
                            float a = pf * 0.06f + k * (2 * kPi / 30.f);
                            pushB({e.p, {std::cos(a) * 3.1f, std::sin(a) * 3.1f}, 3.2f, 0, 2, 0}, 0, 1);
                        }
                    }
                    if (pf % 70 == 12) {
                        for (int sgn : {-1, 1}) {
                            Laser l{};
                            l.origin = e.p; l.angle = 1.5707963f + sgn * 0.5f;
                            l.start = 16; l.end = l.maxLength = 520;
                            l.width = 40; l.phase = 0; l.startTime = 24; l.duration = 40;
                            pushL(l, -sgn * 0.012f);
                        }
                    }
                    break;
                case 3: // Cranberry Trap
                    if (pf % 18 == 0) {
                        for (int k = 0; k < 24; ++k) {
                            float a = pf * 0.09f + k * (2 * kPi / 24.f);
                            Bullet bul{e.p, {std::cos(a) * 2.3f, std::sin(a) * 2.3f}, 3.5f, 0, 2, 0x0400u};
                            bul.speed = bul.curSpeed = 2.3f; bul.angle = a; bul.exLimit = 1;
                            pushB(bul, 2, 1);
                        }
                    }
                    break;
                case 4: { // Laevateinn (real laev18-snapshot.txt geometry + child trail rays + rows)
                    int cyc = pf % 650;
                    if (cyc == 10) {
                        std::erase_if(simLasers, [](const auto& sl) { return sl.l.slot == 0; });
                        Laser l{};
                        l.slot = 0; l.origin = e.p; l.angle = -2.2f; l.start = 32; l.end = l.maxLength = 400;
                        l.maxLength = 368; l.width = 24; l.phase = 0; l.startTime = 60; l.duration = 490;
                        simLasers.push_back({l, 0.f, {}});
                    }
                    for (auto& sl : simLasers) if (sl.l.slot == 0) {
                        sl.l.origin = e.p;
                        if (cyc < 45) { sl.trueTurn = 0; sl.l.phase = 0; sl.l.timer = cyc - 10; }
                        else if (cyc < 141) { sl.trueTurn = 0.03927f; sl.l.phase = (cyc >= 65) ? 1 : 0; }
                        else if (cyc < 410) { sl.trueTurn = 0; sl.l.angle = 1.5707963f; sl.l.phase = 1; }
                        else if (cyc < 510) { sl.trueTurn = -0.03927f; sl.l.phase = (seed % 2 == 0) ? 1 : 0; }
                        else sl.l.phase = 2;
                        if (sl.l.phase != 2 && cyc >= 45 && cyc < 510) {
                            Laser ch{};
                            ch.slot = (nextSlot++ % 30) + 1;
                            ch.origin = e.p; ch.angle = sl.l.angle; ch.width = 12;
                            ch.start = 32; ch.end = 420; ch.maxLength = 388;
                            ch.phase = 0; ch.startTime = 1; ch.timer = 0; ch.duration = 6;
                            simLasers.push_back({ch, 0.f, {}});
                        }
                        break;
                    }
                    if (cyc % 48 == 0) {
                        float dir = ((cyc / 48) % 2 == 0) ? -1.f : 1.f;
                        float x0 = dir < 0 ? 378.f : 6.f;
                        for (float y : {40.f, 72.f, 120.f, 168.f, 216.f, 264.f, 312.f, 360.f, 408.f})
                            pushB({{x0, y}, {dir * 0.3f, 0}, 2.f, 1, 1, 0}, 3, 1);
                    }
                    break;
                }
                case 5: // Four of a Kind
                    if (pf % 14 == 0) {
                        for (float ox : {96.f, 160.f, 224.f, 288.f}) {
                            float aim = std::atan2(s.player.y - 108.f, s.player.x - ox);
                            for (int k = -2; k <= 2; ++k) {
                                float a = aim + k * 0.22f;
                                pushB({{ox, 108.f}, {std::cos(a) * 2.9f, std::sin(a) * 2.9f}, 3.0f, 0, 2, 0}, 0, 1);
                            }
                        }
                    }
                    break;
                case 6: // Kagome Kagome (crossing dense lattice)
                    if (pf % 16 == 0) {
                        for (int side : {-1, 1}) for (int k = 0; k < 14; ++k) {
                            float a = side * 0.3f + k * (2 * kPi / 14.f) + pf * 0.04f;
                            Bullet bul{e.p, {std::cos(a) * 2.6f, std::sin(a) * 2.6f}, 3.2f, 0, 2, 0x0800u};
                            bul.speed=bul.curSpeed=2.6f; bul.angle=a; bul.exLimit=1;
                            pushB(bul, 5, 1);
                        }
                    }
                    break;
                case 7: { // Maze of Love (measured 4-bullet fan spiral with 0.2716/0.6643 gaps + reversals)
                    static thread_local float mazeAngle = 0.f;
                    static thread_local int inTurn = 0, turnIdx = 0;
                    if (pf == 0) { mazeAngle = 1.5707963f - 18 * 0.2716f - 0.33215f + seed * 0.1f; inTurn = 0; turnIdx = 0; }
                    int wavePos = pf % 660;
                    if (pf % 2 == 0 && wavePos < 600) {
                        float sgn = ((pf / 660) % 2 == 1) ? -1.f : 1.f;
                        for (int fan = 0; fan < 4; ++fan) {
                            float a = mazeAngle + (fan - 1.5f) * 0.06545f;
                            pushB({e.p, {std::cos(a) * 1.4625f, std::sin(a) * 1.4625f}, 2.f, 0, 1, 0}, 0, 1);
                        }
                        if (++inTurn == (turnIdx % 2 ? 20 : 19)) { mazeAngle += sgn * 0.6643f; inTurn = 0; ++turnIdx; }
                        else mazeAngle += sgn * 0.2716f;
                    }
                    break;
                }
                case 8: // Starbow Break
                    if (pf % 10 == 0) {
                        float base = pf * 0.07f;
                        for (int k = 0; k < 22; ++k) {
                            float a = base + k * (2 * kPi / 22.f);
                            pushB({e.p, {std::cos(a) * (2.4f + 0.5f * (k & 1)), std::sin(a) * (2.4f + 0.5f * (k & 1))}, 3.5f, 0, 2, 0}, 0, 1);
                        }
                    }
                    break;
                case 9: // Catadioptric (HEAVY 0x0400 4-wall bounces!)
                    if (pf % 18 == 0) {
                        for (int k = 0; k < 24; ++k) {
                            float a = pf * 0.13f + seed + k * (2 * kPi / 24.f);
                            Bullet bul{e.p, {std::cos(a) * 3.5f, std::sin(a) * 3.5f}, 3.6f, 0, 2, 0x0400u};
                            bul.speed = bul.curSpeed = 3.5f; bul.angle = a; bul.exLimit = 2;
                            pushB(bul, 2, 1);
                        }
                    }
                    if (pf % 30 == 12) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        Bullet bul{e.p, {std::cos(aim) * 4.2f, std::sin(aim) * 4.2f}, 7.0f, 0, 2, 0x0400u};
                        bul.speed=bul.curSpeed=4.2f; bul.angle=aim; bul.exLimit=2;
                        pushB(bul, 2, 1);
                    }
                    break;
                case 10: // Clock That Ticks Away the Past (drifting laser fence + dense rings)
                    if (pf % 90 == 10) {
                        for (int k = 0; k < 4; ++k) {
                            Laser l{};
                            l.origin = {40.f + k * 70.f, 0.f}; l.angle = 1.5707963f;
                            l.start = 0; l.end = l.maxLength = 448;
                            l.width = 20; l.phase = 0; l.startTime = 24; l.duration = 56;
                            pushL(l, 0.f, {1.4f, 0.f});
                        }
                    }
                    if (pf % 18 == 0) {
                        for (int k = 0; k < 20; ++k) {
                            float a = pf * 0.08f + k * (2 * kPi / 20.f);
                            pushB({e.p, {std::cos(a) * 2.6f, std::sin(a) * 2.6f}, 3.2f, 0, 2, 0}, 0, 1);
                        }
                    }
                    break;
                case 11: // And Then Will There Be None (fast aimed bursts + orbiting rings)
                    if (pf % 14 == 0) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int k = -5; k <= 5; ++k) {
                            float a = aim + k * 0.14f;
                            pushB({e.p, {std::cos(a) * 3.8f, std::sin(a) * 3.8f}, 3.2f, 0, 2, 0}, 0, 1);
                        }
                    }
                    if (pf % 22 == 11) {
                        for (int k = 0; k < 24; ++k) {
                            float a = pf * 0.1f + k * (2 * kPi / 24.f);
                            pushB({e.p, {std::cos(a) * 2.5f, std::sin(a) * 2.5f}, 3.2f, 0, 2, 0}, 0, 1);
                        }
                    }
                    break;
                case 12: // QED Ripples of 495 Years (fast dense spiral + accelerating bursts)
                    if (pf % 8 == 0) {
                        float base = pf * 0.21f;
                        for (int k = 0; k < 16; ++k) {
                            float a = base + k * (2 * kPi / 16.f);
                            Bullet bul{e.p, {std::cos(a) * 2.0f, std::sin(a) * 2.0f}, 3.2f, 0, 2, 0x0010u};
                            bul.accel = {std::cos(a) * 0.03f, std::sin(a) * 0.03f}; bul.exDuration = 45;
                            pushB(bul, 3, 1);
                        }
                    }
                    break;
                // Synthetic probes for the optional finale: aimed curved
                // streams, stationary trails and low rising projectiles.
                // They exercise route changes, not exact in-game timings.
                case 13:
                    if(pf%10==0) {
                        float aim=std::atan2(s.player.y-e.p.y,s.player.x-e.p.x);
                        for(int k=-5;k<=5;++k) {
                            float a=aim+k*.12f;
                            Bullet b{e.p,{std::cos(a)*3,std::sin(a)*3},2.75f,0,1,0x0020u};
                            b.speed=b.curSpeed=3; b.angle=a;
                            b.angVel=(pf/60)%2 ? .012f:-.012f; b.exDuration=32;
                            pushB(b,3);
                        }
                    }
                    break;
                case 14:
                    if(pf%60==0) {
                        float aim=std::atan2(s.player.y-e.p.y,s.player.x-e.p.x);
                        for(int k=-4;k<=4;++k) {
                            float a=aim+k*.32f;
                            pushB({e.p,{std::cos(a)*3,std::sin(a)*3},7.f,0,1,0},0);
                        }
                    }
                    if(pf%7==0) {
                        size_t n=simBullets.size();
                        for(size_t i=0;i<n;++i) if(simBullets[i].b.radius==7.f)
                            pushB({simBullets[i].b.p,{},2.5f,0,1,0},4);
                    }
                    for(auto& sb:simBullets) if(sb.tag==4 && sb.b.age==30) {
                        float a=randRange(0,2*kPi);
                        sb.b.v={std::cos(a)*2.3f,std::sin(a)*2.3f};
                    }
                    break;
                case 15:
                    if(pf%16==0) {
                        float aim=std::atan2(s.player.y-e.p.y,s.player.x-e.p.x);
                        for(int k=-6;k<=6;++k) {
                            float a=aim+k*.14f;
                            pushB({e.p,{std::cos(a)*3,std::sin(a)*3},3.f,0,1,0},0);
                        }
                    }
                    if(pf%80==50) for(int k=0;k<12;++k)
                        pushB({{16.f+32*k,448},{std::sin(pf*.03f+k)*.6f,-2},2.5f,0,2,0},0,3);
                    break;
                default: // Extra Non-spell: heavy 0x0080 + 0x0020
                    if (pf % 12 == 0) {
                        for (int k = 0; k < 26; ++k) {
                            float a = pf * 0.13f + k * (2 * kPi / 26.f);
                            Bullet bul{e.p, {std::cos(a) * 3.0f, std::sin(a) * 3.0f}, 3.0f, 0, 2, 0x0020u};
                            bul.speed = bul.curSpeed = 3.0f; bul.angle = a;
                            bul.angVel = 0.015f; bul.speedAcc = 0.01f; bul.exDuration = 40;
                            pushB(bul, 3, 1);
                        }
                    }
                    if (pf % 32 == 8) {
                        float aim = std::atan2(s.player.y - e.p.y, s.player.x - e.p.x);
                        for (int k = -4; k <= 4; ++k) {
                            float a = aim + k * 0.19f;
                            Bullet bul{e.p, {std::cos(a) * 3.5f, std::sin(a) * 3.5f}, 2.8f, 0, 1, 0x0080u};
                            bul.speed = bul.curSpeed = 3.5f; bul.angle = a;
                            bul.exInterval = 26; bul.exLimit = 1;
                            pushB(bul, 1, 1);
                        }
                    }
                    break;
                }
            }
        }

        // The script clock keeps advancing during Private Square. The live
        // reader marks time-stop frames inactive and releases input. Never
        // move the player through a frozen field while predicting moving knives.
        if(timeStopFreeze>0) {
            --timeStopFreeze;
            pilot.suspend(false);
            lastDir={}; lastFocus=false;
            stats.frames=f+1;
            continue;
        }
        // Sync snapshots for bot (with LaserTracker lag just like live game!)
        s.bullets.clear(); s.bullets.reserve(simBullets.size());
        for (const auto& sb : simBullets) s.bullets.push_back(sb.b);
        s.lasers.clear(); s.lasers.reserve(simLasers.size());
        for (const auto& sl : simLasers) s.lasers.push_back(sl.l);
        tracker.update(s.lasers, s.simulationFrame);
        stats.peakBullets = std::max(stats.peakBullets, int(s.bullets.size()));

        const bool skipPoll = f > 0 && ((f + seed) % 19 == 0);
        if (!skipPoll) {
            auto t0 = std::chrono::steady_clock::now();
            auto obs = obstacles(s.bullets, s.enemies);
            auto dec = pilot.decide(s, obs, f / 60., scoreMode, humanizer, false, false, rage, oneCC);
            timings.push_back(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count());
            lastDir = dec.direction;
            lastFocus = dec.focus;
            lastSafe = dec.safeFrames;
        }
        Vec before = s.player;
        Vec move = velocity(lastDir, lastFocus ? s.slow : s.fast);
        s.player = {std::clamp(before.x + move.x, 8.f, 376.f), std::clamp(before.y + move.y, 16.f, 432.f)};

        if (freezeLaunchAt == f) {
            for (auto& sb : simBullets) {
                float a = randRange(0.f, 2 * kPi);
                float spd = randRange(1.8f, 3.2f);
                sb.b.v = {std::cos(a) * spd, std::sin(a) * spd};
            }
            freezeLaunchAt = -1;
        }

        if (f == 0 && spec.stage == 7 && spec.cardIndex == 4) e.p = {192.f, 60.f};
        // Laser check & step
        bool laserHit = false;
        for (const auto& sl : simLasers) if (gameLaserHit(before, s.player, s.radius, sl.l)) laserHit = true;
        for (auto& sl : simLasers) {
            sl.l.angle += sl.trueTurn;
            sl.l.origin.x += sl.trueDrift.x;
            sl.l.origin.y += sl.trueDrift.y;
            ++sl.l.timer;
            if (!(spec.stage == 7 && spec.cardIndex == 4 && sl.l.slot == 0)) {
                if (sl.l.phase == 0 && sl.l.timer >= sl.l.startTime) { sl.l.phase = 1; sl.l.timer = 0; }
                else if (sl.l.phase == 1 && sl.l.timer > sl.l.duration) sl.l.phase = 2;
            }
        }
        std::erase_if(simLasers, [](const auto& sl) { return sl.l.phase == 2; });

        // Bullet check & step (exact game physics!)
        bool bulletHit = false;
        uint8_t hitTag = 0;
        bool wasSpawning = false;
        size_t w = 0;
        for (size_t i = 0; i < simBullets.size(); ++i) {
            SimBullet sb = simBullets[i];
            Bullet prev = sb.b;
            Bullet next = gameStepBullet(prev, s.player, sb.wakeAge);
            if (spec.stage == 7 && spec.cardIndex == 4 && prev.age > 0 && std::abs(prev.radius - 2.f) < .01f && std::abs(prev.v.y) < .001f) {
                float spd = std::min(2.22f, .3f + .02f * prev.age);
                next.v = {std::copysign(spd, prev.v.x), 0};
                next.p = {prev.p.x + next.v.x, prev.p.y};
                next.age = prev.age + 1;
            }
            if (prev.state == 1 && pointSegmentDistance({}, subtract(prev.p, before), subtract(next.p, s.player)) <= s.radius + prev.radius) {
                bulletHit = true; hitTag = sb.tag; wasSpawning = (prev.age <= 2);
            }
            if (next.p.x >= -48 && next.p.x <= 432 && next.p.y >= -64 && next.p.y <= 480) {
                sb.b = next;
                simBullets[w++] = sb;
            }
        }
        simBullets.resize(w);

        bool bodyHit = e.collidable &&
            std::abs(e.p.x - s.player.x) <= e.size.x / 3.f + s.radius &&
            std::abs(e.p.y - s.player.y) <= e.size.y / 3.f + s.radius;

        if (f >= invulnUntil && (bulletHit || laserHit || bodyHit)) {
            ++stats.hits;
            const char* cause = bodyHit ? "body" : laserHit ? "laser" :
                hitTag == 2 ? "bounce4" : hitTag == 1 ? "reaim" : hitTag == 3 ? "curve" :
                hitTag == 4 ? "freeze" : hitTag == 5 ? "bounce3" : wasSpawning ? "spawn" : "bullet";
            if (stats.first.frame < 0) stats.first = {f, phase, lastSafe, int(simBullets.size()), cause, s.player};
            if (bulletHit) {
                ++stats.bulletHits;
                if (hitTag == 2) ++stats.bounce4Hits;
                else if (hitTag == 1) ++stats.reaimHits;
                else if (hitTag == 3) ++stats.curveHits;
                else if (hitTag == 4) ++stats.freezeHits;
                if (wasSpawning) ++stats.spawnWakeHits;
            }
            if (laserHit) ++stats.laserHits;
            if (bodyHit) ++stats.bodyHits;
            invulnUntil = f + 90;
        }

        // Proxy for relative lane uptime, not calibrated in-game DPS. Lock
        // spread on launch; a later Shift press cannot change a shot in flight.
        stats.focusedFrames+=lastFocus;
        if (f % 2 == 0 && (!s.dialogue || pilot.entry.canFire(s, f / 60., oneCC))) {
            Shot shot{s.player,18.f,lastFocus ? 14.f : 28.f,0.f,lastFocus ? 6 : 4};
            if(profile && profile->fast==4 && !profile->typeB) {
                shot.homing=3; shot.speed=10;
            } else if(profile && profile->typeB) {
                shot.speed=profile->fast==4 ? 22.f : 480.f;
                shot.halfWidth=10; ++shot.damage;
            }
            shots.push_back(shot);
        }
        for (auto& ps : shots) {
            float py = ps.p.y;
            ps.p.y -= ps.speed;
            ps.p.x+=std::clamp(e.p.x-ps.p.x,-ps.homing,ps.homing);
            if (e.damageable && e.p.y + e.size.y * 0.5f >= ps.p.y && e.p.y - e.size.y * 0.5f <= py &&
                std::abs(e.p.x - ps.p.x) <= e.size.x * 0.5f + ps.halfWidth) {
                stats.damage+=ps.damage;
                if(stats.firstKill<0 && stats.damage>=spec.hp) stats.firstKill=f+1;
                e.life = std::max(profile ? 1:0,spec.hp-stats.damage);
                ps.p.y = -50;
            }
        }
        std::erase_if(shots, [](const auto& ps) { return ps.p.y < -16; });
        stats.frames = f + 1;
        if (!(spec.stage == 7 && spec.cardIndex >= 0) && e.life <= 0) { stats.killed = true; break; }
    }
    return stats;
}

// --matrix workers [all|pairs|rest|focus|finale|st5|extra] [seed]. Every mode uses identical
// threats for a given stage/difficulty/loadout, until player movement diverges.
static int runMatrix(const std::vector<BossSpec>& specs,int argc,char** argv) {
    const int workers=std::clamp(argc>2 ? std::atoi(argv[2]):1,1,16);
    const std::string group=argc>3 ? argv[3]:"all";
    const int seed=argc>4 ? std::atoi(argv[4]):1;
    if(seed<=0 || seed>100000 || (group!="all" && group!="pairs" && group!="rest" && group!="focus" && group!="finale" && group!="st5" && group!="extra")) return 2;
    struct Job { BossSpec spec; matrix::Pilot pilot; matrix::Mode mode; int difficulty,trial; };
    std::vector<Job> jobs;
    for(bool pairs:{true,false}) for(int level:{3,4,2,1,0}) for(auto sp:specs) {
        if((sp.stage==7)!=(level==4) || (sp.stage==6 && level==0)) continue;
        if(pairs!=(sp.stage==4 || sp.stage==6 || (sp.stage==7 && sp.cardIndex==1))) continue;
        if((group=="rest" && pairs) || (group=="pairs" && !pairs)) continue;
        if(group=="focus" && (!pairs || level<3)) continue;
        if(group=="finale" && (sp.stage!=7 || sp.cardIndex<13 || sp.cardIndex>=int(extraProfiles.size()))) continue;
        if(group=="st5" && sp.stage!=5) continue;
        if(group=="extra" && sp.stage!=7) continue;
        for(int m:{7,4,5,6,0,1,2,3}) for(size_t p=0;p<matrix::pilots.size();++p) {
            if(group=="focus" && m!=4 && m!=7) continue;
            jobs.push_back({sp,matrix::pilots[p],matrix::modes[m],level,seed+int(p)});
        }
    }
    std::atomic_size_t next{0};
    std::mutex output;
    std::cout<<"stage,scenario,level,player,mode,seed,frames,hits,laser,bullet,body,first,phase,cause,safe,x,y,damage,threshold,focus,p99_us"<<std::endl;
    auto work=[&]() {
        std::vector<double> timings;
        for(size_t j=next++;j<jobs.size();j=next++) {
            const auto& [sp,player,mode,difficulty,trial]=jobs[j];
            timings.clear();
            const auto r=runFight(sp,trial,mode.score,mode.rage,mode.oneCC,timings,&player,difficulty,mode.human);
            std::sort(timings.begin(),timings.end());
            const auto& h=r.first;
            std::lock_guard lock(output);
            std::cout<<sp.stage<<','<<sp.name<<','<<difficulty<<','<<player.name<<','<<mode.name<<','<<trial
                     <<','<<r.frames<<','<<r.hits<<','<<r.laserHits<<','<<r.bulletHits<<','<<r.bodyHits
                     <<','<<h.frame<<','<<h.phase<<','<<h.cause<<','<<h.safe<<','<<h.player.x<<','<<h.player.y
                     <<','<<r.damage<<','<<r.firstKill<<','<<r.focusedFrames<<','<<int(timings[timings.size()*99/100])<<std::endl;
        }
    };
    std::vector<std::thread> pool;
    for(int i=1;i<workers;++i) pool.emplace_back(work);
    work();
    for(auto& thread:pool) thread.join();
    return std::cout.good() ? 0:1;
}

int main(int argc, char** argv) {
    int trials = argc > 1 ? std::atoi(argv[1]) : 12;
    bool rage = argc > 2 ? std::atoi(argv[2]) != 0 : true;
    bool oneCC = argc > 3 ? std::atoi(argv[3]) != 0 : true;
    bool scoreMode = argc > 4 ? std::atoi(argv[4]) != 0 : true;
    int stageFilter = argc > 5 ? std::atoi(argv[5]) : 0; // 0 = all

    std::vector<BossSpec> specs{
        {"St1 Rumia",     1, -1, 1200, ""},
        {"St2 Cirno",     2, -1, 1400, ""},
        {"St3 Meiling",   3, -1, 1600, ""},
        {"St4 Patchouli", 4, -1, 1900, ""},
        {"St5 Sakuya",    5, -1, 2000, ""},
        {"St6 Remilia",   6, -1, 2200, ""},
        {"Ex NonSpell",   7, int(extraProfiles.size()), 2400, ""},
    };
    for (int i = 0; i < int(extraProfiles.size()); ++i) {
        specs.push_back({extraProfiles[i].name.data(), 7, i, 2400, extraProfiles[i].key.data()});
    }

    if(argc>1 && std::string_view(argv[1])=="--matrix") return runMatrix(specs,argc,argv);
    std::vector<double> timings;
    int grandClean = 0, grandRuns = 0, grandHits = 0;
    std::cout << "Mode: " << (scoreMode ? (rage ? "RAGE" : "SCORE") : "PLAIN") << (oneCC ? "+1CC" : "")
              << " trials=" << trials << '\n';
    for (const auto& sp : specs) {
        if (stageFilter && sp.stage != stageFilter) continue;
        int clean = 0, kills = 0, hits = 0, bH = 0, lH = 0, bodyH = 0, b4 = 0, ra = 0, sw = 0, cv = 0, fz = 0, peak = 0;
        std::vector<std::string> details;
        for (int seed = 1; seed <= trials; ++seed) {
            auto r = runFight(sp, seed, scoreMode, rage, oneCC, timings);
            clean += (r.hits == 0);
            kills += r.killed;
            hits += r.hits; bH += r.bulletHits; lH += r.laserHits; bodyH += r.bodyHits;
            b4 += r.bounce4Hits; ra += r.reaimHits; sw += r.spawnWakeHits; cv += r.curveHits; fz += r.freezeHits;
            peak = std::max(peak, r.peakBullets);
            if (r.hits > 0 && details.size() < 4) {
                details.push_back("s" + std::to_string(seed) + ":p" + std::to_string(r.first.phase) +
                    "@f" + std::to_string(r.first.frame) + "(" + r.first.cause +
                    ",safe=" + std::to_string(r.first.safe) +
                    ",xy=" + std::to_string(int(r.first.player.x)) + "," + std::to_string(int(r.first.player.y)) + ")");
            }
        }
        grandClean += clean; grandRuns += trials; grandHits += hits;
        std::cout << std::left << std::setw(28) << sp.name
                  << " clean=" << clean << '/' << trials
                  << " hits=" << hits << " (b=" << bH << " l=" << lH << " body=" << bodyH
                  << " b4=" << b4 << " reaim=" << ra << " wake=" << sw << " crv=" << cv << " frz=" << fz << ")"
                  << " peak=" << peak;
        if (sp.stage <= 6) std::cout << " kill=" << kills << '/' << trials;
        std::cout << '\n';
        for (const auto& d : details) std::cout << "    " << d << '\n';
        std::cout << std::flush;
    }
    std::cout << "TOTAL clean=" << grandClean << '/' << grandRuns << " hits=" << grandHits;
    if (!timings.empty()) {
        std::sort(timings.begin(), timings.end());
        std::cout << " p50=" << timings[timings.size() / 2] << "us"
                  << " p95=" << timings[timings.size() * 95 / 100] << "us"
                  << " p99=" << timings[timings.size() * 99 / 100] << "us";
    }
    std::cout << '\n';
    return 0;
}
