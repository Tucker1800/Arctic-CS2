#pragma once
#include <atomic>
namespace runtime_diagnostics {
inline std::atomic<bool> bypass{false};
inline bool Bypassed(){return bypass.load(std::memory_order_relaxed);}
}
