#include "framework/main.h"
#include "framework/manager.h"
#include "framework/RuntimeProfiler.h"
#include "graphics/renderer.h"
#include "gameplay/Camera.h"
#include "world/SkyDome.h"
#include "framework/input.h"
#include "scenes/Game.h"
#include "scenes/LoadingScreen.h"
#include "title/Title.h"
#include "title/TitleTrain.h"
#include "audio/audio.h"

#include "framework/GameObject.h"
#include "gameplay/Player.h"
#include "heroine/Heroine.h"
#include "editor/SceneEditor.h"
#include "world/Scenery.h"
#include "graphics/RuralShadow.h"
#include "graphics/RuralPost.h"
#include "editor/ToonPanel.h"
#include "editor/preview/PreviewScene.h"
#include "editor/graphicsLab/GraphicsLab.h"
#include "planetarium/planetarium.h"

#include <algorithm>
#include <chrono>
#include <future>
#include <optional>
#include <stdexcept>
#include <vector>
#include <wrl/client.h>

std::list<GameObject*> Manager::m_GameObjects;
std::list<GameObject*> Manager::m_EditObjects;
Scene* Manager::m_Scene = nullptr;
Scene* Manager::m_NextScene = nullptr;
float Manager::m_ChangeTime = 0.0f;
float Manager::m_animationDeltaSeconds = 1.0f / 60.0f;

namespace
{
    bool previewWorkspace = false;

    struct GameLoading
    {
        float travelSeconds = 0.0f;
        std::optional<float> arrivalSeconds;
        std::future<Microsoft::WRL::ComPtr<ID3D11CommandList>> uploads;
        bool failed = false;
    };

    std::optional<GameLoading> gameLoading;

    Microsoft::WRL::ComPtr<ID3D11CommandList> loadGameResources(Scene& scene)
    {
        if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
            throw std::runtime_error("Could not initialize COM for game loading");

        struct ComApartment
        {
            ~ComApartment() { CoUninitialize(); }
        } apartment;

        Microsoft::WRL::ComPtr<ID3D11CommandList> commands;
        if (FAILED(Renderer::recordResourceUploads([&scene] { scene.Init(); }, commands.GetAddressOf())))
            throw std::runtime_error("Could not record the game's graphics uploads");
        return commands;
    }

    void drawAlphaObjects(std::vector<GameObject*>& objects, Camera* camera)
    {
        if (objects.empty()) return;
        if (camera)
        {
            const auto view = camera->GetViewMatrix();
            const auto depth = [&view](const GameObject* object)
            {
                const auto& position = object->GetPosition();
                return XMVectorGetZ(XMVector3TransformCoord(XMVectorSet(position.x, position.y, position.z, 1.0f), view));
            };
            std::stable_sort(objects.begin(), objects.end(), [&depth](const GameObject* a, const GameObject* b)
            {
                return depth(a) > depth(b);
            });
        }

        auto* context = Renderer::GetDeviceContext();
        Microsoft::WRL::ComPtr<ID3D11BlendState> previousBlend;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilState> previousDepth;
        float blendFactor[4]{};
        UINT sampleMask = 0, stencilRef = 0;
        context->OMGetBlendState(&previousBlend, blendFactor, &sampleMask);
        context->OMGetDepthStencilState(&previousDepth, &stencilRef);

        Renderer::SetAddBlendEnable(false);
        Renderer::SetDepthEnable(false); // Test against opaque geometry without writing depth.
        for (auto* object : objects)
        {
            Renderer::SetObjectOpacity(object->opacity());
            object->Draw();
        }
        Renderer::SetObjectOpacity(1.0f);
        context->OMSetDepthStencilState(previousDepth.Get(), stencilRef);
        context->OMSetBlendState(previousBlend.Get(), blendFactor, sampleMask);
    }

    void clearObjects(std::list<GameObject*>& objects)
    {
        for (auto* object : objects)
        {
            if (!object) continue;
            object->Uninit();
            delete object;
        }
        objects.clear();
    }
}


