#include "editor/preview/PoseOverlay.h"
#include "imgui/imgui.h"
#include <cassert>
#include "editor/preview/MaskBrush.h"

static void checkBrush()
{
    const MaskBrush::Point front[] = {{0,0,.25f},{80,0,.25f},{0,80,.25f}};
    const MaskBrush::Point back[] = {{0,0,.8f},{80,0,.8f},{0,80,.8f}};
    const unsigned face[] = {0,1,2};
    const unsigned reversed[] = {2,1,0};
    MaskBrush pick(8,9,8,9,0);
    pick.triangle(2,front,face);
    pick.triangle(1,back,face);
    assert(pick.hits().size() == 1 && pick.hits()[0].mesh == 2 && pick.hits()[0].vertex == 0);

    MaskBrush stroke(8,8,60,8,3);
    stroke.triangle(1,back,face);
    stroke.triangle(2,front,reversed);
    int covered = 0;
    bool foundEnd = false;
    for (const auto& hit : stroke.hits())
    {
        if (hit.mesh < 0) continue;
        assert(hit.mesh == 2);
        foundEnd |= hit.vertex == 1;
        ++covered;
    }
    assert(covered == 52*7+29 && foundEnd);
    MaskBrush outside(75,75,75,75,0);
    outside.triangle(0,front,face);
    assert(outside.hits()[0].mesh < 0);
}

int main()
{
    checkBrush();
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
