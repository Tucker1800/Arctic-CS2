#include "src/visuals/esp/SkeletonPose.hpp"
#include <cassert>
#include <cstring>
#include <limits>
int main() {
    using namespace skeleton_esp;
    std::array<Transform, 128> memory{};
    std::array<int, 17> indices{};
    const Vec3 origin{100, 200, 300};
    for (std::size_t i = 0; i < indices.size(); ++i) {
        indices[i] = joints[i].index;
        memory[indices[i]].position = {100, 200, 340 + float(i)};
    }
    memory[7].position = {100, 200, 370};
    int reads = 0;
    auto read = [&](std::uintptr_t address, void* out, std::size_t bytes) {
        ++reads;
        assert(address == 123 && bytes == 23 * sizeof(Transform));
        std::memcpy(out, memory.data(), bytes);
        return true;
    };
    auto pose = Read(123, origin, indices, read);
    assert(reads == 1 && pose.valid[4] && pose.points[4].z == 370 && pose.Link(4, 3));
    assert(!pose.Link(-1, 0) && !pose.Link(0, 17));
    memory[10].position.x = std::numeric_limits<float>::quiet_NaN();
    pose = Read(123, origin, indices, read);
    assert(!pose.valid[6] && !pose.Link(5, 6));
    memory[7].position = {100, 200, 340};
    pose = Read(123, origin, indices, read);
    assert(!pose.valid[0] && !pose.valid[4]);
    memory[7].position = {100, 200, 10000};
    assert(!Read(123, origin, indices, read).valid[4]);
    assert(!Read(123, origin, indices, [](auto, auto, auto) { return false; }).valid[0]);
    assert(!Read(0, origin, indices, read).valid[0]);
    const auto east = ViewEnd({0, 0, 64}, 0, 0, 50);
    assert(std::abs(east.x - 50) < .001f && east.z == 64);
    const auto up = ViewEnd({0, 0, 64}, -90, 0, 50);
    assert(std::abs(up.z - 114) < .001f);
}
