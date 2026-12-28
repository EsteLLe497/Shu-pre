#pragma once
#include <memory>
#include <string>
#include <DirectXMath.h>

class AnimationModel;
class ToonShader;
class PreviewGrid;
class PartEditor;

class RigEditor
{
public:
    RigEditor();
    ~RigEditor();
    void reset();
    bool draw(AnimationModel& model, const std::string& path, ToonShader& shader,
        PreviewGrid& grid, PartEditor& parts, DirectX::FXMMATRIX world);

private:
    struct State;
    std::unique_ptr<State> state;
};
