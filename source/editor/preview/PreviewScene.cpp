// =========================================================
// ファイルの情報[PreviewScene.cpp]
//
// 制作者:Masatora Tanaka        日付：2026/11/11
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "editor/preview/PreviewScene.h"
#include "framework/manager.h"
#include "graphics/animation/ActionSequence.h"
#include "heroine/HeroineAnimationAssets.h"
#include "editor/ToonPanel.h"
#include "graphics/toon/ToonPreset.h"
#include "imgui/imgui.h"

namespace
{
    struct Axis
    {
        XMFLOAT3 end;
        ImU32 color;
        const char* label;
    };

    constexpr Axis axes[] = {
            { { 1.0f, 0.0f, 0.0f }, IM_COL32(255, 94, 96, 255), "X" },
            { { 0.0f, 1.0f, 0.0f }, IM_COL32(109, 229, 137, 255), "Y" },
            { { 0.0f, 0.0f, 1.0f }, IM_COL32(103, 172, 255, 255), "Z" }
    };

    ImVec2 toScreen(FXMVECTOR point, PreviewWorkspace::Rect r)
    {
        const float w = XMVectorGetW(point);
        return { r.x + (0.5f + 0.5f * XMVectorGetX(point) / w) * r.w,
            r.y + (0.5f - 0.5f * XMVectorGetY(point) / w) * r.h };
    }

    void drawWorldAxes(FXMMATRIX view, PreviewWorkspace::Rect r)
    {
        const auto transform = view * PreviewCamera::projection();
        const auto origin = XMVector4Transform(XMVectorSet(0, 0, 0, 1), transform);
        auto* draw = ImGui::GetBackgroundDrawList();
        for (const auto& axis : axes)
        {
            auto start = origin;
            auto end = XMVector4Transform(XMVectorSetW(XMLoadFloat3(&axis.end), 1.0f), transform);
            const float startZ = XMVectorGetZ(start);
            const float endZ = XMVectorGetZ(end);
            if (startZ < 0.0f && endZ < 0.0f)
                continue;
            if (startZ < 0.0f)
                start = XMVectorLerp(start, end, startZ / (startZ - endZ));
            if (endZ < 0.0f)
                end = XMVectorLerp(end, start, endZ / (endZ - startZ));

            const ImVec2 from = toScreen(start,r);
            const ImVec2 tip = toScreen(end,r);
            draw->AddLine(from, tip, IM_COL32(12, 15, 22, 230), 4.0f);
            draw->AddLine(from, tip, axis.color, 2.0f);
            if (endZ >= 0.0f)
            {
                draw->AddCircleFilled(tip, 3.0f, axis.color);
                draw->AddText(ImVec2(tip.x + 6, tip.y - 9), axis.color, axis.label);
            }
        }

        if (XMVectorGetZ(origin) >= 0.0f)
            draw->AddCircleFilled(toScreen(origin,r), 3.0f, IM_COL32_WHITE);
    }
}

// =========================================================
// ゲームから独立したステージに、同じ描画リソースを用意する
// =========================================================
void PreviewScene::Init()
{
    char benchmark[2]{};
    if (GetEnvironmentVariableA("SHUPRE_SKIN_BENCHMARK", benchmark, sizeof(benchmark)) == 1 && benchmark[0] == '1')
    {
        m_profiler.startBenchmark();
        if (GetEnvironmentVariableA("SHUPRE_PREVIEW_OVERLAY", benchmark, sizeof(benchmark)) == 1 && benchmark[0] == '1')
        {
            m_controls.performance.overlay.bones = true;
            m_controls.performance.overlay.ghost = true;
        }
    }
    m_controls.characterPaths = HeroineAnimationAssets::listCharacters();
    m_controls.motionNames = HeroineAnimationAssets::listMotions();
    m_grid.init();
    m_controls.performance.init();
    m_timeline.effectEnabled = false;
    m_toonShader.init();

    // 本編と同じ外観設定を使い、プレビューのカメラは独立させる。
    ToonPreset::loadAppearance(m_toonShader.settings());

    m_effect.Init();
    m_effect.SetScale({ ActionSequence::effectScale, ActionSequence::effectScale, ActionSequence::effectScale });

    if (loadModel("asset/model/Player_Movement/heroine.fbx"))
    {
        if (!selectMotion("Sitting") && m_profiler.benchmarking())
            PostQuitMessage(2);
        return;
    }
    if (m_profiler.benchmarking())
    {
        PostQuitMessage(2);
        return;
    }
    const bool exportExists = GetFileAttributesA(HeroineAnimationAssets::previewModel) != INVALID_FILE_ATTRIBUTES;
    if (exportExists && loadModel(HeroineAnimationAssets::previewModel))
        return;

    if (loadModel(HeroineAnimationAssets::model) && exportExists)
        m_controls.assetStatus = "Blender export failed to load. Showing the built-in player.";
}

