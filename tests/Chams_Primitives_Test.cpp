#include "../src/visuals/chams/ChamsPrimitives.hpp"
#include <cstdio>
#include <cstring>
#include <cassert>
int main() {
    chams::Primitive fixed[2]{},overflow[2]{};
    chams::Primitive* all[]{&fixed[0],&fixed[1],&overflow[0],&overflow[1]};
    for(auto* p:all) {
        p->scene=100;p->material=11;p->materialCopy=12;p->opacity=.75f;p->tail[0]=std::byte{0x5a};
    }
    overflow[1].scene=200;
    chams::PrimitiveBuffer output{reinterpret_cast<uintptr_t>(fixed),2,2,2,0,reinterpret_cast<uintptr_t>(overflow),2,0};
    assert(output.Count()==4);
    assert(chams::ReplaceNew(output,1,100,44,0xffee1122)==2);
    assert(fixed[0].material==11 && fixed[1].material==44 && overflow[0].materialCopy==44 && overflow[1].material==11);
    assert(fixed[1].colour==0xffee1122 && fixed[1].opacity==.75f && fixed[1].tail[0]==std::byte{0x5a});
    assert(chams::ReplaceNew(output,5,100,44,0)==0);
    output.overflowCount=3;assert(output.Count()==-1 && !output.At(2));
    output.overflowCount=0;output.fixedCount=-1;assert(output.Count()==-1);
    output.fixedCount=1;output.fixedData=0;assert(output.Count()==-1);
    output.fixedData=1;assert(chams::ReplaceNew(output,0,100,44,0)==0);
    chams::Primitive attached[2]{};attached[0].scene=100;attached[1].scene=200;
    chams::PrimitiveBuffer attachedOutput{reinterpret_cast<uintptr_t>(attached),2,2,0,0,0,0,0};
    assert(chams::ReplaceNew(attachedOutput,0,100,44,0xff00ffff)==1);
    assert(attached[1].material==0);
    assert(chams::ReplaceNew(attachedOutput,0,100,55,0xff00ffff,true)==2);
    assert(attached[0].material==55 && attached[1].material==55);
    std::puts("PASS: chams fixed/overflow output, append-only changes, scene filtering, preserved fields and invalid buffers");
}