// Graphics Lab の起動モードを追加 担当:ozawa souma        日付:2026/11/28
void Manager::Init(bool previewMode, bool graphicsLab)
{
    previewWorkspace = previewMode || graphicsLab;
    // 近接する面を深度で区別できるよう、本編にも検証シーンと同じ32ビットの深度を使う。担当:ozawa souma        日付:2026/11/29
    Renderer::Init(!previewMode || graphicsLab);
    if (!previewWorkspace)
        planetarium::init();
	Input::Init();
	ToonPanel::init(GetWindow(), previewWorkspace);
    if (!previewWorkspace)
    {
        LoadingScreen::init();
        RuntimeProfiler::init();
    }
	Audio::InitMaster();

    if (graphicsLab)
        ChangeScene<GraphicsLab>(0.0f);
    else if (previewWorkspace)
        ChangeScene<PreviewScene>(0.0f);
    else
        ChangeScene<Title>(0.0f);
}


void Manager::Uninit()
{
    // The loader still owns the new scene until its initialization returns.
    if (gameLoading && gameLoading->uploads.valid()) gameLoading->uploads.wait();
    gameLoading.reset();
	if (m_Scene != nullptr)
		m_Scene->Uninit();

	clearObjects(m_GameObjects);
    clearObjects(m_EditObjects);
    delete m_Scene;
    delete m_NextScene;
    m_Scene = nullptr;
    m_NextScene = nullptr;

	Audio::UninitMaster();
	ToonPanel::uninit();
    planetarium::uninit();
    RuralShadow::reset();
    RuralPost::reset();
    RuntimeProfiler::shutdown();
    LoadingScreen::shutdown();
	Renderer::Uninit();
	Input::Uninit();
}

bool Manager::beginEditorPlay()
{
    if (m_NextScene || !m_EditObjects.empty() || !dynamic_cast<Game*>(m_Scene)) return false;
    m_EditObjects.swap(m_GameObjects);
    planetarium::reset();
    return true;
}

void Manager::endEditorPlay()
{
    if (m_EditObjects.empty()) return;
    clearObjects(m_GameObjects);
    m_GameObjects.swap(m_EditObjects);
    planetarium::reset();
}



bool Manager::isLoading()
{
    return gameLoading.has_value();
}

void Manager::activateNextScene()
{
    if (m_Scene)
    {
        m_Scene->Uninit();
        delete m_Scene;
    }
    clearObjects(m_GameObjects);
    planetarium::reset();
    m_Scene = m_NextScene;
    m_NextScene = nullptr;
}

