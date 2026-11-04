#include "src/game-state/GsiServer.hpp"
#include "src/settings/AppConfig.hpp"
#include "imgui.h"
void RenderGameStateHud(){
    const auto& config=Config();if(!config.espEnabled) return;
    const auto state=Gsi().Snapshot();
    ImGui::SetNextWindowPos(ImVec2(16,16),ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(.8f);
    ImGui::Begin("##GsiHud",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_AlwaysAutoResize|
        ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::TextUnformatted(state.status.c_str());
    if(config.names) ImGui::TextUnformatted(state.player.c_str());
    if(config.watermark){ImGui::TextUnformatted(state.map.c_str());ImGui::TextUnformatted(state.phase.c_str());}
    if(config.health){
        if(state.health<0) ImGui::TextUnformatted("Health / armour unavailable");
        else ImGui::Text("Health %d | Armour %d",state.health,state.armour);
    }
    ImGui::End();
}
