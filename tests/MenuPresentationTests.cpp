#ifdef NDEBUG
#undef NDEBUG
#endif
#include "src/menu/PresentationLayout.hpp"
#include "src/menu/ArcticUiControls.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    using namespace arctic_presentation;
    for(int count=1;count<=3;++count) for(int stack=1;stack<=3;++stack)
        for(float height:{240.f,499.f,800.f}) for(float dpi:{.75f,1.f,1.5f}) {
            std::vector<Column> columns(count);
            for(int c=0;c<count;++c) for(int r=0;r<stack;++r)
                columns[c].push_back({std::to_string(c)+":"+std::to_string(r),float(100+r*170)*dpi,r==stack-1});
            const float width=1140*dpi;
            const auto frames=Arrange(columns,10,20,width,height*dpi,dpi);
            assert(frames.size()==count*stack);
            for(std::size_t i=0;i<frames.size();++i) {
                const auto& a=frames[i];
                assert(std::isfinite(a.height) && a.height>0 && a.width>0);
                assert(a.x>=10 && a.y>=20 && a.x+a.width<=10+width+.1f);
                assert(a.y+a.height<=20+height*dpi+.1f);
                for(std::size_t j=i+1;j<frames.size();++j) {
                    const auto& b=frames[j];
                    assert(a.x+a.width<=b.x+.1f || b.x+b.width<=a.x+.1f ||
                           a.y+a.height<=b.y+.1f || b.y+b.height<=a.y+.1f);
                }
            }
        }
    const auto natural=Arrange({{{"small",100,false},{"fill",100,true}}},0,0,500,500);
    assert(natural[0].height==100 && std::abs(natural[1].y+natural[1].height-500)<.1f);

    ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;
    io.DisplaySize={900,600};io.DeltaTime=1.f/60;
    io.BackendFlags|=ImGuiBackendFlags_RendererHasTextures;io.Fonts->AddFontDefault();
    arctic_controls::SetScale(1,1);arctic_ui::animationsEnabled=true;
    float firstNatural=0,leftScroll=0,rightScroll=0;float fixedHeading=0;
    for(int frame=0;frame<65;++frame) {
        if(frame==30) { io.AddMousePosEvent(590,220);io.AddMouseWheelEvent(0,-2); }
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0,0});ImGui::SetNextWindowSize({900,600});
        ImGui::Begin("Presentation checks",nullptr,ImGuiWindowFlags_NoDecoration);
        for(int col=0;col<2;++col) {
            ImGui::SetCursorScreenPos({20.f+col*430.f,40});
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{14,14});
            ImGui::BeginChild(col?"right":"left",{400,300},ImGuiChildFlags_Borders,
                ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
            if(col==0) { if(frame==0) fixedHeading=ImGui::GetCursorScreenPos().y;
                else assert(std::abs(fixedHeading-ImGui::GetCursorScreenPos().y)<.1f); }
            ImGui::TextUnformatted("Stationary heading");ImGui::Separator();
            arctic_ui::BeginPanelBody(1,5,true);
            if(col==0 && frame==5) ImGui::SetScrollY(100000);
            for(int i=0;i<25;++i) { ImGui::PushID(i);ImGui::Button("Existing control",{180,26});ImGui::PopID(); }
            const float lastBottom=ImGui::GetItemRectMax().y;
            if(col==0 && frame>10) {
                assert(std::abs(ImGui::GetScrollY()-ImGui::GetScrollMaxY())<1);
                assert(lastBottom<=ImGui::GetCurrentWindow()->InnerClipRect.Max.y-10);
            }
            if(col==0) leftScroll=ImGui::GetScrollY();else rightScroll=ImGui::GetScrollY();
            if(col==1 && frame<30) assert(rightScroll==0);
            const float content=arctic_ui::EndPanelBody(1);
            if(col==0 && frame==3) firstNatural=content;
            if(col==0 && frame>10) assert(std::abs(content-firstNatural)<1);
            ImGui::EndChild();ImGui::PopStyleVar();
        }
        ImGui::End();ImGui::Render();
    }
    assert(leftScroll>0 && rightScroll>0);
    ImGui::DestroyContext();
    std::cout<<"PASS: 81 layout combinations at three DPI scales; fixed headings, final-control padding and independent smooth wheel scrolling\n";
}