void Manager::Update(float frameSeconds)
{
    if (!previewWorkspace) RuntimeProfiler::beginUpdate(frameSeconds);
	// 描画負荷による再生の遅れを防ぎ、長い中断からの復帰では急に飛ばさない。
	m_animationDeltaSeconds = fminf(frameSeconds, 0.1f);
	// 各更新でフレーム時間の上限を共通にする。 担当:ozawa souma  日付:2026/12/01
	const float dt = m_animationDeltaSeconds;
    if (gameLoading)
    {
        Input::Update(false);
        auto& load = *gameLoading;
        if (load.failed) return;

        if (load.arrivalSeconds)
        {
            *load.arrivalSeconds += dt;
            if (*load.arrivalSeconds < LoadingScreen::arrivalDuration()) return;
        }
        else
        {
            load.travelSeconds += dt;
            try
            {
                if (!load.uploads.valid())
                {
                    // Present the loading screen once before tearing down the title and starting the worker.
                    activateNextScene();
                    load.uploads = std::async(std::launch::async, [scene = m_Scene] {
                        return loadGameResources(*scene);
                    });
                    return;
                }
                if (load.uploads.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
                const auto commands = load.uploads.get();
                Renderer::GetDeviceContext()->ExecuteCommandList(commands.Get(), TRUE);
            }
            catch (...)
            {
                load.failed = true;
                MessageBoxW(GetWindow(), L"\u30B2\u30FC\u30E0\u306E\u8AAD\u307F\u8FBC\u307F\u306B\u5931\u6557\u3057\u307E\u3057\u305F\u3002",
                    L"Shu-pre", MB_OK | MB_ICONERROR);
                PostMessageW(GetWindow(), WM_CLOSE, 0, 0);
                return;
            }

            if (LoadingScreen::arrivalDuration() > 0.0f)
            {
                load.arrivalSeconds = 0.0f;
                return;
            }
        }

        gameLoading.reset();
        Input::SetMouseCapture(GetFocus() == GetWindow());
    }

	SceneEditor::processPlayMode();
	Input::Update(!ToonPanel::isOpen());
    if (ToonPanel::isPauseMenuOpen() || SceneEditor::isBenchRestOpen()) return;

    const bool editing = SceneEditor::isOpen();
    if (auto* sky = GetGameObj<SkyDome>()) sky->advance(frameSeconds, editing);
    const bool updateWorld = !editing && planetarium::updateWorld();
    const auto* player = updateWorld ? nullptr : GetGameObj<Player>();
    const auto* camera = GetGameObj<Camera>();
	if (m_Scene && updateWorld)
		m_Scene->Update();

	for (GameObject* obj : m_GameObjects) 
	{
        if (obj && !editing && (obj == camera || (updateWorld || obj == player))) {
			obj->Update();
		}
	}

	m_GameObjects.remove_if([](GameObject* object)
		{
			return object->Destory();
		});

	if (m_NextScene != nullptr)
	{
		m_ChangeTime -= dt;
		if (m_ChangeTime < 0.0f)
		{
            if (currentScene<Title>() && dynamic_cast<Game*>(m_NextScene))
            {
                gameLoading.emplace();
                Input::SetMouseCapture(false);
                return;
            }
            activateNextScene();
            m_Scene->Init();
		}
	}

}

void Manager::Draw()
{
    if (gameLoading)
    {
        LoadingScreen::draw(gameLoading->travelSeconds, gameLoading->arrivalSeconds.value_or(-1.0f));
        return;
    }

    if (previewWorkspace && m_Scene)
    {
        constexpr float studioColor[] = { 0.055f, 0.071f, 0.106f, 1.0f };
        Renderer::Begin(studioColor);
        m_Scene->Draw();
        Renderer::End();
        return;
    }

    using Pass = RuntimeProfiler::Pass;
    RuntimeProfiler::beginDraw();
    auto* title = currentScene<Title>();
    constexpr float titleClearColor[] = { 0.64f, 0.79f, 0.88f, 1.0f };
    Renderer::Begin(title ? titleClearColor : nullptr);
    auto* sky = GetGameObj<SkyDome>();
    const auto sun = sky ? sky->bindFrame() : XMFLOAT4{};
    const auto lighting = sky ? sky->weatherLighting() : LabLightSettings{};
    auto* postFrame = sky ? RuralPost::begin(lighting, sun,
        sky->clock().summerSun, sky->clock().townAtmosphere, sky->clock().clearSummerSky, !title) : nullptr;
    const auto* lightPlayer = GetGameObj<Player>();
    planetarium::bindLighting(lightPlayer ? lightPlayer->GetPosition() : Vector3(0.0f, 0.0f, 0.0f));
	Camera* camera = GetGameObj<Camera>();
	const bool editing = SceneEditor::isOpen();
    if (editing) RuralShadow::invalidateShrineBake();
    if (camera && sky && !title) SceneEditor::bindStreetLights(sun.y, camera->renderPosition());
    else SceneEditor::unbindStreetLights();
    const bool showToonPanel = ToonPanel::isOpen();
    if (editing || title) ToonPanel::beginFrame();
	else if (showToonPanel)
	{
		Heroine* heroine = GetGameObj<Heroine>();
		ToonPanel::beginFrame(heroine ? &heroine->toonSettings() : nullptr,
			camera ? &camera->orbitSettings() : nullptr);
	}
    else ToonPanel::beginFrame();
    if (title) title->drawEditor();
    if (camera && sky && !title) SceneEditor::prepareWater();

	if (camera)
	{
		Vector3 forward = camera->GetFoward();
		Vector3 position = camera->GetPosition();

		for (GameObject* obj : m_GameObjects)
		{
			obj->CalcCameraZ(position, forward);
		}
		m_GameObjects.sort([](GameObject* a, GameObject* b)
			{
				return a->GetCameraZ() > b->GetCameraZ();
			});

        // Capture the seat behind both poses, regardless of camera sorting.
        auto* train = title ? GetGameObj<TitleTrain>() : nullptr;
        if (train && train->seat.comparing)
        {
            auto actor = std::find(m_GameObjects.begin(),m_GameObjects.end(),GetGameObj<Heroine>());
            if (actor != m_GameObjects.end()) m_GameObjects.splice(m_GameObjects.end(),m_GameObjects,actor);
        }
	}

	std::vector<GameObject*> alphaObjects;
	for (int layer = 0; layer < 5; layer++)
	{
        // UIはドームの色や遮蔽の影響を受けない。
        if (layer == 1 && camera)
        {
            RuntimeProfiler::beginPass(Pass::shadow);
            XMFLOAT2 vegetationWind{2.4f, 1.8f};
            if (sky && !title && sky->weather())
            {
                const auto& weather = sky->weather()->frame();
                vegetationWind = {weather.windX, weather.windZ};
            }
            Scenery::begin(camera->GetViewMatrix(), camera->projectionMatrix(),
                ToonPanel::isPauseMenuOpen() ? 0.0f : m_animationDeltaSeconds, vegetationWind);
            // 空の太陽と同じ方向から、通常描画の前に影を描く。担当:ozawa souma        日付:2026/11/29
            // 影の方式に合わせて木漏れ日の描画も切り替える。 担当:ozawa souma  日付:2026/12/01
            const bool bakedShrine = sky && sky->clock().lighting.shadows && sky->clock().summerSun > 0.0f
                && SceneEditor::isAvailable() && RuralShadow::draw(camera->renderPosition(), sun,
                    camera->GetViewMatrix(), camera->projectionMatrix(), lighting, postFrame);
            if (title) title->drawShadows(sun, postFrame);
            RuralPost::bindCamera(camera->GetViewMatrix(), camera->projectionMatrix(), bakedShrine);
        }
        if (layer == 2)
        {
            RuntimeProfiler::beginPass(Pass::vegetation);
            if (camera)
            {
                if (!RuntimeProfiler::omitPass(Pass::vegetation))
                    SceneEditor::drawVegetation(camera->renderPosition());
                RuntimeProfiler::beginPass(Pass::wildlife);
                SceneEditor::drawWildlife(camera->renderPosition(),
                    ToonPanel::isPauseMenuOpen() ? 0.0f : m_animationDeltaSeconds, !sky || !sky->raining());
            }
            RuntimeProfiler::beginPass(Pass::batch);
            Scenery::flush();
        }
        if (layer == 4)
        {
            if (camera && sky && !title)
            {
                RuntimeProfiler::beginPass(Pass::sky);
                sky->Draw();
                RuntimeProfiler::beginPass(Pass::birds);
                sky->drawBirds(camera->GetViewMatrix(), camera->projectionMatrix());
            }
            RuntimeProfiler::beginPass(Pass::transparent);
            drawAlphaObjects(alphaObjects, camera);
            RuntimeProfiler::beginPass(Pass::water);
            if (camera && !RuntimeProfiler::omitPass(Pass::water)) SceneEditor::drawWater(camera->renderPosition(),
                camera->GetViewMatrix() * camera->projectionMatrix(),
                ToonPanel::isPauseMenuOpen() ? 0.0f : m_animationDeltaSeconds,
                postFrame && sky && sky->weather() && sky->weather()->frame().wetness > 0.035f);
        }
        if (layer == 4)
        {
            RuntimeProfiler::beginPass(Pass::atmosphere);
            if (sky && !title)
            {
                sky->updateWeatherAudio(editing || ToonPanel::isPauseMenuOpen() || SceneEditor::isBenchRestOpen());
                if (camera) sky->drawRain(camera->renderPosition());
            }
            SceneEditor::unbindStreetLights();
            if (!editing && camera)
                planetarium::draw(camera->GetViewMatrix(), camera->projectionMatrix());
            if (title) title->drawAtmosphere();
            RuntimeProfiler::beginPass(Pass::post);
            RuralPost::compose();
            RuntimeProfiler::beginPass(Pass::ui);
            if (editing) continue;
        }
        for (auto* object : m_GameObjects)
        {
            if (!object || object->GetLayer() != layer) continue;
            if (layer > 0 && layer < 4 && object->usesAlphaBlend())
            {
                if (object->opacity() > 0.0f) alphaObjects.push_back(object);
            }
            else
            {
                if (layer != 4) RuntimeProfiler::beginObject(object);
                object->Draw();
            }
        }
	}
    RuralShadow::unbind();
    if (editing) SceneEditor::draw();
    else SceneEditor::drawPlayMode();
    RuntimeProfiler::overlay();
    ToonPanel::draw();
    RuntimeProfiler::endDraw();
    Renderer::End();
    RuntimeProfiler::endPresent();
}
