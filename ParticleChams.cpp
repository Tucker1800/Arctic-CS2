#include "ParticleChams.h"
#include "Particles.h"
void particle_chams::Draw(ImDrawList* draw,ImVec2 min,ImVec2 max,const base_ui::LiveParticleSettings& settings,double seconds,float phase){
 if(settings.enabled)particles::Draw(draw,min,max,settings.style,settings.radius,settings.speed,settings.color,seconds,phase);
}
