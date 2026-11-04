#include "../src/visuals/chams/ChamsOrdering.hpp"
#include <cassert>
#include <cstdio>
int main() {
    chams::PassMaterials mats{{11,12,13},{21,22,23}};
    auto primitive=[](uintptr_t material,uintptr_t scene,unsigned id) {
        chams::Primitive p{};p.material=p.materialCopy=material;p.scene=scene;p.colour=id;
        p.opacity=.75f;p.tail[0]=std::byte{0x5a};return p;
    };
    std::vector<chams::Primitive> entries{
        primitive(11,1,1),primitive(21,1,2),primitive(90,9,3),
        primitive(23,2,4),primitive(13,2,5),primitive(91,8,6)};
    assert(chams::OrderPasses(entries,mats));
    unsigned expected[]{3,6,2,4,1,5};
    for(int i=0;i<6;++i) {
        assert(entries[i].colour==expected[i]);assert(entries[i].opacity==.75f);
        assert(entries[i].tail[0]==std::byte{0x5a} && entries[i].material==entries[i].materialCopy);
    }
    assert(!chams::OrderPasses(entries,mats));
    entries={primitive(90,1,1),primitive(21,1,2),primitive(91,9,3)};
    assert(chams::OrderPasses(entries,mats));
    assert(entries[0].colour==3 && entries[1].colour==2 && entries[2].colour==1);
    entries={primitive(90,9,1),primitive(91,8,2)};
    assert(!chams::OrderPasses(entries,mats) && entries[0].colour==1);
    std::puts("PASS: world/hidden/visible order, hidden-only foreground, stable order, preserved fields and unrelated materials");
}
