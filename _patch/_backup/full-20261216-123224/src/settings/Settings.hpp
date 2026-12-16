#pragma once
#include "../../third_party/json.hpp"
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace arctic_settings {
using ConfigJson = nlohmann::json;
extern std::string configStatus, selectedConfig;
extern char configName[49];
extern std::vector<std::string> configNames;
extern bool configsInitialized;
ConfigJson CaptureConfig();
ConfigJson CaptureAppearance();
bool ApplyAppearance(const ConfigJson& json);
void ResetAppearance();
bool ApplyConfig(const ConfigJson& json);
std::filesystem::path ConfigDirectory();
std::string SafeConfigName(std::string name);
bool WriteConfigFile(const std::filesystem::path& path, const ConfigJson& json);
bool ReadConfigFile(const std::filesystem::path& path);
void RefreshConfigs();
bool SaveConfig(const std::string& name);
bool LoadConfig(const std::string& name);
bool DeleteConfig(const std::string& name);
void InitializeConfigs();
void ProcessPendingConfigAction();
void RenderProfileConfigMenu(float scale);
void RenderFeatureLibrary(float scale, float width, float height);
struct PanelContext {
    float scale;
    bool* stopRequested;
    bool revealConfig;
    std::string revealLabel;
    std::function<bool(const char*, const char*, int, int, int)> beginCard;
    std::function<void()> endCard;
    std::function<void(const char*, const char*, bool&)> check;
    std::function<void(const char*)> section, reveal;
    std::function<float()> placeLibraryButton;
    bool renderSession = true;
};
void Render(const PanelContext& context);
} // namespace arctic_settings
