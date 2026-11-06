#include <windows.h>
#include "src/game-state/GsiConfig.hpp"
#include <cstdio>
#include <stdexcept>

void Require(bool value) {if(!value)throw std::runtime_error("GSI migration regression");}
int main() {
    wchar_t temp[MAX_PATH]{};GetTempPathW(MAX_PATH,temp);
    const auto folder=std::filesystem::path(temp)/(L"ArcticGsiConfigTest-"+std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directories(folder);
    try {
        const auto text=gsi_config::Text(std::string(32,'a'));
        const auto stable=folder/gsi_config::Filename;
        const auto old=folder/L"gamestate_integration_1234abcd.cfg";
        const auto foreign=folder/L"gamestate_integration_8765abcd.cfg";
        const auto medal=folder/L"gamestate_integration_medal.cfg";
        std::ofstream(stable)<<text;
        std::ofstream(old)<<text;
        std::ofstream(foreign)<<"\"Other App\" { \"uri\" \"http://127.0.0.1:3000/\" }";
        std::ofstream(medal)<<"\"Medal\" {}";
        Require(gsi_config::ArcticConfig(old));
        Require(!gsi_config::ArcticConfig(foreign));
        Require(gsi_config::ArchiveLegacy(folder)==1);
        Require(std::filesystem::exists(stable) && !std::filesystem::exists(old));
        auto archived=old;archived+=L".arctic-disabled";
        Require(std::filesystem::exists(archived));
        Require(std::filesystem::exists(foreign) && std::filesystem::exists(medal));
        Require(gsi_config::ArchiveLegacy(folder)==0);
        // Do not overwrite an existing backup when a previous build recreates a legacy file.
        std::ofstream(old)<<text;
        Require(gsi_config::ArchiveLegacy(folder)==1);
        auto second=old;second+=L".arctic-disabled.1";
        Require(std::filesystem::exists(archived) && std::filesystem::exists(second));
        for(unsigned i=0;i<25;++i) {
            char leaf[80]{};std::snprintf(leaf,sizeof(leaf),"gamestate_integration_%08x.cfg",0xf0000000u+i);
            std::ofstream(folder/leaf)<<text;
        }
        Require(gsi_config::ArchiveLegacy(folder)==25);
        Require(gsi_config::ArchiveLegacy(folder)==0);
        Require(text.find("\"throttle\" \"0.5\"")!=std::string::npos);
        std::puts("GSI migration passed: stable config, idempotence, preserved foreign files and backups");
    } catch(const std::exception& error) {std::fprintf(stderr,"%s\n",error.what());return 1;}
    // Delete only the exact disposable test directory constructed above.
    std::filesystem::remove_all(folder);
    return 0;
}
