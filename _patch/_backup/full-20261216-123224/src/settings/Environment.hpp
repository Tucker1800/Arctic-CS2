#pragma once
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>

namespace arctic_environment {
inline std::optional<std::string> Read(const char* name) {
#ifdef _MSC_VER
    char* value = nullptr;
    if (_dupenv_s(&value, nullptr, name) != 0) return std::nullopt;
    const std::unique_ptr<char, decltype(&std::free)> owned(value, &std::free);
    if (owned) return std::string(owned.get());
#else
    if (const char* value = std::getenv(name)) return std::string(value);
#endif
    return std::nullopt;
}
}
