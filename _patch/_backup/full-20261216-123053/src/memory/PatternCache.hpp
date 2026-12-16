#pragma once
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <tuple>

namespace pattern_cache {
class Cache {
    using Key=std::tuple<uintptr_t,std::uint32_t,std::uint32_t,std::string>;
    std::map<Key,uintptr_t> entries;
    std::mutex mutex;
public:
    template<class Scan>
    uintptr_t Resolve(uintptr_t base,std::uint32_t timestamp,std::uint32_t size,const char* pattern,Scan scan) {
        const Key key{base,timestamp,size,pattern};
        {
            std::lock_guard<std::mutex> lock(mutex);
            const auto it=entries.find(key);
            if(it!=entries.end())return it->second; // Null results are cached too.
        }
        // Never hold the cache lock across a scan: another thread may be rendering.
        const auto value=scan();
        std::lock_guard<std::mutex> lock(mutex);
        return entries.emplace(key,value).first->second;
    }
};
}
