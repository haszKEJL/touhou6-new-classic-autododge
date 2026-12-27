#pragma once
#include "replay.hpp"
#include <stdexcept>

namespace replay_test_util {
inline void putLE16(std::vector<uint8_t>& b,size_t off,uint16_t v) { std::memcpy(b.data()+off,&v,2); }
inline void putLE32(std::vector<uint8_t>& b,size_t off,uint32_t v) { std::memcpy(b.data()+off,&v,4); }
inline void putLE64(std::vector<uint8_t>& b,size_t off,uint64_t v) { std::memcpy(b.data()+off,&v,8); }
inline void appendRec(std::vector<uint8_t>& b,uint32_t frame,uint32_t keys,uint32_t aux=0) {
    size_t off=b.size(); b.resize(off+12);
    putLE32(b,off,frame); putLE32(b,off+4,keys); putLE32(b,off+8,aux);
}
inline std::vector<uint8_t> makeSynthetic(uint16_t version,uint8_t mode,uint8_t shot,uint32_t diff,
                                          uint32_t score,float slow,uint8_t key16,
                                          int stageNum,int startPower,int startLives,int startBombs,
                                          const std::vector<replay::InputRecord>& recs) {
    const size_t stOff=version<0x0200u ? 120u:152u;
    std::vector<uint8_t> plain(stOff+32u,0);
    std::memcpy(plain.data(),"T6RP",4);
    putLE16(plain,4,version);
    plain[6]=mode; plain[7]=shot;
    putLE32(plain,8,diff);
    plain[15]=0x2f;
    std::memcpy(plain.data()+20,"12/27/26",8); plain[28]=0;
    std::memcpy(plain.data()+29,"PLAYER",6);
    putLE32(plain,40,score);
    std::memcpy(plain.data()+52,&slow,4);
    if(version>=0x0200u) std::memcpy(plain.data()+72,"ff22c654",8);
    putLE64(plain,(version<0x0200u ? 64u:96u)+size_t(stageNum-1)*8u,stOff);
    putLE32(plain,stOff+0,score);
    putLE32(plain,stOff+8,0x1234u);
    plain[stOff+12]=uint8_t(startPower);
    plain[stOff+13]=uint8_t(startLives);
    plain[stOff+14]=uint8_t(startBombs);
    for(const auto& rec:recs) appendRec(plain,rec.frame,rec.keys,rec.aux);
    appendRec(plain,replay::kEndSentinel,0,0);
    return replay::encodePayload(plain,key16);
}
} // namespace replay_test_util

template<class Require> void replayTests(Require require) {
    using namespace replay;
    auto rejects=[](auto fn){ try { fn(); } catch(const std::exception&) { return true; } return false; };

    // Round-trip synthetic 0x0200 Stage 5 replay with 1 death (61f), 1 timeStop (120f), 1 pause (50f),
    // 1 real bomb press, 1 dialogue 0x303 pulse, and rapid direction reversals.
    std::vector<InputRecord> recs{
        {0, kShot|kFocus|kLeft, 0},
        {1, kShot|kRight, 0},
        {2, kShot|kLeft, 0},
        {100, 0, 0},
        {161, kShot, 0},            // 61f death gap
        {200, kShot|kBomb, 0},      // real bomb press
        {220, kShot, 0},
        {300, kShot|kBomb|kSkip|kMenu, 0}, // dialogue skip 0x303
        {310, kShot, 0},
        {400, 0, 0},
        {520, kShot, 0},            // 120f Sakuya timeStop on Stage 5
        {600, 0, 0},
        {650, kShot, 0}             // 50f generic pause
    };
    auto raw=replay_test_util::makeSynthetic(0x0200u,0,2,3,220732690u,0.01f,0xa3u,5,128,8,4,recs);
    auto r=parseBytes(raw,"synth.rpy");
    require(r.checksumValid && r.checksumStored==r.checksumExpected,"Replay checksum 0x0C..0x0F matches computed sum");
    require(r.version==0x0200u && r.shot==2 && r.difficulty()==3 && r.buildTag=="ff22c654",
            "Replay parser decodes 0x0200 header, shot, difficulty and buildTag");
    require(r.date=="12/27/26" && r.playerName=="PLAYER" && r.totalScore==220732690u,
            "Replay parser decrypts date, player name and score");
    require(r.stages.size()==1 && r.stages[0].stageNumber==5,"Replay parser loads stage offset table");
    const auto& st=r.stages[0];
    require(st.startPower==128 && st.startLives==8 && st.startBombs==4,"Replay parser reads stage start resources");
    require(st.deathCount==1 && st.timeStopCount==1 && st.pauseCount==1,
            "Replay parser distinguishes 61f death, Stage 5 timeStop and generic pause");
    require(st.bombPresses==1 && st.dialoguePulses==1,
            "Replay parser separates real bomb presses from dialogue 0x303 pulses");
    require(st.quickReversals>=2,"Replay parser counts rapid horizontal direction reversals");

    // Round-trip 0x010f Spell Practice replay.
    auto spRaw=replay_test_util::makeSynthetic(0x010fu,3,0,122,68990u,1.48f,0x77u,7,128,0,0,{{0,kShot,0},{200,kShot,0}});
    auto sp=parseBytes(spRaw,"spell.rpy");
    require(sp.isSpellPractice() && sp.spellId()==122 && sp.stages[0].stageNumber==7 && sp.totalDeaths()==0,
            "Replay parser decodes 0x010f Spell Practice Laevateinn replay");

    // Compare two runs.
    auto r2=parseBytes(replay_test_util::makeSynthetic(0x0200u,0,2,3,250000000u,0.02f,0x40u,5,128,8,4,
                       {{0,kShot|kFocus,0},{650,kShot|kFocus,0}}),"better.rpy");
    auto cmp=compare(r,r2);
    require(cmp.scoreDelta==250000000LL-220732690LL && cmp.deathDelta==-1 && cmp.bombDelta==-1 && cmp.focusDeltaPct>50.f,
            "Replay comparison computes score, miss, bomb and focus deltas");

    // Malformed / truncated / bad magic / missing sentinel rejected cleanly.
    auto badCrc=raw; badCrc[0x0Cu]^=0x01u;
    require(!parseBytes(badCrc).checksumValid,"Detect corrupted T6RP checksum at 0x0C..0x0F");
    require(rejects([&]{ parseBytes({}); }),"Reject empty replay");
    auto badMagic=raw; badMagic[0]='X';
    require(rejects([&]{ parseBytes(badMagic); }),"Reject invalid replay magic");
    auto badVer=raw; replay_test_util::putLE16(badVer,4,0x0999u);
    require(rejects([&]{ parseBytes(badVer); }),"Reject unsupported replay version");
    auto trunc=raw; trunc.resize(trunc.size()-12);
    require(rejects([&]{ parseBytes(trunc); }),"Reject truncated replay missing sentinel");
}
