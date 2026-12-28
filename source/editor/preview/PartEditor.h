#pragma once
#include "editor/EditHistory.h"
#include "animation/SkirtCloth.h"
#include "heroine/HeroineHairWind.h"
#include <DirectXMath.h>
#include <vector>

class AnimationModel;
class HeroineSkirt;

class PartEditor
{
public:
    enum Region { Face, Body, Hair, Clothes, Count };
    void bind(AnimationModel& model, const std::string& path, HeroineSkirt& skirt);
    void draw();
    bool hasSkirt() const { return cloth.mesh >= 0; }
    void trySitting();
    void interact(const AnimationModel& model, DirectX::FXMMATRIX transform,
        DirectX::XMFLOAT4 viewport, bool interactive);
    void update(AnimationModel& model, DirectX::FXMMATRIX modelView, bool editing);
    void applyBody(AnimationModel& model) const;
    void applySway(AnimationModel& model, float seated, bool rigPreview = false);
    bool overrideHair() const { return data.wind.enabled; }
    bool showingMask() const { return checking; }
    bool save();
    bool canUndo() const { return history.canUndo(); }
    bool canRedo() const { return history.canRedo(); }
    void undo(bool redo);

private:
    struct Settings
    {
        HeroineHairWindSettings wind{false};
        SkirtCloth::Settings cloth;
        std::string expression;
        float weight = 0;
        float lean = 0, twist = 0, breath = 0;
        float sway = 0, speed = 1, delay = .2f;
        std::array<std::array<float,3>,Count> tint{};
        std::vector<int> groups;
        std::vector<unsigned char> influence;
        std::vector<signed char> paint; // -1 inherits the material, Count excludes a vertex.
        Settings() { for (auto& color : tint) color.fill(1); }
        bool valid() const;
    } data, defaults;
    EditHistory<Settings> history;
    HeroineHairWind hair;
    HeroineSkirt* sittingCorrection = nullptr;
    SkirtCloth cloth;
    float clothTime = 0;
    bool showColliders = false;
    std::vector<bool> skirtVertex;
    void initializeWeights();
    bool drawClothSettings();
    void prepareCloth(AnimationModel& model, float seated);
    void drawColliders(DirectX::FXMMATRIX transform, DirectX::XMFLOAT4 viewport) const;
    std::vector<std::string> materials, expressions;
    std::string spine, path, message;
    struct Hem { std::string name; int sector; bool tip; };
    std::vector<Hem> hem;
    Region region = Hair;
    bool checking = false, highlight = false, paused = false;
    double elapsed = 0, phase = 0;
    enum Tool { Pick, Paint, Erase, Restore };
    Tool tool = Pick;
    float radius = 22;
    int brushWeight = 0;
    bool weightMode = false, bypassWeights = false;
    void drawWeights();
    bool dragging = false, strokeRecorded = false;
    DirectX::XMFLOAT2 last{};
    std::vector<unsigned> offsets;
    unsigned long long topology = 0;
    int group(unsigned mesh, unsigned vertex) const;
    void drawBrush();
    bool load();
    bool drawParameters();
};