void PreviewScene::Uninit()
{
    if (m_model)
    {
        if (!m_profiler.benchmarking())
            m_recovery.close(m_timeline, m_controls, m_model->morphNames());
        m_model->Uninit();
        m_model.reset();
    }

    m_controls.performance.shutdown();
    m_effect.Uninit();
    m_toonShader.uninit();
}

void PreviewScene::Update()
{
    if (!m_controls.openRig) m_timeline.advance(Manager::animationDeltaSeconds());
}

// =========================================================
// 読み込みに成功したモデルだけを差し替える
// =========================================================
bool PreviewScene::loadModel(const char* path)
{
    auto candidate = std::make_unique<AnimationModel>(&m_modelAnchor);
    using HeroineAnimationAssets::LoadResult;
    const auto result = HeroineAnimationAssets::loadCharacter(*candidate, path, false);
    if (result != LoadResult::loaded)
    {
        if (result == LoadResult::motionMismatch)
            m_controls.assetStatus = "Could not match the FBX rig to the player motions.";
        else if (result == LoadResult::missingTextures)
            m_controls.assetStatus = "Could not resolve embedded textures in the candidate FBX.";
        else
            m_controls.assetStatus = std::string("Could not load: ") + path;

        return false;
    }

    std::string selectedClip = m_controls.clipName;
    if (!HeroineAnimationAssets::loadMotion(*candidate, selectedClip, path))
    {
        selectedClip.clear();
        for (const auto& clip : HeroineAnimationAssets::clips)
            if (candidate->hasAnimation(clip.name)) { selectedClip = clip.name; break; }
    }
    for (const auto& clip : m_timeline.clips)
    {
        if (!clip.voice && !HeroineAnimationAssets::loadMotion(*candidate,clip.name,path))
        {
            m_controls.assetStatus = u8"配置済みのモーションを読み込めません。";
            candidate->Uninit();
            return false;
        }
    }
    m_controls.clipName = selectedClip;
    m_controls.bindPose = selectedClip.empty();

    // FBX の再読込後も、同じ名前のシェイプキーがあれば選択を引き継ぐ。
    const auto& names = candidate->morphNames();
    const auto findName = [&](int index, int fallback) {
        if (!m_model || index < 0 || static_cast<std::size_t>(index) >= m_model->morphNames().size())
            return fallback;

        const auto found = std::find(names.begin(), names.end(), m_model->morphNames()[index]);
        return found == names.end() ? fallback : static_cast<int>(found - names.begin());
    };
    m_controls.morphIndex = findName(m_controls.morphIndex, names.empty() ? -1 : 0);
    m_controls.baseMorphIndex = findName(m_controls.baseMorphIndex, -1);
    auto& extras = m_controls.extraMorphs;
    extras.erase(std::remove_if(extras.begin(), extras.end(), [&](const MorphTarget& morph) {
        return names.empty() || morph.name == names[m_controls.morphIndex]
            || std::find(names.begin(), names.end(), morph.name) == names.end();
    }), extras.end());

    if (m_model)
        m_model->Uninit();
    m_rig.reset();
    m_model = std::move(candidate);
    m_lastClip.clear();
    m_controls.actions.reset();
    m_controls.performance.bind(*m_model, path);
    m_controls.skirt.bind(*m_model,path);
    m_controls.parts.bind(*m_model,path,m_controls.skirt);
    m_model->setPoseModifier([this](AnimationModel& model) {
        if (m_samplingBase)
        {
            // The skirt morph persists across frames, unlike temporary bone rotations.
            model.setCorrectiveMorphWeight(0.0f);
            return;
        }
        const auto mix = Sequence::sample(m_timeline.clips,false,m_timeline.trackEnabled(0) ? m_timeline.time : 0);
        const auto seated = [&](int i) {
            const auto& name = i < 0 ? m_controls.clipName : m_timeline.clips[i].name;
            return _stricmp(name.c_str(),"Sitting") == 0 ? 1.f : 0.f;
        };
        const float sitting = m_controls.bindPose ? 0.f :
            seated(mix.first)*(1-mix.weight) + seated(mix.second)*mix.weight;
        m_controls.skirt.apply(model,sitting);
        m_controls.parts.applyBody(model);
        m_controls.performance.apply(model,!m_controls.parts.overrideHair());
        m_controls.parts.applySway(model,sitting);
    });
    m_controls.motionNames = HeroineAnimationAssets::listMotions(path);
    m_controls.motionStatus = m_controls.bindPose ? "No compatible motion. Showing bind pose." : nullptr;
    const std::string loadedPath = path;
    strcpy_s(m_controls.characterPath, loadedPath.c_str());
    m_controls.loadedCharacterPath = loadedPath;
    m_controls.assetStatus = "Loaded: " + loadedPath;
    return true;
}

