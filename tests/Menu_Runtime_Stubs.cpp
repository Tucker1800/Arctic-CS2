#include "src/skins/SkinRuntime.hpp"

// Portable menu tests have no game process or held weapon.
namespace skin_runtime {
CurrentItem Current() { return {}; }
std::uint16_t DefinitionIndex(const std::string&) { return 0; }
}
