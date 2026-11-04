#include "src/menu/VisualEnhancements.hpp"
#include <cassert>
#include <cstdio>
int main(){
 ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize={800,600};io.DeltaTime=1.f/60;
 unsigned char* pixels;int w,h;io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);ImGui::NewFrame();
 auto* draw=ImGui::GetBackgroundDrawList();const ImU32 color=IM_COL32(80,170,255,255);const ImVec2 a{100,100},b{200,300};
 for(int style=0;style<3;++style){int before=draw->VtxBuffer.Size;visual_enhancements::Box(draw,a,b,color,style);assert(draw->VtxBuffer.Size>before);}
 int before=draw->VtxBuffer.Size;visual_enhancements::Bar(draw,a,b,.75f,true,color,0);const int solid=draw->VtxBuffer.Size-before;
 before=draw->VtxBuffer.Size;visual_enhancements::Bar(draw,a,b,.75f,true,color,2);assert(draw->VtxBuffer.Size-before>solid);
 visual_enhancements::Bar(draw,a,b,.75f,true,color,1);int n=draw->VtxBuffer.Size;
 assert(draw->VtxBuffer[n-4].col==draw->VtxBuffer[n-3].col);
 assert(draw->VtxBuffer[n-2].col==draw->VtxBuffer[n-1].col);
 assert(draw->VtxBuffer[n-4].col!=draw->VtxBuffer[n-1].col);
 before=draw->VtxBuffer.Size;visual_enhancements::Health(draw,a,b,75,color,1,false);const int noNumber=draw->VtxBuffer.Size-before;
 before=draw->VtxBuffer.Size;visual_enhancements::Health(draw,a,b,75,color,1,true);assert(draw->VtxBuffer.Size-before>noNumber);
 visual_enhancements::Armor(draw,a,b,75,color,2,true);
 before=draw->VtxBuffer.Size;visual_enhancements::Line(draw,a,b,color,0);const int solidLine=draw->VtxBuffer.Size-before;
 before=draw->VtxBuffer.Size;visual_enhancements::Line(draw,a,b,color,1);assert(draw->VtxBuffer.Size-before>solidLine);
 before=draw->VtxBuffer.Size;
 visual_enhancements::Box(draw,{NAN,0},b,color,1);visual_enhancements::Bar(draw,a,b,NAN,true,color,1);visual_enhancements::Line(draw,a,{NAN,0},color,1);
 assert(draw->VtxBuffer.Size==before);
 ImGui::Render();ImGui::DestroyContext();std::puts("PASS: box styles, bar gradients/segments/numbers, dashed lines and invalid geometry rejection");
}
