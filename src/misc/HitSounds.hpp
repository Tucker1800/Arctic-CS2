
#pragma once
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace hit_sounds {
inline const std::filesystem::path& Folder() {
    static const std::filesystem::path path=L"C:\\Arctic\\Hitsounds";
    return path;
}

inline bool IsWaveFile(const std::string& name) {
    if(name.size()<5 || name.size()>255 || name.find_first_of("/\\:")!=std::string::npos ||
       name.find('\0')!=std::string::npos)return false;
    const auto end=name.size();
    return name[end-4]=='.' && (name[end-3]=='w' || name[end-3]=='W') &&
        (name[end-2]=='a' || name[end-2]=='A') && (name[end-1]=='v' || name[end-1]=='V');
}

inline std::vector<std::string> ListFiles() {
    std::vector<std::string> files;
#ifdef _WIN32
    std::error_code ec;
    for(auto it=std::filesystem::directory_iterator(Folder(),ec);!ec && it!=std::filesystem::directory_iterator();
        it.increment(ec)) {
        std::error_code typeError;
        if(!it->is_regular_file(typeError))continue;
        auto name=it->path().filename().u8string();
        if(IsWaveFile(name))files.push_back(std::move(name));
    }
    std::sort(files.begin(),files.end());
#endif
    return files;
}
}

