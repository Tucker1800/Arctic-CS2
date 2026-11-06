#include "src/memory/PatternCache.hpp"
#include <cassert>
#include <iostream>

int main() {
    pattern_cache::Cache cache;
    unsigned scans=0,misses=0;
    const auto scan=[&] {++scans;return uintptr_t(0x12340);};
    for(int frame=0;frame<10000;++frame)
        assert(cache.Resolve(0x10000,1,0x20000,"48 89 ?",scan)==0x12340);
    assert(scans==1);
    for(int frame=0;frame<10000;++frame)
        assert(cache.Resolve(0x10000,1,0x20000,"missing",[&] {++misses;return uintptr_t(0);})==0);
    assert(misses==1);
    // A new game binary must scan again, even at the same module base.
    assert(cache.Resolve(0x10000,2,0x20000,"48 89 ?",scan)==0x12340 && scans==2);
    // Scanning another key must not block on the outer cache's mutex.
    const auto nested=cache.Resolve(0x10000,2,0x20000,"outer",[&] {
        return cache.Resolve(0x10000,2,0x20000,"inner",[] {return uintptr_t(0x45670);});
    });
    assert(nested==0x45670);
    std::cout<<"20,000 frame lookups performed only two scans; invalidation and nested lookups passed\n";
}
