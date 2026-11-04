#pragma once
#include <windows.h>
#include <cstdint>
#include <vector>
namespace esp_overlay {
// Call after ImGui::NewFrame(), from the overlay render thread.
void Render(HWND game);
void UpdateAim(HWND game,bool inputBlocked);
void DrawRecoilVisual(HWND game);
const char* AimStatus();
void UpdateTrigger(HWND game,bool inputBlocked);
const char* TriggerStatus();
void MaintainTriggerInput();
const char* Status();
const char* Diagnostics();
const char* TrajectoryStatus();
const char* TintStatus();
float* PredictionMs();
float FrameMs();
float SampleMs();
void Shutdown();
struct ChamsTarget { uintptr_t pawn,controller; std::uint32_t handle; };
bool ChamsTargets(std::vector<ChamsTarget>& output);
}
