#include "editor/preview/PoseOverlay.h"
#include "imgui/imgui.h"
#include <cassert>

int main()
{
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {800,600};
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    PoseOverlay overlay;
    overlay.after = {
        {"Hips",-1,0,0,.8f,true}, {"Spine",0,0,0,.3f,true},
        {"LeftHand",1,.5f,.5f,.4f,true}, {"LeftHandIndex1",2,.75f,.5f,.4f,true},
        {"Head",1,0,0,-.1f,true}
    };
    overlay.before = overlay.after;
    overlay.before[2].x = .25f;

    auto click = [&](float x, float y, bool interactive = true) {
        for (bool down : {false, true, false})
        {
            io.AddMousePosEvent(x,y);
            io.AddMouseButtonEvent(0,down);
            ImGui::NewFrame();
            overlay.draw(DirectX::XMMatrixIdentity(), {100,50,400,300}, interactive, {});
            ImGui::Render();
        }
        return overlay.selected;
    };
    overlay.ghost = true;
    assert(click(300,200) == -1);
    overlay.bones = true;
    assert(click(300,200) == 1); // Nearest visible joint at the same pixel.
    assert(click(400,125,false) == 1);
    assert(click(90,125) == 1);
    assert(click(404,126) == 2);
    assert(click(350,125) == -1); // The ghost cannot be picked.
    assert(click(450,125) == -1);
    overlay.detailed = true;
    assert(click(450,125) == 3);
    overlay.reset();
    assert(overlay.selected == -1 && overlay.before.empty() && overlay.after.empty());
    overlay.detailed = overlay.ghost = false;
    overlay.after = {{"custom_joint",-1,0,0,.5f,true}};
    assert(click(300,200) == 0);
    ImGui::DestroyContext();
}
