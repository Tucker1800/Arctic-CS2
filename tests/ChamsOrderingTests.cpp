#include "src/visuals/chams/ChamsOrdering.hpp"
#include <cassert>
#include <iostream>

int main() {
    using namespace chams;
    assert(!ShouldProcessSort(false,true,true,true,65536));
    assert(!ShouldProcessSort(true,false,true,true,65536));
    assert(!ShouldProcessSort(true,true,false,true,65536));
    assert(!ShouldProcessSort(true,true,true,false,65536));
    assert(!ShouldProcessSort(true,true,true,true,65537));
    assert(!ShouldProcessSort(true,true,true,true,1));
    assert(ShouldProcessSort(true,true,true,true,4));
    PassMaterials materials;
    assert(!materials.HasHidden());
    materials.hidden[0]=11;materials.visible[0]=22;
    assert(materials.HasHidden());
    std::vector<Primitive> entries(4);
    entries[0].scene=99;entries[0].material=22;entries[0].colour=100;
    entries[1].scene=1;entries[1].material=10;entries[1].colour=101;
    entries[2].scene=99;entries[2].material=11;entries[2].colour=102;
    entries[3].scene=99;entries[3].material=10;entries[3].colour=103;
    assert(OrderPasses(entries,materials));
    assert(entries[0].colour==101 && entries[1].colour==102);
    assert(entries[2].colour==100 && entries[3].colour==103);
    assert(!OrderPasses(entries,materials));
    std::cout<<"Disabled/stale sorting bypass and stable pass ordering checks passed\n";
}