// =========================================================
// 選択した FBX を検証し、成功したときだけプレビューを切り替える
// =========================================================
bool PreviewScene::selectMotion(const std::string& name)
{
    if (!m_model || !HeroineAnimationAssets::loadMotion(*m_model, name, m_controls.loadedCharacterPath))
        return false;

    const auto canonical = HeroineAnimationAssets::canonicalMotionName(name);
    m_controls.clipName = canonical;
    m_controls.bindPose = false;
    return true;
}

// =========================================================
// モーション停止中も発話、視線、髪揺れの補正を反映する
// =========================================================
void PreviewScene::sampleModel()
{
    const float motionTime = m_timeline.trackEnabled(0) ? fmaxf(0, m_timeline.time - m_timeline.motionStart) : 0.0f;
    const std::string clip = (m_controls.bindPose || m_timeline.muted[PreviewTimeline::Motion]) ? std::string{} : m_controls.clipName;
    const float weight = m_timeline.faceWeight();
    const auto& morphs = m_model->morphNames();
    const bool faceEnabled = m_timeline.trackEnabled(1) && !morphs.empty();
    const int morph = faceEnabled ? m_controls.morphIndex : -1;
    const int baseMorph = faceEnabled ? m_controls.baseMorphIndex : -1;
    static const std::string neutral;
    if (faceEnabled)
        m_model->setMorphBlend(baseMorph < 0 ? neutral : morphs[baseMorph], morphs[morph], weight,
            m_controls.extraMorphs, m_timeline.time);
    else
        m_model->setMorph(neutral, 0.0f);

    const float time = m_timeline.trackEnabled(0) ? m_timeline.time : 0;
    const auto mix = Sequence::sample(m_timeline.clips,false,time);
    if (!clip.empty() && mix.first >= 0)
    {
        const auto& a = m_timeline.clips[mix.first];
        if (mix.second >= 0)
        {
            const auto& b = m_timeline.clips[mix.second];
            m_model->sampleCrossfade(a.name.c_str(),a.local(time),b.name.c_str(),b.local(time),mix.weight);
        }
        else m_model->sampleBlendedClip(a.name.c_str(),a.local(time),0,AnimationModel::RootTravel::authored,false,false);
        m_lastClip.clear();
        return;
    }
    if (clip.empty()) m_model->applyBindPose();
    else if (m_lastClip == clip && m_lastTime == motionTime)
        m_model->refreshPose();
    else m_model->sampleBlendedClip(clip.c_str(), motionTime, 0.0f,
        AnimationModel::RootTravel::authored, false, true);
    m_lastClip = clip;
    m_lastTime = motionTime;
}

