#pragma once
#include "build_guard.hpp"

template<class Require> void buildGuardTests(Require require) {
    using namespace build_guard;
    // Steam ACF manifest parser.
    const std::string sampleAcf=
        "\"AppState\"\n{\n"
        "\t\"appid\"\t\t\"4659620\"\n"
        "\t\"name\"\t\t\"Touhou Koumakyou: New Classic\"\n"
        "\t\"installdir\"\t\t\"th06nc\"\n"
        "\t\"LastUpdated\"\t\t\"1797581349\"\n"
        "\t\"SizeOnDisk\"\t\t\"1036174820\"\n"
        "\t\"buildid\"\t\t\"27438036\"\n"
        "}\n";
    auto manifest=parseSteamManifest(sampleAcf);
    require(manifest.found && manifest.appid=="4659620" && manifest.installdir=="th06nc" &&
            manifest.buildid=="27438036" && manifest.lastUpdated=="1797581349",
            "Build guard parses Steam appmanifest ACF fields");

    // Known build lookup matches verified hashes.
    require(findKnownBuild(offsets::sha256)!=nullptr,"Build guard recognizes Legacy 1.03 hash");
    require(findKnownBuild("aaaf4bb974a4e652cd5a7a573af6c28104d5d413d7594df9115358c053f23b55")!=nullptr,
            "Build guard recognizes Steam 27438036 hash");
    require(findKnownBuild("deadbeef")==nullptr,"Build guard flags unknown executable hash");

    // Legacy fixed profile returns VerifiedExact immediately.
    auto legacy=inspectCode(ExecutableCode{},offsets::sha256,{});
    require(legacy.status==BuildStatus::VerifiedExact && legacy.legacyProfile && legacy.usable(),
            "Build guard accepts verified legacy 1.03 profile");

    // Corrupted empty executable code reports all failing required signatures instead of crashing.
    ExecutableCode empty;
    empty.rva=0x1000; empty.imageSize=0x20000; empty.writable={{0x10000,0x10000}};
    empty.bytes.assign(0x1000,0x90);
    auto broken=inspectCode(empty,"unknown_hash",manifest);
    require(broken.status==BuildStatus::Broken && !broken.usable() && !broken.relocationOk,
            "Build guard marks broken executable unusable");
    size_t failedReq=0;
    bool hasPlayerFail=false, hasEnemyFail=false;
    for(const auto& c:broken.checks) {
        if(c.required && !c.ok) {
            ++failedReq;
            if(c.name=="player object") hasPlayerFail=true;
            if(c.name=="enemy pool") hasEnemyFail=true;
        }
    }
    require(failedReq>=10 && hasPlayerFail && hasEnemyFail,
            "Build guard reports every missing required signature in one pass");

    // Persist and detect build changes cleanly in a temp directory.
    auto dir=std::filesystem::temp_directory_path()/("scarlet-bg-test-"+std::to_string(GetCurrentProcessId()));
    std::error_code ec;
    std::filesystem::remove_all(dir,ec);
    require(saveLastBuild(dir,broken),"Build guard persists last checked build");
    auto loaded=loadLastBuild(dir);
    require(loaded.present && loaded.sha256=="unknown_hash" && loaded.steamBuildId=="27438036",
            "Build guard reloads saved SHA-256 and Steam buildid");
    std::filesystem::remove_all(dir,ec);
}
