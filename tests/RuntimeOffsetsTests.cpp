#include "src/memory/RuntimeOffsets.hpp"
#include "src/memory/RuntimeOffsetCore.hpp"
#include "resolver.h"
#include "src/aim/TriggerCore.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

int main() {
    using namespace runtime_offsets;
    // Updating rendering support must not enable the older movement address.
    static_assert(build_compatibility::SupportsRuntimeLayout(14196));
    static_assert(!build_compatibility::SupportsMovementLayout(14196));
    static_assert(build_compatibility::SupportsMovementLayout(14195));
    static_assert(build_compatibility::UsesGatherMovement(14197));
    static_assert(build_compatibility::UsesGatherMovement(14198));
    static_assert(build_compatibility::SupportsMovementLayout(14198));
    static_assert(build_compatibility::FrameStageOffset(14197) == 0xb628b0);
    static_assert(build_compatibility::FrameStageOffset(14198) == 0xb63350);
    static_assert(!build_compatibility::SupportsMovementLayout(14199));
    static_assert(build_compatibility::FrameStageOffset(14199) == 0);
    // Head-sized geometry at long range must retain sub-unit miss distances.
    assert(trigger_core::RayHitsSphere({0,0,0},{1,0,0},{8192,3.9f,0},4));
    assert(!trigger_core::RayHitsSphere({0,0,0},{1,0,0},{8192,4.1f,0},4));
    assert(trigger_core::RayHitsSphere({0,0,0},{7,0,0},{8192,3.9f,0},4));
    assert(!trigger_core::RayHitsSphere({0,0,0},{1,0,0},{-10,0,0},4));
    assert(!trigger_core::RayHitsSphere({0,0,0},{0,0,0},{10,0,0},4));
    assert(!trigger_core::RayHitsSphere({0,0,0},{1,0,0},
        {std::numeric_limits<float>::quiet_NaN(),0,0},4));
    const auto atHead=[](float x,float y) {
        return trigger_core::RayHitsSphere({0,0,0},{1,x,y},{8192,0,0},4);
    };
    assert(trigger_core::EstimatedChance(0.f,atHead)==100.f);
    assert(trigger_core::EstimatedChance(.0001f,atHead)==100.f);
    assert(trigger_core::EstimatedChance(.01f,atHead)<50.f);
    assert(trigger_core::EstimatedChance(-1.f,atHead)==0.f);
    // Reaction time survives rejected samples of the same eligible enemy,
    // but switching or losing that enemy must require a fresh delay.
    aim_core::Gate reaction;
    assert(!reaction.Ready(42,1000,100));
    assert(!reaction.Ready(42,1050,100));
    assert(reaction.Ready(42,1100,100));
    assert(!reaction.Ready(43,1100,100));
    reaction.ClearTarget();
    assert(!reaction.Ready(43,1150,100));
    Snapshot snapshot;
    assert(snapshot.OptionalField("missing") == 0);
    snapshot.fields["known"] = 0x123;
    assert(snapshot.OptionalField("known") == 0x123);
    std::atomic_store(&published, std::make_shared<const Snapshot>(snapshot));
    const auto held = Current();
    snapshot.fields["known"] = 0x456;
    std::atomic_store(&published, std::make_shared<const Snapshot>(snapshot));
    assert(held->Field("known") == 0x123);
    assert(Current()->Field("known") == 0x456);
    std::atomic_store(&published, std::shared_ptr<const Snapshot>{});
    assert(!Current());

    const std::vector<core::Section> code{{0x1000, {0x48, 0x8b, 0x05, 0x11}}};
    assert(core::Unique(code, "48 8B ? 11"));
    assert(!core::Unique(code, "48 8B ? 12"));
    auto duplicate = code;
    duplicate.push_back({0x2000, code[0].bytes});
    assert(!core::Unique(duplicate, "48 8B ? 11"));
    assert(!core::Parse("? ??"));
    assert(!core::Parse("GG"));

    resolver::Reset();
    resolver::Bind("retry", 0, true);
    assert(!resolver::Ok("retry"));
    resolver::Bind("retry", 1, true);
    assert(resolver::Ok("retry"));
    resolver::Reset();
    assert(!resolver::Ok("retry"));
    assert(!resolver::Bind(nullptr, 1, true));
    for (int i=0; i<100; ++i)
        resolver::Bind(("missing-field-" + std::to_string(i)).c_str(), 0, true);
    resolver::Report(nullptr, 14195);
    wchar_t temp[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH, temp));
    const auto path = std::filesystem::path(temp) / "Arctic-offsets.txt";
    std::ifstream input(path);
    const std::string report((std::istreambuf_iterator<char>(input)), {});
    assert(report.size() > 512);
    assert(report.find("build=14195") != std::string::npos);
    assert(report.find("missing-field-99") != std::string::npos);
    const auto size = std::filesystem::file_size(path);
    resolver::Report(nullptr, 14195);
    assert(std::filesystem::file_size(path) == size);
    std::cout << "Runtime offset regression checks passed\n";
}