void PreviewScene::Draw()
{
    auto* context = Renderer::GetDeviceContext();
    D3D11_VIEWPORT original{};
    UINT count = 1;
    const bool showUi = ImGui::GetCurrentContext() != nullptr;
    if (showUi && m_controls.openRig && m_model && !m_profiler.benchmarking())
    {
        ToonPanel::beginFrame();
        const float yaw = XM_PI + m_toonShader.settings().modelYaw;
        m_model->setModelYawOffset(yaw);
        m_controls.openRig = m_rig.draw(*m_model, m_controls.loadedCharacterPath, m_toonShader,
            m_grid, m_controls.parts, XMMatrixRotationY(yaw) * m_modelAnchor.GetMatrx());
        m_lastClip.clear();
        ToonPanel::draw();
        return;
    }
    m_profiler.beginFrame(showUi && (m_controls.showProfiler || m_profiler.benchmarking()));
    if (showUi)
    {
        static const std::vector<std::string> emptyMorphs;
        ToonPanel::beginFrame();
        if (PreviewPanel::draw(m_timeline, m_controls, m_camera, m_toonShader.settings(),
            m_model ? m_model->morphNames() : emptyMorphs,
            [this](const std::string& name) { return selectMotion(name); },
            [this]() { return m_model && !m_controls.bindPose ? m_model->clipDuration(m_controls.clipName.c_str()) : 0.0; }))
        {
            loadModel(m_controls.characterPath);
        }
        m_profiler.finishUi();
        if (m_profiler.benchmarking())
            m_timeline.time = m_profiler.benchmarkTime();
        else if (m_model)
            m_recovery.update(m_timeline, m_controls, m_model->morphNames(),
                [this](const std::string& name) { return selectMotion(name); });
        m_profiler.finishBackup();
        const auto r = m_controls.workspace.view();
        PreviewCamera::setViewport(r.x,r.y,r.w,r.h);
        m_camera.handleMouse();
        context->RSGetViewports(&count, &original);
        const auto size = ImGui::GetIO().DisplaySize;
        if (count && size.x > 0 && size.y > 0)
        {
            const float sx = original.Width / size.x, sy = original.Height / size.y;
            D3D11_VIEWPORT vp = original;
            vp.TopLeftX += r.x * sx;
            vp.TopLeftY += r.y * sy;
            vp.Width = r.w * sx;
            vp.Height = r.h * sy;
            context->RSSetViewports(1,&vp);
        }
    }

    auto& performance = m_controls.performance;
    const auto world = XMMatrixRotationY(XM_PI + m_toonShader.settings().modelYaw) * m_modelAnchor.GetMatrx();
    const auto view = m_camera.bind({ 0, 0, 0 }, performance.focusFace ? &performance.face : nullptr);
    if (m_controls.showGrid) m_grid.draw(m_controls.gridSpacing);
    if (showUi)
    {
        if (m_controls.showWorldAxes)
        {
            const auto r = m_controls.workspace.view();
            auto* draw = ImGui::GetBackgroundDrawList();
            draw->PushClipRect({r.x,r.y},{r.x+r.w,r.y+r.h});
            drawWorldAxes(view,r);
            draw->PopClipRect();
        }
    }

    if (m_model)
    {
        m_profiler.beginPerformance();
        performance.syncActionAudio(m_timeline);
        performance.update(*m_model, Manager::animationDeltaSeconds(), world * view, m_controls.workspace.view());
        m_controls.parts.update(*m_model,world * view,showUi &&
            m_controls.workspace.visible(PreviewWorkspace::Inspector) && m_controls.activeTab == InspectorTab::Parts);
        m_profiler.finishPerformance();
        m_model->setModelYawOffset(XM_PI + m_toonShader.settings().modelYaw);
        auto& overlay = performance.overlay;
        const bool bindPose = m_controls.bindPose || m_timeline.muted[PreviewTimeline::Motion] || m_controls.clipName.empty();
        m_samplingBase = showUi && overlay.ghost && !bindPose;
        m_model->setPoseMetrics(m_profiler.poseMetrics());
        sampleModel();
        if (m_samplingBase)
        {
            // Sample the clip once. Reuse its FK for both passes, without advancing time.
            m_samplingBase = false;
            m_model->captureJoints(overlay.before);
            m_toonShader.bindSurface();
            overlay.meshAvailable = m_ghost.draw(*m_model, overlay.opacity);
            m_model->refreshPose();
        }
        if (bindPose && (overlay.bones || overlay.ghost))
        {
            m_model->captureJoints(overlay.after);
            overlay.before.clear();
        }
        m_model->setPoseMetrics(nullptr);
        performance.locateFace(*m_model, world);
        m_profiler.finishPose();
        m_toonShader.bindSurface(m_controls.parts.showingMask());
        m_model->Draw();
        m_toonShader.drawOutline(*m_model);
        m_profiler.finishModel();
        if (showUi)
        {
            const auto rect = m_controls.workspace.view();
            const auto transform = world * view * PreviewCamera::projection();
            const bool interactive = !m_camera.dragging() && PreviewCamera::mouseOverViewport();
            const bool editing = m_controls.workspace.visible(PreviewWorkspace::Inspector) &&
                m_controls.activeTab == InspectorTab::Parts;
            if (editing)
                m_controls.parts.interact(*m_model,transform,{rect.x,rect.y,rect.w,rect.h},
                    interactive && !performance.draggingAsset());
            else if (overlay.bones || overlay.ghost)
                performance.drawOverlay(transform,rect,interactive);
        }
    }


    const float age = m_timeline.effectAge();
    if (age >= 0.0f && age < Explosion::frameCount * Explosion::frameDuration)
    {
        const Vector3 position{ m_controls.effectX, m_controls.effectHeight, ActionSequence::effectForward };
        m_effect.SetPosition(position);
        Renderer::SetDepthEnable(false);
        m_effect.drawFrame(static_cast<int>(age / Explosion::frameDuration), view);
        Renderer::SetDepthEnable(true);
    }

    if (showUi)
    {
        if (count) context->RSSetViewports(1,&original);
        m_profiler.endFrame(m_controls.showProfiler);
        // ToonPanel::draw 内で ImGui のフレームを確定する。
        ToonPanel::draw();
    }
}
