#pragma once
#include "src/menu/Base_Menu.h"
namespace particle_chams {
void Draw(ImDrawList* draw,ImVec2 min,ImVec2 max,const base_ui::LiveParticleSettings& settings,double seconds,float phase=0);
}
