#pragma once
#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <utility>
#include "src/runtime/DiagnosticMode.hpp"
#include "src/game-state/GsiServer.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/skins/SkinRuntime.hpp"

namespace runtime_perf {

enum Stage {Menu,Misc,Esp,Trigger,Aim,Chams,SkinSync,Draw,Radar,SkinApply,InventoryTick,
    PresentLock,GamePresent,PresentHook,FrameInterval,WindowMessages,WorkerSetup,
    MaterialBuild,ModelSet,MeshSet,SubclassUpdate,ChamsSort,OffsetRefresh,Count};
struct Counter {std::atomic<unsigned long long> samples{0},total{0},maximum{0};};
inline std::array<Counter,Count> counters;
inline std::atomic<unsigned long long> foregroundFrames{0},backgroundFrames{0};
inline std::atomic<unsigned> presentSync{0},presentFlags{0};
inline void Record(Stage stage,unsigned long long ns) {
    auto& c=counters[stage];c.total.fetch_add(ns,std::memory_order_relaxed);c.samples.fetch_add(1,std::memory_order_relaxed);
    auto old=c.maximum.load(std::memory_order_relaxed);
    while(old<ns && !c.maximum.compare_exchange_weak(old,ns,std::memory_order_relaxed)){}
}
class Scope {
    Stage stage;
    std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
public:
    explicit Scope(Stage value):stage(value){}
    ~Scope() {
        const auto ns=static_cast<unsigned long long>(std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now()-start).count());
        Record(stage,ns);
    }
};
template<class Work> decltype(auto) Measure(Stage stage,Work&& work) {
    Scope timer(stage);return std::forward<Work>(work)();
}
// Called only by the DLL worker, at five-second intervals. No render-thread I/O.
inline void Report(const std::filesystem::path& path) {
    try {
    constexpr const char* names[]={"Menu","Misc","ESP","Trigger","Aim","Chams","Skin sync","Overlay draw",
        "Radar callback","Skin apply","Inventory tick","Present lock wait","Game Present wait",
        "Present hook total","Frame interval","Window messages","Worker setup",
        "Material rebuild calls","Model change calls","Mesh change calls","Subclass update calls","Chams scene sorting","Offset refresh"};
    std::ofstream out(path,std::ios::trunc);
    if(!out)return;
    out<<"Arctic performance: last interval, average/max milliseconds\n";
#ifdef ARCTIC_DIAGNOSTIC_NO_GSI
    out<<"Diagnostic build: GSI startup and config export disabled\n";
#endif
    out<<"Runtime mode: "<<(runtime_diagnostics::Bypassed()?"pass-through (F10)":"normal")<<"\n";
    const auto gsi=Gsi().Diagnostics();
    out<<"GSI cumulative: accepted="<<gsi.accepted<<" rejected="<<gsi.rejected<<" receive_failed="<<gsi.receiveFailed<<"\n";
    out<<"Focus: foreground="<<foregroundFrames.exchange(0)<<" background="<<backgroundFrames.exchange(0)
        << "Offsets: " << runtime_offsets::Status() << "\n"
        << skin_runtime::Status() << "\n"
        << "Skin pass: examined=" << skin_runtime::ApplyExamined() << " chosen=" << skin_runtime::ApplyChosen() << "\n"
        <<" Present sync="<<presentSync.load()<<" flags="<<presentFlags.load()<<"\n";
    for(unsigned i=0;i<Count;++i) {
        auto& c=counters[i];const auto n=c.samples.exchange(0),total=c.total.exchange(0),max=c.maximum.exchange(0);
        out<<names[i]<<": samples="<<n<<" avg="<<(n?double(total)/n/1000000.:0.)<<" max="<<double(max)/1000000.<<"\n";
    }
    } catch (...) {}
}
}
