#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>
namespace esp_overlay {
    // Call after ImGui::NewFrame(), from the overlay render thread.
    void Render(HWND game);
    void UpdateAim(HWND game,bool inputBlocked);
    void DrawRecoilVisual(HWND game);
    std::string AimStatus();
    void UpdateTrigger(HWND game,bool inputBlocked);
    std::string TriggerStatus();
    void MaintainTriggerInput();
    std::string Status();
    std::string Diagnostics();
    std::string TrajectoryStatus();
    std::string TintStatus();
    std::string RadarStatus();
    // Writable: the menu edits and clamps the prediction window through this.
    float* PredictionMs();
    float FrameMs();
    float SampleMs();
    void Shutdown();
    struct ChamsTarget { uintptr_t pawn,controller; std::uint32_t handle; };
    bool ChamsTargets(std::vector<ChamsTarget>& output);
}
