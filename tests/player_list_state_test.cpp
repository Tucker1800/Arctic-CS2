#include "src/visuals/esp/PlayerListState.hpp"
#include <cassert>
#include <cstdint>
int main() {
    using namespace player_list;
    constexpr std::uint64_t a = 76561198000000001ull;
    constexpr std::uint64_t b = 76561198000000002ull;
    Publish({{a, 1, "Alpha", 2, 100}, {b, 2, "Bravo", 3, 80}});
    assert(Players().size() == 2);
    assert(AllowEsp(a) && AllowEsp(b));
    Preferences p;
    p.selectedEsp = true; p.prioritiseTarget = true;
    Set(a, p);
    SetOnlySelectedEsp(true);
    assert(AllowEsp(a) && !AllowEsp(b));
    p = Get(a); p.hideEsp = true;
    Set(a, p);
    assert(!AllowEsp(a));
    SetOnlySelectedEsp(false);
    assert(AllowEsp(b));
    p = Get(a); p.ignoreTarget = true;
    Set(a, p);
    assert(Get(a).ignoreTarget && !Get(a).prioritiseTarget);
    Set(0, p);
    assert(!Get(0).ignoreTarget);
    ClearPlayers();
    assert(Players().empty());
}
