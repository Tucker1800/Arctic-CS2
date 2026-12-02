#pragma once
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace gsi_config {
inline constexpr const wchar_t* Filename = L"gamestate_integration_arctic.cfg";
inline constexpr const wchar_t* TokenFilename = L"gsi-token.txt";
inline bool ArcticConfig(const std::filesystem::path& file) {
    std::error_code error;
    const auto size = std::filesystem::file_size(file, error);
    if (error || size > 8192) return false;
    const auto leaf = file.filename().wstring();
    const std::wstring prefix = L"gamestate_integration_";
    if (leaf != Filename) {
        if (leaf.size() != prefix.size() + 8 + 4 || leaf.compare(0, prefix.size(), prefix) != 0 ||
            leaf.substr(leaf.size() - 4) != L".cfg" ||
            leaf.substr(prefix.size(), 8).find_first_not_of(L"0123456789abcdef") != std::wstring::npos)
            return false;
    }
    std::ifstream input(file);
    const std::string body((std::istreambuf_iterator<char>(input)), {});
    const auto first = body.find_first_not_of(" \r\n\t");
    return first != std::string::npos && body.compare(first, 12, "\"Arctic CS2\"") == 0 &&
        body.find("\"http://127.0.0.1:3000/\"") != std::string::npos;
}
inline std::size_t ArchiveLegacy(const std::filesystem::path& directory) {
    std::size_t count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        if (entry.path().filename() == Filename || !entry.is_regular_file() || !ArcticConfig(entry.path())) continue;
        auto backup = entry.path();backup += L".arctic-disabled";
        unsigned suffix = 0;
        while (std::filesystem::exists(backup)) {
            backup = entry.path();backup += L".arctic-disabled." + std::to_wstring(++suffix);
        }
        std::filesystem::rename(entry.path(), backup);
        ++count;
    }
    return count;
}
inline std::string Text(const std::string& token) {
    // One persistent integration. Map identity does not need ten requests/sec.
    return "\"Arctic CS2\"\n{\n \"uri\" \"http://127.0.0.1:3000/\"\n"
        " \"timeout\" \"5.0\"\n \"buffer\" \"0.1\"\n \"throttle\" \"0.5\"\n \"heartbeat\" \"1.0\"\n"
        " \"auth\" { \"token\" \"" + token + "\" }\n \"data\"\n {\n"
        "  \"provider\" \"1\"\n  \"map\" \"1\"\n  \"round\" \"1\"\n"
        "  \"player_id\" \"1\"\n  \"player_state\" \"1\"\n"
        "  \"allplayers\" \"1\"\n"
        "  \"allplayers_state\" \"1\"\n"
        "  \"allplayers_position\" \"1\"\n"
        "  \"player_position\" \"1\"\n"
        "  \"player_forward\" \"1\"\n }\n}\n";
}
}
